/*
 *  Copyright (C) 2026 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#pragma once

#include "utils/math/Quaternion.h"

namespace KODI::SPATIAL
{
/// @brief Standard acceleration due to gravity in m/s²
inline constexpr double GRAVITY = 9.80665;

/// @brief Shortest rotation from measured up to +Y. At the antipode any horizontal axis works.
inline UTILS::Quaternion GravityAlignedOrientation(const std::array<double, 3>& up)
{
  const UTILS::Quaternion tilt{-up[2], 0.0, up[0], 1.0 + up[1]};
  return tilt.Normalized().value_or(UTILS::Quaternion{1.0, 0.0, 0.0, 0.0});
}
} // namespace KODI::SPATIAL
