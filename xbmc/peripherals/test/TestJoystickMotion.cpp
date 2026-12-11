/*
 *  Copyright (C) 2026 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#include "ServiceBroker.h"
#include "addons/Repository.h"
#include "addons/addoninfo/AddonInfoBuilder.h"
#include "application/Application.h"
#include "games/controllers/input/DefaultButtonMap.h"
#include "input/InputManager.h"
#include "input/joysticks/interfaces/IDriverHandler.h"
#include "peripherals/Peripherals.h"
#include "peripherals/addons/PeripheralAddon.h"
#include "peripherals/devices/PeripheralJoystick.h"
#include "settings/lib/Setting.h"

#include <chrono>
#include <cmath>
#include <memory>
#include <numbers>
#include <vector>

#include <gtest/gtest.h>
#include <tinyxml2.h>

using namespace KODI;
using namespace JOYSTICK;
using namespace PERIPHERALS;
using namespace std::chrono_literals;
using KODI::SPATIAL::MotionSample;
using KODI::SPATIAL::MotionState;

namespace
{
class MotionHandler : public IDriverHandler
{
public:
  bool OnButtonMotion(unsigned int, bool) override { return false; }
  bool OnHatMotion(unsigned int, HAT_STATE) override { return false; }
  bool OnAxisMotion(unsigned int, float, int, unsigned int) override { return false; }
  void OnInputFrame() override {}
  void OnMotion(const MotionState& state) override
  {
    last = state;
    ++motionCount;
  }

  MotionState last;
  unsigned int motionCount{0};
};

struct CalibrationStore
{
  std::optional<SPATIAL::MotionCalibration> value;
  bool writable{true};
  std::optional<SPATIAL::MotionCalibration> packaged;
};

class CalibrationMap : public GAME::CDefaultButtonMap
{
public:
  CalibrationMap(CPeripheralJoystick& stick, CalibrationStore& store)
    : CDefaultButtonMap(&stick, {}),
      m_store(store)
  {
  }

  bool GetMotionCalibration(std::optional<SPATIAL::MotionCalibration>& value) const override
  {
    value = m_store.value ? m_store.value : m_store.packaged;
    return true;
  }

  bool SetMotionCalibration(const std::optional<SPATIAL::MotionCalibration>& value) const override
  {
    if (!m_store.writable)
      return false;
    m_store.value = value;
    return true;
  }

private:
  CalibrationStore& m_store;
};

class CalibratableStick : public CPeripheralJoystick
{
public:
  CalibratableStick(CPeripherals& peripherals, CalibrationStore& store)
    : CPeripheralJoystick(peripherals, {}, nullptr)
  {
    m_buttonMap = std::make_unique<CalibrationMap>(*this, store);
    InitializeMotionCalibration();
  }
};

class MotionAddon : public CPeripheralAddon
{
public:
  MotionAddon(const ADDON::AddonInfoPtr& info, CPeripherals& manager)
    : CPeripheralAddon(info, manager)
  {
    auto& callbacks = *m_ifc.peripheral->toAddon;
    callbacks.addonInstance = this;
    callbacks.get_events =
        [](const AddonInstance_Peripheral* instance, unsigned int* count, PERIPHERAL_EVENT** events)
    {
      auto& pending = static_cast<MotionAddon*>(instance->toAddon->addonInstance)->m_events;
      *count = static_cast<unsigned int>(pending.size());
      *events = pending.data();
      return PERIPHERAL_NO_ERROR;
    };
    callbacks.free_events =
        [](const AddonInstance_Peripheral* instance, unsigned int, PERIPHERAL_EVENT*)
    { static_cast<MotionAddon*>(instance->toAddon->addonInstance)->m_events.clear(); };
  }

  void Axis(unsigned int axis, float value)
  {
    PERIPHERAL_EVENT event{};
    event.type = PERIPHERAL_EVENT_TYPE_DRIVER_MOTION;
    event.driver_index = axis;
    event.driver_axis_state = value;
    m_events.push_back(event);
  }

private:
  std::vector<PERIPHERAL_EVENT> m_events;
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
  EXPECT_TRUE(stick.GetIconRotation().SameRotation({}));
  stick.OnInputFrame(batch);
  stick.RegisterJoystickDriverHandler(&handler, true);
  stick.OnInputFrame();
  EXPECT_EQ(handler.last.accelerometer, level.accelerometer);
  EXPECT_EQ(handler.last.gyroscope, level.gyroscope);
  auto pose = stick.GetPose();
  ASSERT_TRUE(pose);
  EXPECT_EQ(pose->pose.stamp.source, stick.MotionSourceId());
  EXPECT_EQ(pose->pose.stamp.received, end);
  EXPECT_NEAR(
      2.0 * std::atan2(pose->pose.estimate.Orientation()->y, pose->pose.estimate.Orientation()->w),
      std::numbers::pi / 10.0, 1e-6);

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

TEST(TestJoystickMotion, AcceptedCalibrationIsStoredAndAppliedOnlyToTheSelectedConnection)
{
  CInputManager input;
  CPeripherals peripherals(input, CServiceBroker::GetGameControllerManager());
  CalibrationStore store;
  store.packaged = SPATIAL::MotionCalibration{{0.5, 0.5, 0.5, 0.5}, {}, 0.01, 0.001};
  CalibratableStick first(peripherals, store);
  CalibratableStick second(peripherals, store);
  MotionHandler handler;
  first.RegisterJoystickDriverHandler(&handler, true);

  const MotionState rest{{-0.10f, 9.50f, 1.53f}, {0.0205f, -0.0163f, -0.0019f}};
  auto now = CControllerPose::Clock::now();
  auto report = [&](auto& stick) { stick.OnInputFrame(std::array{MotionSample{rest, now, true}}); };
  report(first);
  report(second);
  ASSERT_TRUE(first.BeginMotionCalibration());
  first.CancelMotionCalibration();
  EXPECT_FALSE(first.AcceptMotionCalibration());
  EXPECT_FALSE(store.value);
  ASSERT_TRUE(first.BeginMotionCalibration());
  const auto reference = first.GetPose()->pose.stamp.reference;
  for (int i = 0; i < 320; ++i)
  {
    now += 10ms;
    report(first);
    report(second);
  }
  ASSERT_TRUE(first.MotionCalibrationProgress());
  ASSERT_TRUE(first.MotionCalibrationProgress()->ready);
  store.writable = false;
  EXPECT_FALSE(first.AcceptMotionCalibration());
  EXPECT_FALSE(store.value);
  store.writable = true;
  ASSERT_TRUE(first.AcceptMotionCalibration());
  ASSERT_TRUE(store.value);
  EXPECT_NEAR(store.value->gyroBias[1], rest.gyroscope[1], 1e-8);
  EXPECT_EQ(first.GetPose()->pose.stamp.reference, reference);

  for (int i = 0; i < 500; ++i)
  {
    now += 10ms;
    report(first);
    report(second);
  }
  EXPECT_TRUE(first.GetIconRotation(now).SameRotation({}));
  EXPECT_FALSE(second.GetIconRotation(now).SameRotation({}));
  EXPECT_EQ(handler.last.accelerometer, rest.accelerometer);
  EXPECT_EQ(handler.last.gyroscope, rest.gyroscope);
  EXPECT_NEAR(first.GetWorldRestTilt()->up[2], 0.159, 0.001);

  CalibratableStick reconnected(peripherals, store);
  report(reconnected);
  EXPECT_TRUE(reconnected.GetIconRotation(now).SameRotation({}));
  ASSERT_TRUE(first.BeginMotionCalibration());
  first.CancelMotionCalibration();
  EXPECT_TRUE(store.value);
  store.writable = false;
  EXPECT_FALSE(first.ResetMotionCalibration());
  EXPECT_TRUE(first.GetIconRotation(now).SameRotation({}));
  store.writable = true;
  ASSERT_TRUE(first.ResetMotionCalibration());
  EXPECT_FALSE(store.value);
  const auto expected =
      *first.GetPose()->pose.estimate.Orientation() * store.packaged->neutralOrientation.Inverse();
  EXPECT_TRUE(first.GetIconRotation(now).SameRotation(expected));
  EXPECT_TRUE(reconnected.GetIconRotation(now).SameRotation({}));
  first.UnregisterJoystickDriverHandler(&handler);
}

TEST(TestJoystickMotion, CalibrationIgnoresQueuedReportsAndEndsOnDisconnect)
{
  CInputManager input;
  CPeripherals peripherals(input, CServiceBroker::GetGameControllerManager());
  CalibrationStore store{SPATIAL::MotionCalibration{{}, {0.01, 0.0, 0.0}, 0.01, 0.001}};
  CalibratableStick stick(peripherals, store);
  const MotionState level{{0, 9.80665f, 0}, {}};
  const auto queued = CControllerPose::Clock::now();
  stick.OnInputFrame(std::array{MotionSample{level, queued, true}});
  ASSERT_TRUE(stick.BeginMotionCalibration());
  stick.OnInputFrame(std::array{MotionSample{level, queued, true}});
  ASSERT_TRUE(stick.MotionCalibrationProgress());
  EXPECT_EQ(stick.MotionCalibrationProgress()->fraction, 0.0);

  const auto fresh = CControllerPose::Clock::now();
  for (int i = 0; i <= 300; ++i)
    stick.OnInputFrame(std::array{MotionSample{level, fresh + i * 10ms, true, i == 0}});
  ASSERT_TRUE(stick.MotionCalibrationProgress()->ready);
  g_application.SetAppFocused(false);
  stick.OnInputFrame();
  g_application.SetAppFocused(true);
  stick.OnInputFrame();
  ASSERT_TRUE(stick.MotionCalibrationProgress());
  EXPECT_TRUE(stick.MotionCalibrationProgress()->ready);
  store.writable = false;
  EXPECT_FALSE(stick.AcceptMotionCalibration());
  EXPECT_EQ(store.value->gyroBias[0], 0.01);
  stick.OnDeviceRemoved();
  EXPECT_FALSE(stick.MotionCalibrationProgress());
  EXPECT_FALSE(stick.BeginMotionCalibration());
  EXPECT_FALSE(stick.AcceptMotionCalibration());
  EXPECT_EQ(store.value->gyroBias[0], 0.01);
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
  const auto tilt = first.GetWorldRestTilt();
  ASSERT_TRUE(tilt);
  EXPECT_EQ(tilt->stamp.received, gravityOnly.front().time);
  EXPECT_EQ(tilt->up, (SPATIAL::PoseVector{0.0, 1.0, 0.0}));
  EXPECT_TRUE(first.GetIconRotation().SameRotation({}));
  const MotionState turn{level.accelerometer, {0, 1, 0}};
  const std::array reports{MotionSample{level, now - 100ms, true}, MotionSample{turn, now, true}};
  second.OnInputFrame(reports);
  const auto pose = second.GetPose();
  ASSERT_TRUE(pose);
  EXPECT_FALSE(pose->pose.estimate.Position());
  EXPECT_FALSE(pose->pose.stamp.acquired);
  const auto icon = second.GetIconRotation(now);
  EXPECT_FALSE(icon.SameRotation({}));
  EXPECT_TRUE(icon.SameRotation(second.GetIconRotation(now)));
  EXPECT_EQ(pose->pose.stamp.sequence, second.GetPose()->pose.stamp.sequence);
  const std::array firstReports{MotionSample{level, CControllerPose::Clock::now(), true}};
  first.OnInputFrame(firstReports);
  ASSERT_TRUE(first.GetPose());
  EXPECT_NE(first.GetPose()->pose.stamp.source, pose->pose.stamp.source);
  EXPECT_TRUE(first.GetIconRotation().SameRotation({}));
  EXPECT_TRUE(icon.SameRotation(second.GetIconRotation(now)));
  second.OnDeviceRemoved();
  second.OnInputFrame(reports);
  EXPECT_FALSE(second.GetPose());
  EXPECT_FALSE(second.GetWorldRestTilt());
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

TEST(TestPeripheralAddonMotion, AssemblesAxesPerConnection)
{
  tinyxml2::XMLDocument xml;
  ASSERT_EQ(xml.Parse(R"(<addon id="peripheral.test.motion" name="Motion" version="1.0.0">
    <extension point="kodi.peripheral" library="test.so" provides_joysticks="true"/>
    <extension point="xbmc.addon.metadata"><platform>all</platform></extension>
  </addon>)"),
            tinyxml2::XML_SUCCESS);
  const auto info =
      ADDON::CAddonInfoBuilder::Generate(xml.RootElement(), ADDON::RepositoryDirInfo{});
  ASSERT_TRUE(info);
  CInputManager input;
  CPeripherals peripherals(input, CServiceBroker::GetGameControllerManager());
  MotionAddon addon(info, peripherals);
  PeripheralScanResult scan(PERIPHERAL_BUS_ADDON);
  scan.m_mappedType = PERIPHERAL_JOYSTICK;
  auto stick = std::make_shared<CPeripheralJoystick>(peripherals, scan, nullptr);
  ASSERT_TRUE(addon.Register(0, stick));
  MotionHandler handler;
  stick->RegisterJoystickDriverHandler(&handler, true);

  const auto report = [&](float rate)
  {
    for (unsigned int axis = 0; axis < 3; ++axis)
    {
      addon.Axis(JOYSTICK_MOTION_ACCELEROMETER_X + axis, axis == 1 ? 9.80665f : 0.0f);
      addon.Axis(JOYSTICK_MOTION_GYROSCOPE_X + axis, rate);
    }
    return addon.ProcessEvents();
  };

  ASSERT_TRUE(report(0));
  EXPECT_FALSE(stick->GetPose());
  EXPECT_TRUE(stick->GetWorldRestTilt());
  addon.Axis(JOYSTICK_MOTION_GYROSCOPE_X, 1.0f);
  ASSERT_TRUE(addon.ProcessEvents());
  EXPECT_FALSE(stick->GetPose());
  EXPECT_FALSE(stick->GetWorldRestTilt());
  EXPECT_FLOAT_EQ(handler.last.accelerometer[1], 9.80665f);
  EXPECT_FLOAT_EQ(handler.last.gyroscope[0], 1.0f);

  ASSERT_TRUE(report(0.01f));
  ASSERT_TRUE(stick->GetPose());
  ASSERT_TRUE(report(0));
  ASSERT_TRUE(stick->GetPose());
  const auto stamp = stick->GetPose()->pose.stamp;
  const auto count = handler.motionCount;
  ASSERT_TRUE(addon.ProcessEvents());
  ASSERT_TRUE(stick->GetPose());
  EXPECT_EQ(stick->GetPose()->pose.stamp.sequence, stamp.sequence);
  EXPECT_EQ(handler.motionCount, count);

  stick->UnregisterJoystickDriverHandler(&handler);
  PeripheralVector removed;
  addon.UnregisterRemovedDevices({}, removed);
  auto replacement = std::make_shared<CPeripheralJoystick>(peripherals, scan, nullptr);
  ASSERT_TRUE(addon.Register(0, replacement));
  replacement->RegisterJoystickDriverHandler(&handler, true);
  addon.Axis(JOYSTICK_MOTION_GYROSCOPE_X, 1.0f);
  ASSERT_TRUE(addon.ProcessEvents());
  EXPECT_EQ(handler.last.accelerometer, MotionState{}.accelerometer);
  ASSERT_TRUE(report(0));
  EXPECT_FALSE(replacement->GetPose());
  replacement->UnregisterJoystickDriverHandler(&handler);
}
