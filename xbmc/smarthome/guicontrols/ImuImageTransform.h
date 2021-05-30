/*
 *  Copyright (C) 2026 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#pragma once

#include "utils/TransformMatrix.h"

#include <array>

namespace KODI::SMART_HOME
{
// Rotate a viewer-facing image about its center. The input is a unit
// quaternion (x, y, z, w) in ROS forward/left/up coordinates.
inline TransformMatrix ImuImageTransform(const std::array<double, 4>& orientation,
                                         float centerX,
                                         float centerY,
                                         float pixelRatio)
{
  // The sign stands upright. Controller forward points into the screen,
  // left points to screen left, and up points to the top of the screen.
  const auto [forward, left, up, w] = orientation;
  const double x = -left;
  const double y = -up;
  const double z = forward;
  // The unit quaternion's standard 3x3 rotation matrix. Conjugating by the
  // horizontal pixel scale preserves physical angles with non-square pixels.
  const double aspect = static_cast<double>(pixelRatio);
  TransformMatrix rotation;
  rotation.identity = false;
  rotation.m[0][0] = 1.0 - 2.0 * (y * y + z * z);
  rotation.m[0][1] = 2.0 * (x * y - z * w) / aspect;
  rotation.m[0][2] = 2.0 * (x * z + y * w) / aspect;
  rotation.m[1][0] = 2.0 * (x * y + z * w) * aspect;
  rotation.m[1][1] = 1.0 - 2.0 * (x * x + z * z);
  rotation.m[1][2] = 2.0 * (y * z - x * w);
  rotation.m[2][0] = 2.0 * (x * z - y * w) * aspect;
  rotation.m[2][1] = 2.0 * (y * z + x * w);
  rotation.m[2][2] = 1.0 - 2.0 * (x * x + y * y);
  return TransformMatrix::CreateTranslation(centerX, centerY) * rotation *
         TransformMatrix::CreateTranslation(-centerX, -centerY);
}
} // namespace KODI::SMART_HOME
