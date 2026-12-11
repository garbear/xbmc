/*
 *  Copyright (C) 2026 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#pragma once

#include "IVehicleHUD.h"
#include "guilib/guiinfo/GUIInfoLabels.h"
#include "utils/Speed.h"

#include <chrono>
#include <string>

namespace KODI::SMART_HOME
{
std::string FormatVehicleSpeed(int info,
                               const std::optional<SPATIAL::LongitudinalVelocity>& velocity,
                               std::chrono::steady_clock::time_point now,
                               CSpeed::Unit unit,
                               const std::string& unitLabel);

std::string FormatVehicleAttitude(int info,
                                  const std::optional<SPATIAL::PoseSample>& attitude,
                                  std::chrono::steady_clock::time_point now);
} // namespace KODI::SMART_HOME
