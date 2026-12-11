/*
 *  Copyright (C) 2026 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#pragma once

#include "spatial/Pose.h"

namespace KODI::SPATIAL
{
/*! \brief Sensor-axis biases and RMS noise about the mean. Absent fields are unknown. */
struct ImuCalibration
{
  std::optional<PoseVector> forceBias{}; //!< Specific force offset in m/s²
  std::optional<PoseVector> rateBias{}; //!< Angular rate offset in rad/s
  std::optional<double> forceNoise{}; //!< RMS magnitude of force fluctuations in m/s²
  std::optional<double> rateNoise{}; //!< RMS magnitude of rate fluctuations in rad/s
};

struct StationaryImuMeasurement
{
  PoseVector bodyUp; //!< Unit up direction observed in body axes
  PoseVector gyroBias; //!< Mean angular rate in sensor axes, rad/s
  double accelerometerNoise; //!< RMS specific force about the mean, m/s²
  double gyroNoise; //!< RMS angular rate about the mean, rad/s

  static bool ValidSensorStatistics(const PoseVector& gyroBias,
                                    double accelerometerNoise,
                                    double gyroNoise);
};
} // namespace KODI::SPATIAL
