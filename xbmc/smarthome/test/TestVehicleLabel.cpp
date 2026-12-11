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

TEST(TestVehicleLabel, MissingAndIndependentExpiry)
{
  VehicleSnapshot vehicle;
  auto now = std::chrono::steady_clock::time_point(9s);
  const auto speed = [&]
  {
    return FormatVehicleSpeed(SMARTHOME_FORWARD_SPEED, vehicle.velocity, now,
                              CSpeed::UnitMetresPerSecond, " m/s");
  };
  const auto angle = [&](int info) { return FormatVehicleAttitude(info, vehicle.attitude, now); };
  EXPECT_EQ(speed(), "");
  EXPECT_EQ(angle(SMARTHOME_PITCH), "");

  vehicle.velocity =
      SPATIAL::LongitudinalVelocity{{"base_link"}, {"ground"}, {"base_link"}, {}, 0, {}};
  vehicle.velocity->stamp.received = now;
  EXPECT_EQ(speed(), "0.0 m/s");
  now += 1001ms;
  const auto pose = SPATIAL::PoseEstimate::Create({}, SPATIAL::Quaternion{});
  ASSERT_TRUE(pose);
  vehicle.attitude = SPATIAL::PoseSample{*pose, {}};
  vehicle.attitude->stamp.received = now;
  EXPECT_EQ(speed(), "");
  EXPECT_EQ(angle(SMARTHOME_PITCH), "0.0 °");
  EXPECT_EQ(angle(SMARTHOME_PITCH_STD_DEV), "");

  now += 1001ms;
  vehicle.velocity->stamp.received = now;
  EXPECT_EQ(speed(), "0.0 m/s");
  EXPECT_EQ(angle(SMARTHOME_PITCH), "");
}

TEST(TestVehicleLabel, ReverseSpeedAndUncertaintyInRegionalUnits)
{
  const auto now = std::chrono::steady_clock::now();
  SPATIAL::LongitudinalVelocity velocity{{"base_link"}, {"ground"}, {"base_link"}, {}, -2.5, 0.25};
  velocity.stamp.received = now;
  EXPECT_EQ(FormatVehicleSpeed(SMARTHOME_FORWARD_SPEED, velocity, now,
                               CSpeed::UnitKilometresPerHour, " km/h"),
            "-9.0 km/h");
  EXPECT_EQ(
      FormatVehicleSpeed(SMARTHOME_FORWARD_SPEED, velocity, now, CSpeed::UnitMilesPerHour, "mph"),
      "-5.6mph");
  const auto uncertainty = [&]
  {
    return FormatVehicleSpeed(SMARTHOME_FORWARD_SPEED_STD_DEV, velocity, now,
                              CSpeed::UnitKilometresPerHour, " km/h");
  };
  EXPECT_EQ(uncertainty(), "1.8 km/h");
  EXPECT_EQ(FormatVehicleSpeed(SMARTHOME_FORWARD_SPEED_STD_DEV, velocity, now, CSpeed::UnitBeaufort,
                               " Bft"),
            "");
  velocity.variance = 0;
  EXPECT_EQ(uncertainty(), "0.0 km/h");
  velocity.variance.reset();
  EXPECT_EQ(uncertainty(), "");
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
