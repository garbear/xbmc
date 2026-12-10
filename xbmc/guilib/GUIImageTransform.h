/*
 *  Copyright (C) 2026 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#pragma once

#include "utils/Geometry.h"
#include "utils/Quaternion.h"
#include "utils/TransformMatrix.h"

namespace KODI::GUILIB
{
// Rotate about the image center in physical pixel units. The caller supplies
// a unit quaternion in GUI axes and the depth scale for its camera.
inline TransformMatrix ImageRotation(const UTILS::Quaternion& rotation,
                                     const CPoint& center,
                                     float pixelRatio,
                                     float depthScale = 1.0f)
{
  TransformMatrix transform;
  if (rotation.SameRotation({}))
    return transform;

  const auto matrix = rotation.ToRotationMatrix();
  const double aspect = static_cast<double>(pixelRatio);
  const std::array<double, 3> scale{1.0 / aspect, 1.0, static_cast<double>(depthScale)};
  transform.SetTranslation(center.x, center.y, 0);
  transform.identity = false;
  for (size_t row = 0; row < matrix.size(); ++row)
  {
    transform.m[row][0] = matrix[row][0] * scale[row] * aspect;
    transform.m[row][1] = matrix[row][1] * scale[row];
    transform.m[row][2] = matrix[row][2] * scale[row];
    transform.m[row][3] -= transform.m[row][0] * center.x + transform.m[row][1] * center.y;
  }
  return transform;
}
} // namespace KODI::GUILIB
