/*
 *  Copyright (C) 2026 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#pragma once

#include "input/spatial/MotionState.h"

#include <chrono>

namespace KODI::INPUT
{
/*!
 * \brief A motion reading with its receipt time and the sensors reported
 */
struct MotionSample
{
  MotionState state;
  std::chrono::steady_clock::time_point time; // Local callback or poll receipt, no device timestamp
  bool hasRotationRate{false};
  bool discontinuity{false};
  bool hasSpecificForce{true};
};
} // namespace KODI::INPUT
