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
#include "input/spatial/IControllerMotionObserver.h"
#include "peripherals/Peripherals.h"
#include "peripherals/addons/PeripheralAddon.h"
#include "peripherals/devices/PeripheralJoystick.h"
#include "settings/lib/Setting.h"

#include <chrono>
#include <cmath>
#include <functional>
#include <memory>
#include <numbers>
#include <vector>

#include <gtest/gtest.h>
#include <tinyxml2.h>

using namespace KODI;
using namespace JOYSTICK;
using namespace PERIPHERALS;
using namespace std::chrono_literals;

namespace
{
class MotionHandler : public IDriverHandler
{
public:
  bool OnButtonMotion(unsigned int, bool pressed) override
  {
    button = pressed;
    return false;
  }
  bool OnHatMotion(unsigned int, HAT_STATE value) override
  {
    hat = value;
    return false;
  }
  bool OnAxisMotion(unsigned int, float value, int, unsigned int) override
  {
    axis = value;
    return false;
  }
  std::optional<bool> button;
  std::optional<HAT_STATE> hat;
  std::optional<float> axis;
  void OnInputFrame() override {}
  void OnMotion(const MotionState& state) override
  {
    last = state;
    ++motionCount;
  }

  MotionState last;
  unsigned int motionCount{0};
};

class MotionObserver : public IControllerMotionObserver
{
public:
  void OnControllerMotion(const SPATIAL::ImuSample& sample,
                          const std::optional<SPATIAL::PoseSample>& pose) override
  {
    samples.push_back(sample);
    if (pose)
    {
      EXPECT_EQ(sample.stamp.sequence, pose->stamp.sequence);
      EXPECT_EQ(sample.stamp.received, pose->stamp.received);
      EXPECT_EQ(sample.sensor, pose->stamp.body);
    }
    poses.push_back(pose);
  }

  std::vector<SPATIAL::ImuSample> samples;
  std::vector<std::optional<SPATIAL::PoseSample>> poses;
};

struct CalibrationStore
{
  std::optional<JOYSTICK::MotionCalibration> value;
  bool writable{true};
  std::optional<JOYSTICK::MotionCalibration> packaged;
};

class CalibrationMap : public GAME::CDefaultButtonMap
{
public:
  CalibrationMap(CPeripheralJoystick& stick, CalibrationStore& store)
    : CDefaultButtonMap(&stick, {}),
      m_store(store)
  {
  }

  bool GetMotionCalibration(std::optional<JOYSTICK::MotionCalibration>& value) const override
  {
    value = m_store.value ? m_store.value : m_store.packaged;
    return true;
  }

