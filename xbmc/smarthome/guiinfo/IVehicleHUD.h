/*
 *  Copyright (C) 2026 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#pragma once

#include "spatial/Pose.h"
#include "spatial/Velocity.h"

namespace KODI::SMART_HOME
{
struct VehicleSnapshot
{
  std::optional<SPATIAL::PoseSample> attitude;
  std::optional<SPATIAL::LongitudinalVelocity> velocity;
};

class IVehicleHUD
{
public:
  virtual ~IVehicleHUD() = default;

  // Subscribe on first use. Each observed quantity retains its own sample stamp.
  virtual VehicleSnapshot GetVehicle(const std::string& vehicleName) = 0;
};
} // namespace KODI::SMART_HOME
