/*
 *  Copyright (C) 2026 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#include "ControllerAnimation.h"

#include <algorithm>
#include <cmath>
#include <numbers>

using namespace KODI;
using namespace GAME;

namespace
{
/// @brief The rate at which the controller icon returns to its nominal orientation
constexpr double RETURN_RATE = 24.0 * std::numbers::pi / 180.0;

/// @brief The duration to hold the controller icon in its current orientation before returning
constexpr double HOLD_SECONDS = 0.5;
} // namespace

void CControllerAnimation::Update(const SPATIAL::AttitudeObservation& observation,
                                  const UTILS::Quaternion& iconNeutral)
{
  const auto& sample = observation.pose;
  const auto& orientation = sample.estimate.Orientation();
  if (!orientation)
  {
    *this = {};
    return;
  }

  const auto q = *orientation * iconNeutral.Inverse();

  const bool same = m_lastSample && sample.stamp.SameStream(*m_lastSample) &&
                    iconNeutral.SameRotation(m_iconNeutral);
  const auto elapsed = same ? sample.stamp.ElapsedSince(*m_lastSample) : std::nullopt;

  if (same && !elapsed)
    return;

  if (!same || *elapsed > MAX_AGE)
  {
    *this = {};
    m_rotation = q;
    m_iconNeutral = iconNeutral;
    m_lastSample = sample.stamp;
    return;
  }

  const double dt = std::chrono::duration<double>(*elapsed).count();

  m_lastSample = sample.stamp;
  m_quietTime = observation.lowMotion ? m_quietTime + dt : 0.0;
  m_halfHeadingOffset -= 0.5 * observation.quietHeadingRate * dt;

  const double halfHeading =
      std::remainder(std::atan2(q.y, q.w) + m_halfHeadingOffset, std::numbers::pi);
  const double returnTime = std::clamp(m_quietTime - HOLD_SECONDS, 0.0, dt);
  const double step = 0.5 * RETURN_RATE * returnTime;
  const double unwind = std::clamp(halfHeading, -step, step);

  m_halfHeadingOffset = std::remainder(m_halfHeadingOffset - unwind, std::numbers::pi);

  const UTILS::Quaternion offset{0.0, std::sin(m_halfHeadingOffset), 0.0,
                                 std::cos(m_halfHeadingOffset)};
  UTILS::Quaternion displayed = offset * q;

  if (returnTime > 0.0)
  {
    // At rest, suppress sub-degree tilt noise and settle a face-up icon exactly level.
    if (std::hypot(q.x, q.z) < 0.01)
    {
      const double remaining = halfHeading - unwind;
      displayed = {0.0, std::sin(remaining), 0.0, std::cos(remaining)};
    }
    else if (displayed.SameRotation(m_rotation, std::cos(0.05 * std::numbers::pi / 180.0)))
      return;
  }

  m_rotation = displayed;
}

UTILS::Quaternion CControllerAnimation::GetRotation(std::chrono::steady_clock::time_point now) const
{
  if (!m_lastSample || now < m_lastSample->received || now - m_lastSample->received > MAX_AGE)
    return {};

  return m_rotation;
}

UTILS::Quaternion CControllerAnimation::PhysicalRotation(
    const std::optional<SPATIAL::PoseSample>& pose, std::chrono::steady_clock::time_point now)
{
  if (!pose || now < pose->stamp.received || now - pose->stamp.received > MAX_AGE)
    return {};
  return pose->estimate.Orientation().value_or(UTILS::Quaternion{});
}
