/*
 *  Copyright (C) 2026 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#include "VehicleLabel.h"

#include "spatial/Attitude.h"
#include "utils/StringUtils.h"

#include <cmath>
#include <numbers>

using namespace KODI;
using namespace SMART_HOME;

namespace
{
bool Fresh(const SPATIAL::SampleStamp& stamp, std::chrono::steady_clock::time_point now)
{
  return stamp.received <= now && now - stamp.received <= std::chrono::seconds(1);
}

std::string Degrees(const std::optional<SPATIAL::AngleEstimate>& angle,
                    bool uncertainty,
                    bool wrap = false)
{
  if (!angle || (uncertainty && !angle->variance))
    return {};
  const auto radians = uncertainty ? std::sqrt(*angle->variance) : angle->radians;
  double degrees = radians * 180.0 / std::numbers::pi;
  if (wrap && !uncertainty)
    degrees = std::fmod(std::round(degrees * 10.0) / 10.0 + 360.0, 360.0);
  return StringUtils::Format("{:.1f} °", degrees == 0.0 ? 0.0 : degrees);
}
} // namespace

std::string KODI::SMART_HOME::FormatVehicleSpeed(
    int info,
    const std::optional<SPATIAL::LongitudinalVelocity>& velocity,
    std::chrono::steady_clock::time_point now,
    CSpeed::Unit unit,
    const std::string& unitLabel)
{
  if (!velocity || !Fresh(velocity->stamp, now))
    return {};
  const bool uncertainty = info == SMARTHOME_FORWARD_SPEED_STD_DEV;
  // Beaufort is an ordinal wind-force scale. Intervals have no fixed speed equivalent.
  if (uncertainty && (!velocity->variance || unit == CSpeed::UnitBeaufort))
    return {};
  const double value = uncertainty ? std::sqrt(*velocity->variance) : velocity->metresPerSecond;
  if (!std::isfinite(value))
    return {};
  const auto speed = CSpeed::CreateFromMetresPerSecond(std::abs(value));
  return StringUtils::Format("{}{}{}", value < 0.0 ? "-" : "", speed.ToString(unit, 1), unitLabel);
}

std::string KODI::SMART_HOME::FormatVehicleAttitude(
    int info,
    const std::optional<SPATIAL::PoseSample>& attitude,
    std::chrono::steady_clock::time_point now)
{
  if (!attitude || !Fresh(attitude->stamp, now))
    return {};
  const auto& pose = attitude->estimate;
  if (info == SMARTHOME_TILT || info == SMARTHOME_TILT_STD_DEV)
    return Degrees(SPATIAL::GetTilt(pose, {0, 0, 1}, {0, 0, 1}), info == SMARTHOME_TILT_STD_DEV);

  const auto angles = SPATIAL::GetEulerAngles(pose);
  switch (info)
  {
    case SMARTHOME_ROLL:
    case SMARTHOME_ROLL_STD_DEV:
      return Degrees(angles.roll, info == SMARTHOME_ROLL_STD_DEV);
    case SMARTHOME_PITCH:
    case SMARTHOME_PITCH_STD_DEV:
      return Degrees(angles.pitch, info == SMARTHOME_PITCH_STD_DEV);
    case SMARTHOME_YAW:
    case SMARTHOME_YAW_STD_DEV:
      return Degrees(angles.yaw, info == SMARTHOME_YAW_STD_DEV, true);
    default:
      return {};
  }
}
