/*
 * Copyright (C) 2026 Team Kodi
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "ServiceBroker.h"
#include "addons/addoninfo/AddonInfoBuilder.h"
#include "addons/addoninfo/AddonType.h"
#include "games/controllers/Controller.h"
#include "games/controllers/ControllerManager.h"
#include "input/InputManager.h"
#include "interfaces/AnnouncementManager.h"
#include "peripherals/Peripherals.h"
#include "peripherals/devices/Peripheral.h"
#include "smarthome/input/ISmartHomeJoystickHandler.h"
#include "smarthome/input/SmartHomeJoystick.h"

#include <gtest/gtest.h>

using namespace KODI;
using namespace PERIPHERALS;

namespace
{
class Joystick : public CPeripheral
{
public:
  using CPeripheral::CPeripheral;
  void RegisterInputHandler(JOYSTICK::IInputHandler*, bool) override {}
  void UnregisterInputHandler(JOYSTICK::IInputHandler*) override {}
};

class Capture : public SMART_HOME::ISmartHomeJoystickHandler
{
public:
  void OnInputFrame(const CPeripheral&,
                    const GAME::CControllerState& state,
                    int64_t timestampUs) override
  {
    timestamps.push_back(timestampUs);
    cross = state.GetDigitalButton("a");
    trigger = state.GetAnalogButton("righttrigger");
  }
  std::vector<int64_t> timestamps;
  bool cross{false};
  float trigger{0};
};
} // namespace

class TestSmartHomeJoystick : public testing::Test
{
protected:
  void SetUp() override
  {
    m_previous = CServiceBroker::GetAnnouncementManager();
    CServiceBroker::RegisterAnnouncementManager(
        std::make_shared<ANNOUNCEMENT::CAnnouncementManager>());
  }
  void TearDown() override { CServiceBroker::RegisterAnnouncementManager(std::move(m_previous)); }

private:
  std::shared_ptr<ANNOUNCEMENT::CAnnouncementManager> m_previous;
};

TEST_F(TestSmartHomeJoystick, PublishesEachCompleteReportPreservingSourceTime)
{
  CInputManager input;
  GAME::CControllerManager controllers(CServiceBroker::GetAddonMgr());
  CPeripherals manager(input, controllers);
  auto pad =
      std::make_shared<Joystick>(manager, PeripheralScanResult(PERIPHERAL_BUS_ADDON), nullptr);
  auto profile = std::make_shared<GAME::CController>(ADDON::CAddonInfoBuilder::Generate(
      "game.controller.default", ADDON::AddonType::GAME_CONTROLLER));
  Capture capture;
  SMART_HOME::CSmartHomeJoystick joystick(pad, profile, capture);
  joystick.OnInputReport(1000);
  EXPECT_FALSE(capture.cross);
  joystick.OnButtonPress("a", true);
  joystick.OnButtonMotion("righttrigger", 1.0f, 0);
  joystick.OnInputReport(17000);
  joystick.OnInputReport(33000);
  EXPECT_TRUE(capture.cross);
  EXPECT_EQ(capture.trigger, 1.0f);
  joystick.OnButtonPress("a", false);
  joystick.OnButtonMotion("righttrigger", 0.0f, 0);
  joystick.OnInputReport(49000);
  EXPECT_FALSE(capture.cross);
  EXPECT_EQ(capture.trigger, 0.0f);
  EXPECT_EQ(capture.timestamps, (std::vector<int64_t>{1000, 17000, 33000, 49000}));
}
