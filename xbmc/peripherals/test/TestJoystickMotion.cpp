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
#include "input/InputManager.h"
#include "input/joysticks/interfaces/IDriverHandler.h"
#include "peripherals/Peripherals.h"
#include "peripherals/addons/PeripheralAddon.h"
#include "peripherals/devices/PeripheralJoystick.h"

#include <functional>
#include <memory>
#include <vector>

#include <gtest/gtest.h>
#include <tinyxml2.h>

using namespace KODI;
using namespace INPUT;
using namespace JOYSTICK;
using namespace PERIPHERALS;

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
  addon.Axis(JOYSTICK_MOTION_GYROSCOPE_X, 1.0f);
  ASSERT_TRUE(addon.ProcessEvents());
  EXPECT_FLOAT_EQ(handler.last.accelerometer[1], 9.80665f);
  EXPECT_FLOAT_EQ(handler.last.gyroscope[0], 1.0f);

  ASSERT_TRUE(report(0.01f));
  ASSERT_TRUE(report(0));
  const auto count = handler.motionCount;
  ASSERT_TRUE(addon.ProcessEvents());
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
  replacement->RegisterJoystickDriverHandler(&handler, true);
  addon.Axis(JOYSTICK_MOTION_GYROSCOPE_X, 1.0f);
  ASSERT_TRUE(addon.ProcessEvents());
  EXPECT_EQ(handler.last.accelerometer, MotionState{}.accelerometer);
  ASSERT_TRUE(report(0));
  replacement->UnregisterJoystickDriverHandler(&handler);
}
