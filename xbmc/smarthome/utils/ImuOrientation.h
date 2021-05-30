/*
 *  Copyright (C) 2026 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#pragma once

#include <array>
#include <optional>

namespace KODI::SMART_HOME
{
class CImuOrientation
{
public:
  using Quaternion = std::array<double, 4>;

  //! Return a unit body-to-world quaternion in x, y, z, w order. The first
  //! near-1g sample levels the device and defines zero heading. Until then the
  //! result is empty. Sustained rest estimates gyro bias for subsequent motion.
  //! Supply body-frame m/s², rad/s and monotonic seconds.
  std::optional<Quaternion> Update(const std::array<double, 3>& acceleration,
                                   const std::array<double, 3>& angularVelocity,
                                   double timeSeconds);
  void Reset();

private:
  using Vector = std::array<double, 3>;

  Vector CorrectGyroBias(const Vector& acceleration,
                         double accelMagnitude,
                         const Vector& angularVelocity,
                         double interval);

  struct StillWindow
  {
    // First specific force (m/s²), used to detect tilt and changes in force
    Vector initialAcceleration{};
    // Time integrals of residual gyro velocity and its squared norm
    Vector integratedRate{};
    double integratedSquaredSpeed{0};
    // Seconds represented by the accumulated samples
    double duration{0};
  };

  StillWindow m_still;
  Vector m_gyroBias{};
  unsigned int m_biasWindows{0};
  std::optional<Quaternion> m_orientation;
  double m_lastTime{0.0};
};
} // namespace KODI::SMART_HOME
