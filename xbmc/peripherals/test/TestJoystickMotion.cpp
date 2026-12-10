/*
 *  Copyright (C) 2026 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#include "ServiceBroker.h"
#include "application/Application.h"
#include "input/InputManager.h"
#include "input/joysticks/interfaces/IDriverHandler.h"
#include "peripherals/Peripherals.h"
#include "peripherals/devices/PeripheralJoystick.h"
#include "settings/lib/Setting.h"

#include <chrono>
#include <cmath>
#include <numbers>

#include <gtest/gtest.h>

using namespace KODI;
using namespace JOYSTICK;
using namespace PERIPHERALS;
using namespace std::chrono_literals;

namespace
{
class MotionHandler : public IDriverHandler
{
public:
  bool OnButtonMotion(unsigned int, bool) override { return false; }
  bool OnHatMotion(unsigned int, HAT_STATE) override { return false; }
  bool OnAxisMotion(unsigned int, float, int, unsigned int) override { return false; }
  void OnInputFrame() override {}
  void OnMotion(const MotionState& state) override { last = state; }

  MotionState last;
};
} // namespace

TEST(TestJoystickMotion, BatchedSamplesAndReplaysKeepRawInputAndPoseIndependent)
{
  CInputManager input;
  CPeripherals peripherals(input, CServiceBroker::GetGameControllerManager());
  CPeripheralJoystick stick(peripherals, {}, nullptr);
  MotionHandler handler;
  const auto end = CControllerPose::Clock::now() + 200ms;
  const MotionState level{{0, 9.80665f, 0}, {}};
  const MotionState turn{level.accelerometer, {0, std::numbers::pi_v<float>, 0}};
  const std::array batch{MotionSample{level, end - 200ms, true},
                         MotionSample{turn, end - 100ms, true}, MotionSample{level, end, true}};

  EXPECT_FALSE(stick.GetPose());
  stick.OnInputFrame(batch);
  stick.RegisterJoystickDriverHandler(&handler, true);
  stick.OnInputFrame();
  EXPECT_EQ(handler.last.accelerometer, level.accelerometer);
  EXPECT_EQ(handler.last.gyroscope, level.gyroscope);
  auto pose = stick.GetPose();
  ASSERT_TRUE(pose);
  EXPECT_EQ(pose->pose.stamp.received, end);
  EXPECT_NEAR(
      2 * std::atan2(pose->pose.estimate.Orientation()->y, pose->pose.estimate.Orientation()->w),
      std::numbers::pi / 10, 1e-6);

  const bool focused = g_application.IsAppFocused();
  g_application.SetAppFocused(false);
  stick.OnInputFrame();
  EXPECT_EQ(handler.last.accelerometer, MotionState{}.accelerometer);
  EXPECT_FALSE(stick.GetPose());
  g_application.SetAppFocused(focused);
  stick.OnInputFrame();
  EXPECT_EQ(handler.last.accelerometer, level.accelerometer);
  EXPECT_FALSE(stick.GetPose());
  const std::array resumed{MotionSample{level, end + 1ms, true}};
  stick.OnInputFrame(resumed);
  ASSERT_TRUE(stick.GetPose());
  EXPECT_NE(stick.GetPose()->pose.stamp.reference, pose->pose.stamp.reference);
  input.OnSettingChanged(std::make_shared<CSettingBool>("input.enablejoystick", 0, false));
  stick.OnInputFrame();
  EXPECT_FALSE(stick.GetPose());
  input.OnSettingChanged(std::make_shared<CSettingBool>("input.enablejoystick", 0, true));
  stick.OnInputFrame();
  EXPECT_FALSE(stick.GetPose());
  EXPECT_EQ(handler.last.accelerometer, level.accelerometer);
  stick.UnregisterJoystickDriverHandler(&handler);
}

TEST(TestJoystickMotion, IncompleteSensorsAndIndependentConnections)
{
  CInputManager input;
  CPeripherals peripherals(input, CServiceBroker::GetGameControllerManager());
  CPeripheralJoystick first(peripherals, {}, nullptr);
  CPeripheralJoystick second(peripherals, {}, nullptr);
  const MotionState level{{0, 9.80665f, 0}, {}};
  const auto now = CControllerPose::Clock::now() + 200ms;
  const std::array gravityOnly{MotionSample{level, now - 200ms, false}};
  first.OnInputFrame(gravityOnly);
  EXPECT_FALSE(first.GetPose());
  for (unsigned int i = 0; i < 6; ++i)
    first.OnMotion(i, i == 1 ? 9.80665f : 0.0f);
  first.OnInputFrame();
  EXPECT_FALSE(first.GetPose());
  first.OnMotion(3, 1.0f);
  first.OnInputFrame();
  EXPECT_FALSE(first.GetPose());
  for (unsigned int axis = 0; axis < 3; ++axis)
  {
    first.OnMotion(axis, level.accelerometer[axis]);
    first.OnMotion(axis + 3, 0.01f);
  }
  first.OnInputFrame();
  ASSERT_TRUE(first.GetPose());
  const MotionState turn{level.accelerometer, {0, 1, 0}};
  const std::array reports{MotionSample{level, now - 100ms, true}, MotionSample{turn, now, true}};
  second.OnInputFrame(reports);
  const auto pose = second.GetPose();
  ASSERT_TRUE(pose);
  EXPECT_FALSE(pose->pose.estimate.Position());
  EXPECT_FALSE(pose->pose.stamp.acquired);
  EXPECT_EQ(pose->pose.stamp.sequence, second.GetPose()->pose.stamp.sequence);
  const std::array firstReports{MotionSample{level, CControllerPose::Clock::now(), true}};
  first.OnInputFrame(firstReports);
  ASSERT_TRUE(first.GetPose());
  EXPECT_NE(first.GetPose()->pose.stamp.source, pose->pose.stamp.source);
  second.OnDeviceRemoved();
  second.OnInputFrame(reports);
  EXPECT_FALSE(second.GetPose());
  EXPECT_TRUE(first.GetPose());
  CPeripheralJoystick replacement(peripherals, {}, nullptr);
  replacement.OnInputFrame(reports);
  ASSERT_TRUE(replacement.GetPose());
  EXPECT_FALSE(replacement.GetPose()->pose.stamp.SameStream(pose->pose.stamp));
  EXPECT_NE(first.MotionSourceId(), replacement.MotionSourceId());
}

TEST(TestJoystickMotion, FocusAndEnableCyclesBetweenPollsDiscardQueuedSamples)
{
  CInputManager input;
  CPeripherals peripherals(input, CServiceBroker::GetGameControllerManager());
  CPeripheralJoystick stick(peripherals, {}, nullptr);
  const MotionState level{{0, 9.80665f, 0}, {}};
  auto report = [&]
  { return std::array{MotionSample{level, CControllerPose::Clock::now(), true}}; };
  for (bool changeFocus : {false, true})
  {
    stick.OnInputFrame(report());
    ASSERT_TRUE(stick.GetPose());
    const auto previous = stick.GetPose()->pose.stamp;
    const auto queued = report();
    if (changeFocus)
    {
      g_application.SetAppFocused(false);
      g_application.SetAppFocused(true);
    }
    else
    {
      input.OnSettingChanged(std::make_shared<CSettingBool>("input.enablejoystick", 0, false));
      input.OnSettingChanged(std::make_shared<CSettingBool>("input.enablejoystick", 0, true));
    }
    stick.OnInputFrame(queued);
    EXPECT_FALSE(stick.GetPose());
    stick.OnInputFrame(report());
    ASSERT_TRUE(stick.GetPose());
    EXPECT_FALSE(previous.SameStream(stick.GetPose()->pose.stamp));
  }
}
