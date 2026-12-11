/*
 *  Copyright (C) 2026 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#include "addons/kodi-dev-kit/include/kodi/addon-instance/Peripheral.h"

#include <utility>

#include <gtest/gtest.h>

namespace
{
KodiToAddonFuncTable_Peripheral RegisterCallbacks(const char* hostVersion)
{
  KodiToAddonFuncTable_Peripheral callbacks{};
  AddonInstance_Peripheral peripheral{};
  peripheral.toAddon = &callbacks;
  KODI_ADDON_INSTANCE_INFO info{};
  info.version = hostVersion;
  KODI_ADDON_INSTANCE_FUNC functions{};
  KODI_ADDON_INSTANCE_STRUCT instance{};
  instance.info = &info;
  instance.functions = &functions;
  instance.peripheral = &peripheral;
  AddonGlobalInterface global{};
  auto* previous = std::exchange(kodi::addon::CPrivateBase::m_interface, &global);
  {
    kodi::addon::CInstancePeripheral addon{kodi::addon::IInstanceInfo{&instance}};
  }
  kodi::addon::CPrivateBase::m_interface = previous;
  return callbacks;
}
} // namespace

TEST(TestPeripheralAddonAPI, RegistersOnlyCallbacksAllocatedByHost)
{
  for (const auto* version : {"3.0.0", "3.1.0", "3.2.0"})
  {
    SCOPED_TRACE(version);
    const auto callbacks = RegisterCallbacks(version);
    EXPECT_NE(nullptr, callbacks.get_features);
    EXPECT_EQ(nullptr, callbacks.get_motion_calibration);
    EXPECT_EQ(nullptr, callbacks.set_motion_calibration);
    EXPECT_EQ(nullptr, callbacks.get_features_with_defaults);
  }
  EXPECT_NE(nullptr, RegisterCallbacks("3.2.0").get_joystick_input_report);
  const auto callbacks = RegisterCallbacks("3.3.0");
  EXPECT_NE(nullptr, callbacks.get_motion_calibration);
  EXPECT_NE(nullptr, callbacks.set_motion_calibration);
  EXPECT_NE(nullptr, callbacks.get_features_with_defaults);
}
