/*
 *  Copyright (C) 2026 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#pragma once

#include "utils/Geometry.h"
#include "utils/TransformMatrix.h"
#include "utils/math/Quaternion.h"

namespace KODI::GUILIB
{
/*!
 * \brief Rotate about the image center in physical pixel units
 *
 * The caller supplies a unit quaternion in GUI axes and the depth scale for
 * its camera.
 *
 * \param rotation The rotation to apply as a unit quaternion in GUI axes
 * \param center The center of the image in physical pixel units
 * \param pixelRatio The pixel aspect ratio
 * \param depthScale The depth scale for the camera
 *
 * \return The transformation matrix representing the rotation
 */
TransformMatrix ImageRotation(const UTILS::Quaternion& rotation,
                              const CPoint& center,
                              float pixelRatio,
                              float depthScale = 1.0f);
} // namespace KODI::GUILIB
