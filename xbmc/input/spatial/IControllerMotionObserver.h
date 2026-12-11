/*
 *  Copyright (C) 2026 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#pragma once

#include "spatial/Pose.h"
#include "spatial/imu/ImuSample.h"

namespace KODI::JOYSTICK
{
class IControllerMotionObserver
{
public:
  virtual ~IControllerMotionObserver() = default;

  /*! \brief Each accepted physical measurement and its sensor-frame pose at the same instant. */
  virtual void OnControllerMotion(const SPATIAL::ImuSample& sample,
                                  const std::optional<SPATIAL::PoseSample>& pose) = 0;
};
} // namespace KODI::JOYSTICK