  bool SetMotionCalibration(const std::optional<JOYSTICK::MotionCalibration>& value) const override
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
      auto& addon = *static_cast<MotionAddon*>(instance->toAddon->addonInstance);
      auto& pending = addon.m_events;
      if (addon.duringPoll)
        addon.duringPoll();
      *count = static_cast<unsigned int>(pending.size());
      *events = pending.data();
      return PERIPHERAL_NO_ERROR;
    };
    callbacks.free_events =
        [](const AddonInstance_Peripheral* instance, unsigned int, PERIPHERAL_EVENT*)
    { static_cast<MotionAddon*>(instance->toAddon->addonInstance)->m_events.clear(); };
  }

  std::function<void()> duringPoll;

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

  EXPECT_FALSE(stick.GetPoseSample());
  MotionObserver observer;
  stick.RegisterMotionObserver(&observer);
  stick.OnInputFrame(batch);
  ASSERT_EQ(observer.samples.size(), 3u);
  EXPECT_NEAR((*observer.samples[1].angularRate)[1], turn.gyroscope[1], 1e-6);
  stick.RegisterJoystickDriverHandler(&handler, true);
  stick.OnInputFrame();
  EXPECT_EQ(handler.last.accelerometer, level.accelerometer);
  EXPECT_EQ(handler.last.gyroscope, level.gyroscope);
  const auto pose = stick.GetPoseSample();
  ASSERT_TRUE(pose);
  EXPECT_EQ(pose->stamp.source, stick.MotionSourceId());
  EXPECT_EQ(pose->stamp.received, end);
  EXPECT_NEAR(2.0 * std::atan2(pose->estimate.Orientation()->y, pose->estimate.Orientation()->w),
              std::numbers::pi / 10.0, 1e-6);

  const bool focused = g_application.IsAppFocused();
  g_application.m_AppFocused = false;
  stick.OnInputFrame(std::array{MotionSample{turn, end + 10ms, true}});
  EXPECT_EQ(handler.last.accelerometer, MotionState{}.accelerometer);
  ASSERT_EQ(observer.samples.size(), 4u);
  ASSERT_TRUE(observer.poses.back());
  EXPECT_EQ(observer.samples.back().specificForce.value()[1], turn.accelerometer[1]);
  EXPECT_EQ(observer.poses.back()->stamp.reference, pose->stamp.reference);
  EXPECT_FALSE(
      stick.GetPoseSample()->estimate.Orientation()->SameRotation(*pose->estimate.Orientation()));
  const auto backgroundStamp = stick.GetPoseSample()->stamp;
  MotionHandler attached;
  stick.RegisterJoystickDriverHandler(&attached, true);
  stick.OnInputFrame();
  EXPECT_EQ(attached.motionCount, 0u);
  EXPECT_EQ(handler.motionCount, 2u);
  g_application.m_AppFocused = focused;
  stick.OnInputFrame();
  EXPECT_EQ(attached.last.gyroscope, turn.gyroscope);
  EXPECT_EQ(handler.last.gyroscope, turn.gyroscope);
  EXPECT_EQ(stick.GetPoseSample()->stamp.sequence, backgroundStamp.sequence);
  EXPECT_EQ(observer.samples.size(), 4u);
  input.OnSettingChanged(std::make_shared<CSettingBool>("input.enablejoystick", 0, false));
  stick.OnInputFrame(std::array{MotionSample{turn, end + 20ms, true}});
  EXPECT_EQ(handler.last.gyroscope, MotionState{}.gyroscope);
  ASSERT_EQ(observer.samples.size(), 5u);
  EXPECT_EQ(stick.GetPoseSample()->stamp.reference, pose->stamp.reference);
  input.OnSettingChanged(std::make_shared<CSettingBool>("input.enablejoystick", 0, true));
  stick.OnInputFrame();
  EXPECT_EQ(attached.last.gyroscope, turn.gyroscope);
  stick.UnregisterMotionObserver(&observer);
  stick.UnregisterJoystickDriverHandler(&attached);
  stick.OnInputFrame(std::array{MotionSample{level, end + 30ms, true}});
  EXPECT_EQ(observer.samples.size(), 5u);
  stick.UnregisterJoystickDriverHandler(&handler);
}

TEST(TestJoystickMotion, BackgroundInputSuppressesActivationsAndDeliversRelease)
{
  CInputManager input;
  CPeripherals peripherals(input, CServiceBroker::GetGameControllerManager());
  CPeripheralJoystick stick(peripherals, {}, nullptr);
  MotionHandler handler;
  stick.RegisterJoystickDriverHandler(&handler, true);
  const bool focused = g_application.IsAppFocused();
  g_application.m_AppFocused = false;
  auto activate = [&]
  {
    stick.OnButtonMotion(0, true);
    stick.OnHatMotion(0, HAT_STATE::UP);
    stick.OnAxisMotion(0, 0.9f);
  };
  activate();
  EXPECT_FALSE(handler.button);
  EXPECT_FALSE(handler.hat);
  EXPECT_FALSE(handler.axis);
  g_application.m_AppFocused = true;
  stick.OnAxisMotion(0, 0.9f, false);
  EXPECT_FALSE(handler.axis);
  stick.OnAxisMotion(0, 0.0f, false);
  EXPECT_EQ(handler.axis, 0.0f);

  activate();
  EXPECT_EQ(handler.button, true);
  EXPECT_EQ(handler.hat, HAT_STATE::UP);
  EXPECT_EQ(handler.axis, 0.9f);
  g_application.m_AppFocused = false;
  stick.OnButtonMotion(0, false);
  stick.OnHatMotion(0, HAT_STATE::NONE);
  stick.OnAxisMotion(0, 0.0f);
  EXPECT_EQ(handler.button, false);
  EXPECT_EQ(handler.hat, HAT_STATE::NONE);
  EXPECT_EQ(handler.axis, 0.0f);
  g_application.m_AppFocused = focused;
  stick.UnregisterJoystickDriverHandler(&handler);
}

