/*
 *  Copyright (C) 2026 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#include "MotionCalibration.h"

#include "spatial/imu/StationaryImuCalibration.h"

#include <cmath>

using namespace KODI;
using namespace JOYSTICK;

bool MotionCalibration::IsValid() const
{
  const auto& [x, y, z, w] = neutralOrientation;
  return std::abs(x * x + y * y + z * z + w * w - 1.0) <= 1e-6 &&
         SPATIAL::StationaryImuMeasurement::ValidSensorStatistics(gyroBias, accelerometerNoise,
                                                                  gyroNoise);
}
