/*
 *  Copyright (C) 2026 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#include "smarthome/ros2/Ros2Observation.h"
#include "smarthome/ros2/Ros2PoseSubscription.h"
#include "spatial/Gravity.h"

#include <array>
#include <chrono>
#include <thread>

#include <gtest/gtest.h>
#include <rclcpp/rclcpp.hpp>

using namespace KODI;
using namespace SMART_HOME;
using namespace std::chrono_literals;

TEST(TestRos2PoseSubscription, SuppliedAndRawAreExplicitAndRetainTheSelectedFrame)
{
  auto context = std::make_shared<rclcpp::Context>();
  context->init(0, nullptr);
  auto node =
      std::make_shared<rclcpp::Node>("kodi_pose_test", rclcpp::NodeOptions().context(context));
  rclcpp::ExecutorOptions options;
  options.context = context;
  rclcpp::executors::SingleThreadedExecutor executor(options);
  executor.add_node(node);

  auto raw = SubscribeImuPose(*node, "ros-imu-raw:///kodi_test/imu#selected");
  auto supplied = SubscribeImuPose(*node, "ros-imu:///kodi_test/imu#selected");
  ASSERT_TRUE(raw && supplied);
  EXPECT_FALSE(SubscribeImuPose(*node, "ros-imu://"));
  EXPECT_FALSE(SubscribeImuPose(*node, "peripherals://usb/1"));
  auto publisher =
      node->create_publisher<sensor_msgs::msg::Imu>("/kodi_test/imu", rclcpp::SensorDataQoS());
  const auto wait = [&](auto condition)
  {
    const auto deadline = std::chrono::steady_clock::now() + 3s;
    do
    {
      executor.spin_some();
      if (condition())
        return true;
      std::this_thread::sleep_for(5ms);
    } while (std::chrono::steady_clock::now() < deadline);
    return false;
  };
  ASSERT_TRUE(wait([&] { return publisher->get_subscription_count() == 2; }));
  sensor_msgs::msg::Imu message;
  message.header.frame_id = "selected";
  message.header.stamp.sec = 10;
  message.linear_acceleration.z = SPATIAL::GRAVITY;
  message.orientation.z = 1.0;
  message.orientation.w = 0.0;
  publisher->publish(message);
  ASSERT_TRUE(wait([&] { return raw->GetPoseSample() && supplied->GetPoseSample(); }));
  const auto physical = raw->GetPoseSample();
  const auto fused = supplied->GetPoseSample();
  ASSERT_TRUE(physical && fused && physical->stamp.acquired && fused->stamp.acquired);
  EXPECT_TRUE(physical->estimate.Orientation()->SameRotation({}));
  EXPECT_TRUE(fused->estimate.Orientation()->SameRotation({0, 1, 0, 0}));
  EXPECT_EQ(fused->stamp.acquired->ticks, 10s);
  EXPECT_EQ(physical->stamp.acquired->ticks, 10s);
  EXPECT_FALSE(fused->estimate.Position());

  message.header.frame_id = "other";
  message.header.stamp.sec = 20;
  publisher->publish(message);
  message.header.frame_id = "selected";
  message.header.stamp.sec = 10;
  message.header.stamp.nanosec = 10'000'000;
  message.orientation_covariance[0] = -1;
  publisher->publish(message);
  ASSERT_TRUE(wait(
      [&]
      {
        return !supplied->GetPoseSample() &&
               raw->GetPoseSample()->stamp.sequence > physical->stamp.sequence;
      }));
  EXPECT_EQ(raw->GetPoseSample()->stamp.sequence, physical->stamp.sequence + 1);
  EXPECT_EQ(raw->GetPoseSample()->stamp.session, physical->stamp.session);
  raw.reset();
  supplied.reset();
  EXPECT_TRUE(wait([&] { return publisher->get_subscription_count() == 0; }));
}

TEST(TestRos2PoseSubscription, SuppliedPoseSurvivesInterleavedFramesBeforeDispatch)
{
  using Imu = sensor_msgs::msg::Imu;
  auto context = std::make_shared<rclcpp::Context>();
  context->init(0, nullptr);
  auto node = std::make_shared<rclcpp::Node>(
      "kodi_multiplex_test", rclcpp::NodeOptions().context(context).use_intra_process_comms(true));
  rclcpp::ExecutorOptions options;
  options.context = context;
  rclcpp::executors::SingleThreadedExecutor executor(options);
  executor.add_node(node);

  const std::string topic = "/kodi_multiplex_test/imu";
  const auto address = "ros-imu://" + topic;
  const std::array readers{SubscribeImuPose(*node, address + "#selected"),
                           SubscribeImuPose(*node, address)};
  const auto selected = node->create_publisher<Imu>(topic, rclcpp::SensorDataQoS());
  const auto other = node->create_publisher<Imu>(topic, rclcpp::SensorDataQoS());

  Imu message;
  message.orientation.w = 1.0;
  message.header.frame_id = "selected";
  message.header.stamp.sec = 1;
  selected->publish(message);
  executor.spin_all(100ms);
  for (const auto& reader : readers)
    ASSERT_TRUE(reader && reader->GetPoseSample());

  message.header.stamp.sec = 2;
  selected->publish(message);
  message.header.frame_id = "other";
  message.header.stamp.sec = 3;
  other->publish(message);
  executor.spin_all(100ms);

  for (const auto& reader : readers)
  {
    const auto pose = reader->GetPoseSample();
    ASSERT_TRUE(pose && pose->stamp.acquired);
    EXPECT_EQ(pose->stamp.acquired->ticks, 2s);
  }

  std::this_thread::sleep_for(300ms);
  message.header.stamp.sec = 4;
  other->publish(message);
  executor.spin_all(100ms);

  const auto pinned = readers[0]->GetPoseSample();
  const auto automatic = readers[1]->GetPoseSample();
  ASSERT_TRUE(pinned && pinned->stamp.acquired && automatic && automatic->stamp.acquired);
  EXPECT_EQ(pinned->stamp.acquired->ticks, 2s);
  EXPECT_EQ(automatic->stamp.acquired->ticks, 4s);
  EXPECT_NE(automatic->stamp.session, pinned->stamp.session);
}
