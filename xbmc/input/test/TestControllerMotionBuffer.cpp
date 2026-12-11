/*
 *  Copyright (C) 2026 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#include "input/spatial/ControllerMotionBuffer.h"

#include <chrono>

#include <gtest/gtest.h>

using namespace KODI::JOYSTICK;
using namespace std::chrono_literals;
using KODI::JOYSTICK::MotionSample;

TEST(TestControllerMotionBuffer, PollTakesEachNewCallbackInOrder)
{
  CControllerMotionBuffer buffer;
  const auto start = std::chrono::steady_clock::time_point{};
  const MotionSample first{{{0, 1, 0}, {}}, start, false};
  const MotionSample second{{{1, 0, 0}, {0, 2, 0}}, start + 5ms, true};
  buffer.Push(first);
  buffer.Push(second);
  buffer.Push(first);

  const auto batch = buffer.Take();
  ASSERT_EQ(batch.size(), 2u);
  EXPECT_EQ(batch[0].time, first.time);
  EXPECT_EQ(batch[0].state.accelerometer, first.state.accelerometer);
  EXPECT_FALSE(batch[0].hasRotationRate);
  EXPECT_EQ(batch[1].time, second.time);
  EXPECT_EQ(batch[1].state.gyroscope, second.state.gyroscope);
  EXPECT_TRUE(batch[1].hasRotationRate);
  EXPECT_TRUE(buffer.Take().empty());
}
