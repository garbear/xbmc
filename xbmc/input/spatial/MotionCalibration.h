/*
 *  Copyright (C) 2026 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#pragma once

#include "spatial/Pose.h"

namespace KODI::JOYSTICK
{
/*! \brief Measurements from a user-confirmed stationary controller in its natural resting pose. */
struct MotionCalibration
{
  bool IsValid() const;

  SPATIAL::Quaternion
      neutralOrientation; //!< Body to gravity-aligned reference, with zero heading twist
  SPATIAL::PoseVector gyroBias{}; //!< Mean angular rate in the original sensor axes, rad/s
  double accelerometerNoise{}; //!< RMS magnitude about mean specific force, m/s²
  double gyroNoise{}; //!< RMS magnitude about mean angular rate, rad/s
};
} // namespace KODI::JOYSTICK
