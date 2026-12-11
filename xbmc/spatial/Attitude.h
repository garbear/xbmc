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
struct AngleEstimate
{
  double radians;
  std::optional<double> variance; // rad²
};

struct EulerAngles
{
  std::optional<AngleEstimate> roll;
  std::optional<AngleEstimate> pitch;
  std::optional<AngleEstimate> yaw;
};

// Fixed-axis X, Y, Z angles for R_AB = Rz(yaw) Ry(pitch) Rx(roll).
// Yaw is relative to A. Roll and yaw are undefined at vertical pitch.
EulerAngles GetEulerAngles(const PoseEstimate& pose);

// Angle between body up rotated into A and reference up. Both inputs are unit directions.
std::optional<AngleEstimate> GetTilt(const PoseEstimate& pose,
                                     const PoseVector& bodyUp,
                                     const PoseVector& referenceUp);

// Convert a covariance of fixed-axis RPY coordinates to left angular errors expressed in A.
std::optional<PoseMatrix> FromEulerCovariance(const Quaternion& orientation,
                                              const PoseMatrix& covariance);
} // namespace KODI::SPATIAL
