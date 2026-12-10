/*
 *  Copyright (C) 2026 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#include "ImuAttitudeEstimator.h"

#include "spatial/Gravity.h"

#include <algorithm>
#include <cmath>
#include <utility>

using namespace KODI::SPATIAL;

namespace
{
using Vector = std::array<double, 3>;
constexpr double WINDOW_SECONDS = 3.0;
constexpr double HALF_WINDOW = WINDOW_SECONDS / 2.0;
constexpr double RATE_SMOOTHING_SECONDS = 0.1;

double Dot(const Vector& a, const Vector& b)
{
  return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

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

CImuAttitudeEstimator::CImuAttitudeEstimator(ImuBiasParameters parameters,
                                             ImuCalibration calibration)
  : m_parameters(parameters),
    m_calibration(std::move(calibration))
{
}

void CImuAttitudeEstimator::Reset()
{
  m_rotation.reset();
  m_gravityUp.reset();
  ResetBias();
}

void CImuAttitudeEstimator::SetCalibrationSeed(const ImuCalibration& seed,
                                               bool measuredOnConnection)
{
  m_seed = seed;
  m_measuredOnConnection = measuredOnConnection;
  if (m_seed.rateBias &&
      !std::ranges::all_of(*m_seed.rateBias, [](double rate) { return std::isfinite(rate); }))
    m_seed.rateBias.reset();
  if (m_seed.rateNoise && (!std::isfinite(*m_seed.rateNoise) || *m_seed.rateNoise < 0.0))
    m_seed.rateNoise.reset();
  if (m_seed.forceNoise && (!std::isfinite(*m_seed.forceNoise) || *m_seed.forceNoise < 0.0))
    m_seed.forceNoise.reset();
  ResetBias();
}

void CImuAttitudeEstimator::ResetBias()
{
  m_lowMotion = false;
  m_window = {};
  m_estimated = {};
  m_quietRate.reset();
  m_smoothedRate = {};
  m_biasWindows = m_measuredOnConnection && m_seed.rateBias ? 1 : 0;
}

void CImuAttitudeEstimator::Update(const ImuSample& sample,
                                   const Quaternion& sensorToBody,
                                   double dt)
{
  const Vector force = sample.specificForce ? Subtract(*sample.specificForce,
                                                       m_calibration.forceBias.value_or(Vector{}))
                                            : Vector{};
  const Vector accel = sensorToBody.Rotate(force);
  const double magnitude = Norm(accel);
  const bool nearGravity = std::abs(magnitude - GRAVITY) < 0.12 * GRAVITY;
  const bool validGyro =
      sample.angularRate &&
      std::ranges::all_of(*sample.angularRate, [](double rate) { return std::isfinite(rate); });

  if (!m_rotation || !validGyro)
  {
    Reset();

    if (nearGravity)
    {
      m_gravityUp = Vector{accel[0] / magnitude, accel[1] / magnitude, accel[2] / magnitude};
      if (!validGyro)
        return;

      m_rotation = GravityAlignedOrientation(*m_gravityUp);
    }

    return;
  }

  auto& q = *m_rotation;
  const Vector rate = sensorToBody.Rotate(CorrectBias(force, magnitude, *sample.angularRate, dt));
  q = Integrate(q, rate, dt);

  if (nearGravity)
  {
    // The cross product has no component about gravity, so it cannot correct heading.
    const Vector predictedUp = q.Inverse().Rotate({0.0, 1.0, 0.0});
    q = Integrate(q, Cross(accel, predictedUp), 2.0 * dt / magnitude);
  }
}

std::optional<PoseVector> CImuAttitudeEstimator::WorldUp() const
{
  if (m_rotation)
    return m_rotation->Inverse().Rotate({0.0, 1.0, 0.0});

  return m_gravityUp;
}

double CImuAttitudeEstimator::QuietHeadingRate(const Quaternion& sensorToBody) const
{
  if (!m_quietRate || !m_rotation)
    return 0.0;

  const Vector bias = m_estimated.rateBias.value_or(m_seed.rateBias.value_or(Vector{}));
  return (*m_rotation * sensorToBody).Rotate(Subtract(*m_quietRate, bias))[1];
}

CImuAttitudeEstimator::Vector CImuAttitudeEstimator::CorrectBias(const Vector& accel,
                                                                 double magnitude,
                                                                 const Vector& gyro,
                                                                 double dt)
{
  const Vector bias = m_calibration.rateBias.value_or(
      m_estimated.rateBias.value_or(m_seed.rateBias.value_or(Vector{})));
  const Vector residual = Subtract(gyro, bias);

  if (!(std::abs(magnitude - GRAVITY) <= 0.04 * GRAVITY))
  {
    m_window = {};
    m_smoothedRate = {};
    m_lowMotion = false;
    return residual;
  }

  const double forceVariation =
      std::clamp(6.0 * m_estimated.forceNoise.value_or(m_seed.forceNoise.value_or(0.0)),
                 m_parameters.forceVariation, 2.0 * m_parameters.forceVariation);
  const double rateNoise = m_estimated.rateNoise.value_or(m_seed.rateNoise.value_or(0.0));
  const double quietMean =
      std::clamp(rateNoise, m_parameters.refinementLimit, m_parameters.quietMeanLimit);
  const double quietPeak = std::max(m_parameters.quietPeakRate,
                                    std::min(5.0 * rateNoise, m_parameters.quietPeakLimit));
  const Vector quietResidual = m_quietRate ? Subtract(gyro, *m_quietRate) : residual;
  const double quietSpeed = Norm(quietResidual);
  const bool changingForce =
      m_window.duration > 0.0 && Norm(Subtract(accel, m_window.acceleration)) > forceVariation;

  if (m_window.duration == 0.0 || changingForce)
  {
    m_window = {};
    m_window.acceleration = accel;
  }

  const Vector forceDelta = Subtract(accel, m_window.acceleration);
  const double windowDt = std::min(dt, WINDOW_SECONDS - m_window.duration);
  const double forceChange = Norm(forceDelta);
  m_window.integratedSquaredForceDelta += forceChange * forceChange * windowDt;
  const double firstHalfDt = std::clamp(HALF_WINDOW - m_window.duration, 0.0, windowDt);
  // The difference between the half-window means weights rates most at the midpoint.
  const double midpoint = m_window.duration + windowDt / 2.0;
  const double tiltWeight = 1.0 - std::abs(midpoint - HALF_WINDOW) / HALF_WINDOW;
  m_window.duration += windowDt;
  m_window.integratedSquaredSpeed += Dot(residual, residual) * windowDt;

  for (size_t i = 0; i < residual.size(); ++i)
  {
    m_smoothedRate[i] =
        quietSpeed <= m_parameters.quietPeakLimit
            ? std::lerp(m_smoothedRate[i], quietResidual[i], dt / (RATE_SMOOTHING_SECONDS + dt))
            : 0.0;
    m_window.integratedRate[i] += residual[i] * windowDt;
    m_window.weightedRate[i] += residual[i] * tiltWeight * windowDt;
    m_window.integratedForceDelta[i] += forceDelta[i] * windowDt;
    m_window.firstHalfForceDelta[i] += forceDelta[i] * firstHalfDt;
  }

  m_lowMotion = !changingForce && Norm(m_smoothedRate) <= quietMean && quietSpeed <= quietPeak;

  if (m_window.duration < WINDOW_SECONDS)
    return residual;

  return Subtract(gyro, RefineBias(std::exchange(m_window, {}), bias));
}

CImuAttitudeEstimator::Vector CImuAttitudeEstimator::RefineBias(const BiasWindow& window,
                                                                const Vector& bias)
{
  Vector mean = window.integratedRate;
  for (double& component : mean)
    component /= window.duration;

  const double meanSpeed = Norm(mean);
  const double variance = window.integratedSquaredSpeed / window.duration - meanSpeed * meanSpeed;

  const double meanForceDelta = Norm(window.integratedForceDelta) / window.duration;
  const double forceVariance =
      window.integratedSquaredForceDelta / window.duration - meanForceDelta * meanForceDelta;

  const double maxSigma = 4.0 * m_parameters.rateSigma;
  if (!(variance <= maxSigma * maxSigma))
    return bias;

  m_estimated.forceNoise = std::sqrt(std::max(0.0, forceVariance));
  m_estimated.rateNoise = std::sqrt(std::max(0.0, variance));
  if (m_calibration.rateBias)
    return bias;

  // Average gravity over each half to measure tilt without differentiating noisy samples.
  Vector firstUp{}, lastUp{}, up{};
  for (size_t i = 0; i < up.size(); ++i)
  {
    firstUp[i] = window.acceleration[i] + window.firstHalfForceDelta[i] / HALF_WINDOW;
    lastUp[i] = window.acceleration[i] +
                (window.integratedForceDelta[i] - window.firstHalfForceDelta[i]) / HALF_WINDOW;
    up[i] = (firstUp[i] + lastUp[i]) / 2.0;
  }
  const Vector gyroTilt = Cross(Cross(up, window.weightedRate), up);
  const double gyroScale = 1.0 / (Dot(up, up) * HALF_WINDOW);
  const Vector gravityTilt = Cross(lastUp, firstUp);
  const double gravityScale = 1.0 / (Norm(firstUp) * Norm(lastUp) * HALF_WINDOW);

  // If the reference predicts tilt against steady gravity, use the observed mean
  // for quiet-motion detection. Its heading component is ambiguous for the physical pose.
  if (!m_measuredOnConnection && meanSpeed <= m_parameters.quietPeakLimit &&
      Norm(gravityTilt) * gravityScale <= m_parameters.refinementLimit)
  {
    const Vector rawMean{bias[0] + mean[0], bias[1] + mean[1], bias[2] + mean[2]};
    const auto reference = m_quietRate.value_or(m_seed.rateBias.value_or(Vector{}));
    if (Norm(Cross(up, Subtract(rawMean, reference))) > Norm(up) * m_parameters.quietPeakRate)
      m_quietRate = rawMean;
  }

  // Gravity constrains only transverse bias. Limit any refinement of the
  // unobservable heading component to an already small residual.
  Vector correction{};
  const bool refineHeading = meanSpeed <= m_parameters.refinementLimit;
  const double alongUp = Dot(up, mean) / Dot(up, up);
  for (size_t i = 0; i < mean.size(); ++i)
    correction[i] = gyroTilt[i] * gyroScale - gravityTilt[i] * gravityScale +
                    (refineHeading ? alongUp * up[i] : 0.0);

  if (Norm(correction) <= 1e-12)
    return bias;

  // Give a consistent stored measurement one window of prior weight.
  if (m_biasWindows == 0 && m_seed.rateBias && Norm(correction) <= m_parameters.refinementLimit)
    m_biasWindows = 1;
  m_biasWindows = std::min(m_biasWindows + 1, 10u);
  Vector updated = bias;
  for (size_t i = 0; i < mean.size(); ++i)
    updated[i] += correction[i] / m_biasWindows;
  m_estimated.rateBias = updated;
  return updated;
}