TEST(TestJoystickMotion, AcceptedCalibrationIsStoredAndAppliedOnlyToTheSelectedConnection)
{
  CInputManager input;
  CPeripherals peripherals(input, CServiceBroker::GetGameControllerManager());
  CalibrationStore store;
  store.packaged = JOYSTICK::MotionCalibration{{0.5, 0.5, 0.5, 0.5}, {}, 0.01, 0.001};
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
  EXPECT_TRUE(first.GetNeutralOrientation().SameRotation(store.value->neutralOrientation));
  EXPECT_TRUE(second.GetNeutralOrientation().SameRotation(store.packaged->neutralOrientation));
  EXPECT_EQ(handler.last.accelerometer, rest.accelerometer);
  EXPECT_EQ(handler.last.gyroscope, rest.gyroscope);
  EXPECT_NEAR(first.GetWorldRestTilt()->up[2], 0.159, 0.001);

  CalibratableStick reconnected(peripherals, store);
  report(reconnected);
  EXPECT_TRUE(reconnected.GetNeutralOrientation().SameRotation(first.GetNeutralOrientation()));
  ASSERT_TRUE(first.BeginMotionCalibration());
  first.CancelMotionCalibration();
  EXPECT_TRUE(store.value);
  store.writable = false;
  EXPECT_FALSE(first.ResetMotionCalibration());
  EXPECT_TRUE(first.GetNeutralOrientation().SameRotation(store.value->neutralOrientation));
  store.writable = true;
  ASSERT_TRUE(first.ResetMotionCalibration());
  EXPECT_FALSE(store.value);
  EXPECT_TRUE(first.GetNeutralOrientation().SameRotation(store.packaged->neutralOrientation));
  EXPECT_FALSE(reconnected.GetNeutralOrientation().SameRotation(first.GetNeutralOrientation()));
  first.UnregisterJoystickDriverHandler(&handler);
}

TEST(TestJoystickMotion, CalibrationIgnoresQueuedReportsAndEndsOnDisconnect)
{
  CInputManager input;
  CPeripherals peripherals(input, CServiceBroker::GetGameControllerManager());
  CalibrationStore store;
  store.value = JOYSTICK::MotionCalibration{{}, {0.01, 0.0, 0.0}, 0.01, 0.001};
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
  {
    if (i == 50)
      g_application.m_AppFocused = false;
    if (i == 250)
      g_application.m_AppFocused = true;
    stick.OnInputFrame(std::array{MotionSample{level, fresh + i * 10ms, true, i == 0}});
  }
  ASSERT_TRUE(stick.MotionCalibrationProgress()->ready);
  g_application.m_AppFocused = false;
  stick.OnInputFrame();
  g_application.m_AppFocused = true;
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
  EXPECT_EQ(second.GetPose()->pose.stamp.received, now);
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

TEST(TestJoystickMotion, FocusAndEnableCyclesBetweenPollsPreserveQueuedSamples)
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
      g_application.m_AppFocused = false;
      g_application.m_AppFocused = true;
    }
    else
    {
      input.OnSettingChanged(std::make_shared<CSettingBool>("input.enablejoystick", 0, false));
      input.OnSettingChanged(std::make_shared<CSettingBool>("input.enablejoystick", 0, true));
    }
    stick.OnInputFrame(queued);
    ASSERT_TRUE(stick.GetPose());
    EXPECT_EQ(stick.GetPose()->pose.stamp.received, queued.front().time);
    stick.OnInputFrame(report());
    ASSERT_TRUE(stick.GetPose());
    EXPECT_TRUE(previous.SameStream(stick.GetPose()->pose.stamp));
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
  auto replacement = std::make_shared<CPeripheralJoystick>(peripherals, scan, nullptr);
  addon.duringPoll = [&]
  {
    PeripheralVector removed;
    addon.UnregisterRemovedDevices({}, removed);
    ASSERT_TRUE(addon.Register(0, replacement));
  };
  ASSERT_TRUE(report(0.05f));
  addon.duringPoll = {};
  EXPECT_FALSE(replacement->GetWorldRestTilt());
  EXPECT_FALSE(stick->GetPose());
  replacement->RegisterJoystickDriverHandler(&handler, true);
  addon.Axis(JOYSTICK_MOTION_GYROSCOPE_X, 1.0f);
  ASSERT_TRUE(addon.ProcessEvents());
  EXPECT_EQ(handler.last.accelerometer, MotionState{}.accelerometer);
  ASSERT_TRUE(report(0));
  EXPECT_FALSE(replacement->GetPose());
  replacement->UnregisterJoystickDriverHandler(&handler);
}
