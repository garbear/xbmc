/*
 *  Copyright (C) 2026 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#include "smarthome/ros2/Ros2VehicleSubscriber.h"
#include "spatial/Attitude.h"

#include <limits>

#include <gtest/gtest.h>
#include <rclcpp/rclcpp.hpp>

using namespace KODI;
using namespace SMART_HOME;
using namespace std::chrono_literals;

TEST(TestRos2VehicleSubscriber, MountedAhrs)
{
  using Imu = sensor_msgs::msg::Imu;
  auto context = std::make_shared<rclcpp::Context>();
  context->init(0, nullptr);
  auto node = std::make_shared<rclcpp::Node>(
      "test_kodi_vehicle", rclcpp::NodeOptions{}.context(context).use_intra_process_comms(true));
  rclcpp::ExecutorOptions options;
  options.context = context;
  rclcpp::executors::SingleThreadedExecutor executor{options};
  auto imu = node->create_publisher<Imu>("/test_kodi_vehicle/falcon/ahrs/imu", 1);
  {
    CRos2VehicleSubscriber receiver(node, "/test_kodi_vehicle/falcon");
    executor.add_node(node);
    const auto receive = [&](const auto& publisher, const auto& message, auto condition)
    {
      publisher->publish(message);
      const auto deadline = std::chrono::steady_clock::now() + 2s;
      do
      {
        executor.spin_once(10ms);
        if (condition(receiver.Snapshot()))
          return true;
      } while (std::chrono::steady_clock::now() < deadline);
      return false;
    };
    const auto hasAttitude = [](const VehicleSnapshot& s) { return s.attitude.has_value(); };
    const auto noAttitude = [](const VehicleSnapshot& s) { return !s.attitude; };
    EXPECT_FALSE(receiver.Snapshot().attitude);
    Imu fused;
    fused.header.frame_id = "base_link";
    fused.header.stamp.sec = 4;
    fused.orientation.y = std::sin(0.3);
    fused.orientation.w = std::cos(0.3);
    fused.orientation_covariance = {0.09, 0, 0, 0, 0.16, 0, 0, 0, 0.25};
    ASSERT_TRUE(receive(imu, fused, hasAttitude));
    auto snapshot = receiver.Snapshot();
    ASSERT_TRUE(snapshot.attitude);
    EXPECT_EQ(snapshot.attitude->stamp.body.name, "/test_kodi_vehicle/falcon/base_link");
    EXPECT_EQ(snapshot.attitude->stamp.reference.name, "/test_kodi_vehicle/falcon/odom");
    ASSERT_TRUE(snapshot.attitude->stamp.acquired);
    EXPECT_EQ(snapshot.attitude->stamp.acquired->ticks, 4s);
    EXPECT_FALSE(snapshot.attitude->estimate.Position());
    const auto angles = SPATIAL::GetEulerAngles(snapshot.attitude->estimate);
    ASSERT_TRUE(angles.roll->variance && angles.pitch->variance && angles.yaw->variance);
    EXPECT_NEAR(*angles.roll->variance, 0.09, 1e-12);
    EXPECT_NEAR(*angles.pitch->variance, 0.16, 1e-12);
    EXPECT_NEAR(*angles.yaw->variance, 0.25, 1e-12);

    ++fused.header.stamp.sec;
    fused.orientation_covariance[0] = -1;
    ASSERT_TRUE(receive(imu, fused, noAttitude));
    EXPECT_FALSE(receiver.Snapshot().attitude);
    ++fused.header.stamp.sec;
    fused.orientation_covariance = {};
    ASSERT_TRUE(receive(imu, fused, hasAttitude));
    snapshot = receiver.Snapshot();
    ASSERT_TRUE(snapshot.attitude);
    EXPECT_FALSE(snapshot.attitude->estimate.Covariance().angle);
    ++fused.header.stamp.sec;
    fused.orientation.w = std::numeric_limits<double>::quiet_NaN();
    ASSERT_TRUE(receive(imu, fused, noAttitude));
    EXPECT_FALSE(receiver.Snapshot().attitude);
  }
  EXPECT_EQ(node->count_subscribers("/test_kodi_vehicle/falcon/ahrs/imu"), 0u);
  context->shutdown("Test finished");
}
