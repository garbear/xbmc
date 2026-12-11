/*
 *  Copyright (C) 2026 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#pragma once

#include "utils/math/Quaternion.h"

namespace KODI::GAME
{
/*!
 * \brief Different views for displaying controller icons
 *
 * The following views are currently available:
 *
 *  - FRONT: Displays the controller as if viewed from the front
 *  - OVERHEAD: Displays the controller as if viewed from above
 */
enum class ControllerOrientation
{
  FRONT,
  OVERHEAD,
};

/*!
 * \brief Express an icon rotation in GUI axes (right, down, away from the camera)
 *
 * Both views map the session’s right axis to screen right. World up points up
 * the screen in the front view and toward the camera in the overhead view.
 */
constexpr UTILS::Quaternion ControllerIconRotationInView(
    const UTILS::Quaternion& rotation, ControllerOrientation view = ControllerOrientation::FRONT)
{
  if (view == ControllerOrientation::OVERHEAD)
    return {rotation.x, rotation.z, -rotation.y, rotation.w};

  return {rotation.x, -rotation.y, -rotation.z, rotation.w};
}
} // namespace KODI::GAME
