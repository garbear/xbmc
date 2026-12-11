/*
 *  Copyright (C) 2026 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#pragma once

#include <array>
#include <chrono>

namespace KODI::JOYSTICK
{
/*!
 * \brief Raw accelerometer and gyroscope readings in sensor axes
 *
 * The axes follow SDL's sensor coordinate system: for a controller held in
 * front of you, X points right, Y points up and Z points towards you.
 */
struct MotionState
{
  std::array<float, 3> accelerometer{}; // specific force in m/s², up at rest
  std::array<float, 3> gyroscope{}; // rad/s, counter-clockwise positive
};

/*! \brief A motion reading with its receipt time and the sensors reported. */
struct MotionSample
{
  MotionState state;
  std::chrono::steady_clock::time_point time; // Local callback or poll receipt, no device timestamp
  bool hasRotationRate{false};
  bool discontinuity{false};
  bool hasSpecificForce{true};
};
} // namespace KODI::JOYSTICK
