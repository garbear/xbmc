/*
 *  Copyright (C) 2026 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <optional>

namespace KODI::UTILS
{
/*!
 * \brief Hamilton quaternion stored in (x, y, z, w) order.
 *
 * A unit quaternion q_AB maps vectors from frame B into frame A.
 * The default value is the identity rotation.
 */
struct Quaternion
{
  double x{0.0};
  double y{0.0};
  double z{0.0};
  double w{1.0};

  /*!
   * \brief Compute the Hamilton product.
   *
   * \param b Right-hand factor, applied first when composing rotations.
   *
   * \return The product q_AC when this quaternion is q_AB and b is q_BC.
   */
  constexpr Quaternion operator*(const Quaternion& b) const
  {
    return {w * b.x + x * b.w + y * b.z - z * b.y, w * b.y - x * b.z + y * b.w + z * b.x,
            w * b.z + x * b.y - y * b.x + z * b.w, w * b.w - x * b.x - y * b.y - z * b.z};
  }

  /*!
   * \brief Scale this quaternion to unit length.
   *
   * \return A normalized copy, or std::nullopt for a zero or non-finite quaternion.
   */
  std::optional<Quaternion> Normalized() const
  {
    const double scale = std::max({std::abs(x), std::abs(y), std::abs(z), std::abs(w)});
    if (scale == 0.0 || !std::isfinite(scale))
      return std::nullopt;

    const Quaternion q{x / scale, y / scale, z / scale, w / scale};

    const double norm = std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w);
    if (!std::isfinite(norm))
      return std::nullopt;

    return Quaternion{q.x / norm, q.y / norm, q.z / norm, q.w / norm};
  }

  /*!
   * \brief Invert the rotation represented by this unit quaternion.
   *
   * \return The reverse rotation q_BA for the original rotation q_AB.
   */
  constexpr Quaternion Inverse() const { return {-x, -y, -z, w}; }

  /*!
   * \brief Rotate a vector using this unit quaternion q_AB.
   *
   * \param v Vector expressed in frame B.
   *
   * \return The vector expressed in frame A.
   */
  constexpr std::array<double, 3> Rotate(const std::array<double, 3>& v) const
  {
    const Quaternion result = *this * Quaternion{v[0], v[1], v[2], 0.0} * Inverse();
    return {result.x, result.y, result.z};
  }

  /*!
   * \brief Compare the rotations of two unit quaternions, treating q and -q as equivalent.
   *
   * \param b Unit quaternion to compare with this one.
   * \param minAbsDot Minimum absolute dot product, the cosine of half the maximum allowed angle.
   *
   * \return True if the absolute dot product meets or exceeds minAbsDot.
   */
  bool SameRotation(const Quaternion& b, double minAbsDot = 1.0 - 1e-12) const
  {
    return std::abs(x * b.x + y * b.y + z * b.z + w * b.w) >= minAbsDot;
  }

  /*!
   * \brief Convert this unit quaternion to a rotation matrix.
   *
   * \return A row-major 3-by-3 matrix that applies the rotation to column vectors.
   */
  constexpr std::array<std::array<double, 3>, 3> ToRotationMatrix() const
  {
    return {{{1.0 - 2.0 * (y * y + z * z), 2.0 * (x * y - z * w), 2.0 * (x * z + y * w)},
             {2.0 * (x * y + z * w), 1.0 - 2.0 * (x * x + z * z), 2.0 * (y * z - x * w)},
             {2.0 * (x * z - y * w), 2.0 * (y * z + x * w), 1.0 - 2.0 * (x * x + y * y)}}};
  }
};
} // namespace KODI::UTILS
