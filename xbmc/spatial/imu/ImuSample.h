/*
 *  Copyright (C) 2026 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#pragma once

#include "spatial/SampleStamp.h"

#include <array>
#include <optional>

namespace KODI::SPATIAL
{
/*!
 * \brief IMU sample containing angular rate and specific force measurements
 *
 * Both measurements use the same right-handed sensor frame. Angular rate is
 * in rad/s. Specific force is f = a - g in m/s² and points up at rest.
 */
struct ImuSample
{
  /// @brief Sensor frame identifier for this IMU sample
  FrameId sensor;

  /// @brief Timestamp for this IMU sample
  SampleStamp stamp;

  /// @brief Angular rate measurement in rad/s
  std::optional<std::array<double, 3>> angularRate;

  /// @brief Specific force measurement in m/s²
  std::optional<std::array<double, 3>> specificForce;
};
} // namespace KODI::SPATIAL
