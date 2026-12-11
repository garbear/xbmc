/*
 *  Copyright (C) 2026 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#include "Attitude.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <numeric>

namespace KODI::SPATIAL
{
namespace
{
constexpr double SINGULAR = 1e-12;

double Project(const PoseVector& a, const PoseMatrix& covariance, const PoseVector& b)
{
  double result{};
  for (size_t i = 0; i < 3; ++i)
    result += a[i] * std::inner_product(covariance[i].begin(), covariance[i].end(), b.begin(), 0.0);
  return result;
}

std::optional<double> Variance(const PoseEstimate& pose, const PoseVector& gradient)
{
  if (const auto& covariance = pose.Covariance().angle)
  {
    double value{};
    double magnitude{};
    for (size_t i = 0; i < 3; ++i)
      for (size_t j = 0; j < 3; ++j)
      {
        const double term = gradient[i] * (*covariance)[i][j] * gradient[j];
        value += term;
        magnitude += std::abs(term);
      }
    // A rank-deficient covariance can give a small negative roundoff error along its null axis.
    if (std::isfinite(value) && value >= -16 * std::numeric_limits<double>::epsilon() * magnitude)
      return std::max(0.0, value);
  }
  return std::nullopt;
}
} // namespace

EulerAngles GetEulerAngles(const PoseEstimate& pose)
{
  EulerAngles angles;
  if (!pose.Orientation())
    return angles;

  const auto r = pose.Orientation()->ToRotationMatrix();
  const double horizontal = std::hypot(r[0][0], r[1][0]);
  angles.pitch = AngleEstimate{std::atan2(-r[2][0], horizontal), std::nullopt};
  if (horizontal <= SINGULAR)
    return angles;

  const double cy = r[0][0] / horizontal;
  const double sy = r[1][0] / horizontal;
  const double tanPitch = -r[2][0] / horizontal;
  angles.roll = AngleEstimate{std::atan2(r[2][1], r[2][2]),
                              Variance(pose, {cy / horizontal, sy / horizontal, 0.0})};
  angles.pitch->variance = Variance(pose, {-sy, cy, 0.0});
  angles.yaw = AngleEstimate{std::atan2(r[1][0], r[0][0]),
                             Variance(pose, {cy * tanPitch, sy * tanPitch, 1.0})};
  return angles;
}

std::optional<AngleEstimate> GetTilt(const PoseEstimate& pose,
                                     const PoseVector& bodyUp,
                                     const PoseVector& referenceUp)
{
  if (!pose.Orientation())
    return std::nullopt;
  const auto up = pose.Orientation()->Rotate(bodyUp);
  const PoseVector cross{referenceUp[1] * up[2] - referenceUp[2] * up[1],
                         referenceUp[2] * up[0] - referenceUp[0] * up[2],
                         referenceUp[0] * up[1] - referenceUp[1] * up[0]};
  const double sine = std::hypot(cross[0], cross[1], cross[2]);
  const double cosine = std::inner_product(up.begin(), up.end(), referenceUp.begin(), 0.0);
  AngleEstimate tilt{std::atan2(sine, cosine), std::nullopt};
  if (sine > SINGULAR)
    tilt.variance = Variance(pose, {cross[0] / sine, cross[1] / sine, cross[2] / sine});
  return tilt;
}

std::optional<PoseMatrix> FromEulerCovariance(const Quaternion& orientation,
                                              const PoseMatrix& covariance)
{
  const auto forward = orientation.Rotate({1.0, 0.0, 0.0});
  const double horizontal = std::hypot(forward[0], forward[1]);
  if (horizontal <= SINGULAR)
    return std::nullopt;

  // Columns are the roll, pitch and yaw rotation axes expressed in the reference frame.
  const PoseMatrix jacobian{{{forward[0], -forward[1] / horizontal, 0.0},
                             {forward[1], forward[0] / horizontal, 0.0},
                             {forward[2], 0.0, 1.0}}};
  PoseMatrix result{};
  for (size_t i = 0; i < 3; ++i)
    for (size_t j = 0; j < 3; ++j)
      result[i][j] = Project(jacobian[i], covariance, jacobian[j]);
  return result;
}
} // namespace KODI::SPATIAL
