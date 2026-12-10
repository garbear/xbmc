/*
 *  Copyright (C) 2026 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#include "ImuAttitudeEstimator.h"

#include <algorithm>
#include <cmath>
#include <utility>

using namespace KODI::SPATIAL;

namespace
{
using Vector = std::array<double, 3>;

constexpr double GRAVITY = 9.80665;
double Norm(const Vector& v)
{
  return std::hypot(v[0], v[1], v[2]);
}

Vector Subtract(const Vector& a, const Vector& b)
{
  return {a[0] - b[0], a[1] - b[1], a[2] - b[2]};
}

Vector Cross(const Vector& a, const Vector& b)
{
  return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]};
}

Quaternion Integrate(const Quaternion& q, const Vector& rate, double dt)
{
  const double speed = Norm(rate);
  if (speed == 0.0)
    return q;
  const double halfAngle = 0.5 * dt * speed;
  const double scale = std::sin(halfAngle) / speed;
  return (q * Quaternion{scale * rate[0], scale * rate[1], scale * rate[2], std::cos(halfAngle)})
      .Normalized()
      .value_or(q);
}
} // namespace

CImuAttitudeEstimator::CImuAttitudeEstimator(FrameId sensor,
                                             FrameId body,
                                             FrameId reference,
                                             ImuBiasParameters bias)
  : m_sensor(std::move(sensor)),
    m_body(std::move(body)),
    m_reference(std::move(reference)),
    m_parameters(bias)
{
}

void CImuAttitudeEstimator::Reset()
{
  m_rotation.reset();
  m_lowMotion = false;
  m_window = {};
  m_bias = {};
  m_smoothedRate = {};
  m_biasWindows = 0;
}

void CImuAttitudeEstimator::Update(const ImuSample& sample, const Quaternion& sensorToBody)
{
  if (sample.sensor != m_sensor || (sample.stamp.acquired && sample.stamp.acquired->clock.empty()))
    return;
  if (m_lastSample && sample.stamp.source == m_lastSample->source &&
      (sample.stamp.continuity < m_lastSample->continuity ||
       (sample.stamp.continuity == m_lastSample->continuity &&
        sample.stamp.sequence <= m_lastSample->sequence)))
    return;

  const bool same = m_lastSample && sample.stamp.SameStream(*m_lastSample);
  const auto elapsed = same ? sample.stamp.ElapsedSince(*m_lastSample) : std::nullopt;
  if (same && !elapsed)
    return;

  const Vector accel = sample.specificForce ? sensorToBody.Rotate(*sample.specificForce) : Vector{};
  const double magnitude = Norm(accel);
  const bool nearGravity = std::abs(magnitude - GRAVITY) < 0.12 * GRAVITY;
  const bool validGyro =
      sample.angularRate &&
      std::ranges::all_of(*sample.angularRate, [](double rate) { return std::isfinite(rate); });
  constexpr auto MAX_INTEGRATION_GAP = std::chrono::milliseconds(250);
  m_lastSample = sample.stamp;
  if (!m_rotation || !validGyro || !elapsed || *elapsed > MAX_INTEGRATION_GAP)
  {
    Reset();
    if (validGyro && nearGravity)
    {
      ++m_reference.generation;
      // Shortest rotation from measured up to +Y. At the antipode any horizontal axis works.
      const auto& [ax, ay, az] = accel;
      const Quaternion tilt{-az, 0, ax, magnitude + ay};
      m_rotation = tilt.Normalized().value_or(Quaternion{1, 0, 0, 0});
    }
    return;
  }

  const Vector gyro = sensorToBody.Rotate(*sample.angularRate);
  const double dt = std::chrono::duration<double>(*elapsed).count();
  auto& q = *m_rotation;
  const Vector rate = CorrectBias(accel, magnitude, gyro, dt);
  q = Integrate(q, rate, dt);
  if (nearGravity)
  {
    // The cross product has no component about gravity, so it cannot correct heading.
    const Vector predictedUp = q.Inverse().Rotate({0, 1, 0});
    q = Integrate(q, Cross(accel, predictedUp), 2.0 * dt / magnitude);
  }
}

std::optional<AttitudeObservation> CImuAttitudeEstimator::GetPose() const
{
  if (m_rotation)
    return AttitudeObservation{{*PoseEstimate::Create({}, m_rotation),
                                {*m_lastSample, m_reference, m_body, m_reference.generation}},
                               m_lowMotion};
  return std::nullopt;
}

CImuAttitudeEstimator::Vector CImuAttitudeEstimator::CorrectBias(const Vector& accel,
                                                                 double magnitude,
                                                                 const Vector& gyro,
                                                                 double dt)
{
  const Vector residual = Subtract(gyro, m_bias);
  const double speed = Norm(residual);
  if (!(std::abs(magnitude - GRAVITY) <= 0.04 * GRAVITY) ||
      speed > m_parameters.calibrationPeakRate)
  {
    m_window = {};
    m_smoothedRate = {};
    m_lowMotion = false;
    return residual;
  }
  const bool changingForce = m_window.duration > 0 && Norm(Subtract(accel, m_window.acceleration)) >
                                                          m_parameters.forceVariation;
  if (m_window.duration == 0 || changingForce)
  {
    m_window = {};
    m_window.acceleration = accel;
  }

  m_window.duration += dt;
  m_window.integratedSquaredSpeed += speed * speed * dt;
  for (size_t i = 0; i < residual.size(); ++i)
  {
    m_smoothedRate[i] = std::lerp(m_smoothedRate[i], residual[i], dt / (0.1 + dt));
    m_window.integratedRate[i] += residual[i] * dt;
  }
  m_lowMotion = !changingForce && Norm(m_smoothedRate) <= m_parameters.initialBiasLimit &&
                speed <= m_parameters.quietPeakRate;
  if (m_window.duration < 3.0)
    return residual;

  Vector mean = m_window.integratedRate;
  for (double& component : mean)
    component /= m_window.duration;
  const double meanSpeed = Norm(mean);
  const double variance =
      m_window.integratedSquaredSpeed / m_window.duration - meanSpeed * meanSpeed;
  const bool quiet = variance <= m_parameters.rateSigma * m_parameters.rateSigma;

  // A steady yaw alone is indistinguishable from bias. Only admit a larger
  // initial offset if the gyro also predicts tilt beyond the observed gravity
  // variation. This initial rest hypothesis can include a simultaneous slow pan.
  const bool unexplainedTilt =
      Norm(Cross(m_window.integratedRate, accel)) > m_parameters.forceVariation;
  m_window = {};
  const bool plausibleBias = m_biasWindows == 0
                                 ? meanSpeed <= m_parameters.initialBiasLimit || unexplainedTilt
                                 : meanSpeed <= m_parameters.refinementLimit;
  if (!quiet || !plausibleBias)
    return residual;

  m_biasWindows = std::min(m_biasWindows + 1, 10u);
  for (size_t i = 0; i < mean.size(); ++i)
    m_bias[i] += mean[i] / m_biasWindows;
  return Subtract(gyro, m_bias);
}
