/*
 *  Copyright (C) 2026 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#pragma once

#include "spatial/imu/ImuAttitudeTracker.h"

namespace KODI::GAME
{
/*!
 * \brief Animate one controller's icon from its measured orientation
 *
 * The icon follows the controller's tilt and relative heading. After a short
 * period of low motion, its displayed heading gradually returns to neutral.
 * The neutral image orientation and recentering affect only the icon.
 */
class CControllerAnimation
{
public:
  /*!
   * \brief Advance the animation with a controller pose sample
   *
   * A missing orientation clears the animation. A new pose stream or a gap
   * longer than 250 ms clears the accumulated heading correction.
   *
   * \param observation Stamped controller orientation and measured quiet-motion state
   * \param iconNeutral Body orientation that the image depicts at zero heading
   */
  void Update(const SPATIAL::AttitudeObservation& observation,
              const UTILS::Quaternion& iconNeutral = {});

  static UTILS::Quaternion PhysicalRotation(const std::optional<SPATIAL::PoseSample>& pose,
                                            std::chrono::steady_clock::time_point now);

  /*!
   * \brief Get the icon's rotation in the gravity-aligned session axes
   *
   * \param now Local steady-clock time at which to display the icon
   * \return The icon rotation, or identity if no orientation is available,
   *         now precedes receipt of the last sample, or its age exceeds 250 ms
   */
  UTILS::Quaternion GetRotation(std::chrono::steady_clock::time_point now) const;

private:
  UTILS::Quaternion m_rotation;
  UTILS::Quaternion m_iconNeutral;
  static constexpr auto MAX_AGE = std::chrono::milliseconds(250);
  std::optional<SPATIAL::PoseStamp> m_lastSample;

  /// @brief Elapsed low-motion time in seconds
  double m_quietTime{0.0};

  /// @brief Half the heading correction angle in radians about the gravity-aligned up axis
  double m_halfHeadingOffset{0.0};
};
} // namespace KODI::GAME
