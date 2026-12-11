/*
 *  Copyright (C) 2026 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#pragma once

#include "spatial/Pose.h"

#include <limits>

namespace KODI::SPATIAL
{
/// @brief Standard acceleration due to gravity in m/s²
inline constexpr double GRAVITY = 9.80665;

/// @brief Observed direction of gravity-reference up in body axes.
struct WorldRestTilt
{
  PoseVector up;
  FrameId body;
  SampleStamp stamp;
};

/// @brief Shortest rotation between two unit up directions. Heading about up is arbitrary.
inline Quaternion GravityAlignedOrientation(const PoseVector& bodyUp, const PoseVector& referenceUp)
{
  const auto& [x, y, z] = bodyUp;
  const auto& [a, b, c] = referenceUp;
  const double dot = x * a + y * b + z * c;
  const Quaternion tilt{y * c - z * b, z * a - x * c, x * b - y * a, 1.0 + dot};
  if (dot < 0.0 && std::hypot(tilt.x, tilt.y, tilt.z) < 4 * std::numeric_limits<double>::epsilon())
  {
    // At the antipode choose a perpendicular axis for the half turn.
    const Quaternion halfTurn =
        std::abs(x) >= std::abs(z) ? Quaternion{-y, x, 0, 0} : Quaternion{0, -z, y, 0};
    return *halfTurn.Normalized();
  }
  return *tilt.Normalized();
}
} // namespace KODI::SPATIAL
