/*
 *  Copyright (C) 2026 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#include "ImuOrientation.h"

#include <algorithm>
#include <cmath>
#include <numbers>

using namespace KODI::SMART_HOME;

namespace
{
using Quaternion = CImuOrientation::Quaternion;
using Vector = std::array<double, 3>;

// Standard gravity in m/s²
constexpr double GRAVITY = 9.80665;

// Use specific force within 15% of gravity to correct tilt
constexpr double GRAVITY_TOLERANCE = 0.15 * GRAVITY;

// A half-second gap marks a discontinuity in controller motion
constexpr double MAX_INTERVAL = 0.5;

// Correct small tilt errors with a one-second time constant
constexpr double TILT_GAIN = 1.0;

constexpr double RAD_PER_DEG = std::numbers::pi / 180.0;

// A three-second rest window spans about 180 samples at the pad's 60 Hz
constexpr double CALIBRATION_SECONDS = 3.0;

// Stationary specific force varied by up to 0.24 m/s² on the DualSense.
// Require a stable direction and magnitude close to standard gravity.
constexpr double STILL_ACCEL_DELTA = 0.03 * GRAVITY;
constexpr double STILL_GRAVITY_TOLERANCE = 0.04 * GRAVITY;

// The stationary pad peaked at 0.50 °/s, with 0.14 °/s RMS variation
constexpr double STILL_PEAK_RATE = 0.65 * RAD_PER_DEG;
constexpr double STILL_RATE_SIGMA = 0.22 * RAD_PER_DEG;

// A level yaw turn has no accelerometer signature. Limit the first offset
// to 0.20 °/s; once calibrated, admit corrections of at most 0.05 °/s.
constexpr double INITIAL_BIAS_LIMIT = 0.20 * RAD_PER_DEG;
constexpr double REFINEMENT_LIMIT = 0.05 * RAD_PER_DEG;

// Average the first ten qualified windows equally, then learn one tenth
// of each window to smooth changes over roughly thirty seconds of rest.
constexpr unsigned int MAX_BIAS_WINDOWS = 10;

double Norm(const Vector& v)
{
  return std::hypot(std::hypot(v[0], v[1]), v[2]);
}

Vector Subtract(const Vector& a, const Vector& b)
{
  return {a[0] - b[0], a[1] - b[1], a[2] - b[2]};
}

Quaternion Rotate(const Quaternion& orientation, const Vector& rate, double seconds)
{
  const auto& [x, y, z, w] = orientation;
  const double speed = Norm(rate);
  if (speed == 0.0)
    return orientation;

  // Multiply on the right because the angular velocity is in the body frame
  const double halfAngle = 0.5 * seconds * speed;
  const double scale = std::sin(halfAngle) / speed;
  const double dx = rate[0] * scale, dy = rate[1] * scale, dz = rate[2] * scale;
  const double dw = std::cos(halfAngle);
  Quaternion result{w * dx + x * dw + y * dz - z * dy, w * dy - x * dz + y * dw + z * dx,
                    w * dz + x * dy - y * dx + z * dw, w * dw - x * dx - y * dy - z * dz};
  const auto& [qx, qy, qz, qw] = result;
  const double norm = std::sqrt(qx * qx + qy * qy + qz * qz + qw * qw);
  for (double& component : result)
    component /= norm;
  return result;
}
} // namespace

std::optional<CImuOrientation::Quaternion> CImuOrientation::Update(
    const std::array<double, 3>& acceleration,
    const std::array<double, 3>& angularVelocity,
    double timeSeconds)
{
  const auto& [ax, ay, az] = acceleration;
  if (!std::isfinite(timeSeconds) || !std::isfinite(Norm(angularVelocity)))
  {
    Reset();
    return {};
  }

  const double interval = timeSeconds - m_lastTime;
  m_lastTime = timeSeconds;
  const double magnitude = Norm(acceleration);
  const bool nearGravity = std::abs(magnitude - GRAVITY) <= GRAVITY_TOLERANCE;
  if (!m_orientation || interval < 0.0 || interval > MAX_INTERVAL)
  {
    Reset();
    if (nearGravity)
    {
      // With zero heading, roll and pitch rotate the measured up vector to +Z
      const double halfRoll = 0.5 * std::atan2(ay, az);
      const double halfPitch = 0.5 * std::atan2(-ax, std::hypot(ay, az));
      const double sr = std::sin(halfRoll), cr = std::cos(halfRoll);
      const double sp = std::sin(halfPitch), cp = std::cos(halfPitch);
      m_orientation = Quaternion{sr * cp, cr * sp, -sr * sp, cr * cp};
    }
    return m_orientation;
  }

  const Vector rate = CorrectGyroBias(acceleration, magnitude, angularVelocity, interval);
  m_orientation = Rotate(*m_orientation, rate, interval);
  if (nearGravity)
  {
    // Cross measured and predicted up in the body frame. Gravity constrains
    // only the components of angular error perpendicular to vertical.
    const auto& [x, y, z, w] = *m_orientation;
    const Vector up{2.0 * (x * z - w * y), 2.0 * (y * z + w * x), 1.0 - 2.0 * (x * x + y * y)};
    const double scale = TILT_GAIN / magnitude;
    const Vector correction{(ay * up[2] - az * up[1]) * scale, (az * up[0] - ax * up[2]) * scale,
                            (ax * up[1] - ay * up[0]) * scale};
    m_orientation = Rotate(*m_orientation, correction, interval);
  }
  return m_orientation;
}

CImuOrientation::Vector CImuOrientation::CorrectGyroBias(const Vector& acceleration,
                                                         double accelMagnitude,
                                                         const Vector& angularVelocity,
                                                         double interval)
{
  const Vector residual = Subtract(angularVelocity, m_gyroBias);
  const double speed = Norm(residual);
  if (!(std::abs(accelMagnitude - GRAVITY) <= STILL_GRAVITY_TOLERANCE) || speed > STILL_PEAK_RATE)
  {
    m_still = {};
    return residual;
  }
  if (m_still.duration == 0 ||
      Norm(Subtract(acceleration, m_still.initialAcceleration)) > STILL_ACCEL_DELTA)
  {
    m_still = {};
    m_still.initialAcceleration = acceleration;
  }

  // Weight by elapsed time so irregular delivery does not bias the average
  m_still.duration += interval;
  m_still.integratedSquaredSpeed += speed * speed * interval;
  for (std::size_t i = 0; i < residual.size(); ++i)
    m_still.integratedRate[i] += residual[i] * interval;
  if (m_still.duration < CALIBRATION_SECONDS)
    return residual;

  Vector mean = m_still.integratedRate;
  for (double& component : mean)
    component /= m_still.duration;
  const double meanSpeed = Norm(mean);
  // Sum of the three axis variances, E[|w|²] - |E[w]|², in (rad/s)²
  const double variance = m_still.integratedSquaredSpeed / m_still.duration - meanSpeed * meanSpeed;
  m_still = {};
  if (variance > STILL_RATE_SIGMA * STILL_RATE_SIGMA ||
      meanSpeed > (m_biasWindows == 0 ? INITIAL_BIAS_LIMIT : REFINEMENT_LIMIT))
    return residual;

  m_biasWindows = std::min(m_biasWindows + 1, MAX_BIAS_WINDOWS);
  for (std::size_t i = 0; i < mean.size(); ++i)
    m_gyroBias[i] += mean[i] / m_biasWindows;
  return Subtract(angularVelocity, m_gyroBias);
}

void CImuOrientation::Reset()
{
  m_orientation.reset();
  m_gyroBias = {};
  m_biasWindows = 0;
  m_still = {};
}
