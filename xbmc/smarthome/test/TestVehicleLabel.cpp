/*
 *  Copyright (C) 2026 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#include "smarthome/guiinfo/VehicleLabel.h"

#include <cmath>

#include <gtest/gtest.h>

using namespace KODI;
using namespace SMART_HOME;
using namespace std::chrono_literals;

TEST(TestVehicleLabel, MissingAndExpiredAttitude)
{
  VehicleSnapshot vehicle;
  auto now = std::chrono::steady_clock::time_point(9s);
  const auto angle = [&](int info) { return FormatVehicleAttitude(info, vehicle.attitude, now); };
  EXPECT_EQ(angle(SMARTHOME_PITCH), "");

  const auto pose = SPATIAL::PoseEstimate::Create({}, SPATIAL::Quaternion{});
  ASSERT_TRUE(pose);
  vehicle.attitude = SPATIAL::PoseSample{*pose, {}};
  vehicle.attitude->stamp.received = now;
  EXPECT_EQ(angle(SMARTHOME_PITCH), "0.0 °");
  EXPECT_EQ(angle(SMARTHOME_PITCH_STD_DEV), "");

  now += 1001ms;
  EXPECT_EQ(angle(SMARTHOME_PITCH), "");
}

TEST(TestVehicleLabel, WrapsYawWithinItsSuppliedReference)
{
  const auto now = std::chrono::steady_clock::now();
  const auto pose = SPATIAL::PoseEstimate::Create({}, SPATIAL::Quaternion{0, 0, -1, 1});
  ASSERT_TRUE(pose);
  SPATIAL::PoseSample relative{*pose, {{}, {"session"}, {"body"}, 1}};
  relative.stamp.received = now;
  EXPECT_EQ(FormatVehicleAttitude(SMARTHOME_YAW, relative, now), "270.0 °");
  const SPATIAL::PoseMount registration{
      {"map"}, {"session"}, {{0, 0, std::sqrt(0.5), std::sqrt(0.5)}, {}}};
  const auto registered = relative.InReference(registration);
  ASSERT_TRUE(registered);
  EXPECT_EQ(FormatVehicleAttitude(SMARTHOME_YAW, registered, now), "0.0 °");
}
