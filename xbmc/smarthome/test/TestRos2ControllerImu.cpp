/*
 *  Copyright (C) 2026 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#include "ServiceBroker.h"
#include "application/Application.h"
#include "games/controllers/spatial/ControllerAnimation.h"
#include "guilib/GUIImageTransform.h"
#include "input/InputManager.h"
#include "input/spatial/MotionSample.h"
#include "peripherals/Peripherals.h"
#include "peripherals/devices/PeripheralJoystick.h"
#include "smarthome/ros2/Ros2ControllerImu.h"
#include "smarthome/ros2/Ros2Observation.h"
#include "smarthome/ros2/Ros2PoseSubscription.h"

#include <array>
#include <chrono>
#include <thread>
#include <vector>

#include <gtest/gtest.h>
#include <rclcpp/rclcpp.hpp>

using namespace KODI;
using namespace SMART_HOME;
using namespace std::chrono_literals;

TEST(TestRos2ControllerImu, PublishesEachPhysicalSampleAcrossFocusChanges)
{
  using Imu = sensor_msgs::msg::Imu;
  auto context = std::make_shared<rclcpp::Context>();
  context->init(0, nullptr);
  auto node = std::make_shared<rclcpp::Node>("kodi_controller_imu_test",
                                             rclcpp::NodeOptions().context(context));
  rclcpp::ExecutorOptions options;
  options.context = context;
  rclcpp::executors::SingleThreadedExecutor executor(options);
  executor.add_node(node);
  auto publisher = node->create_publisher<Imu>("~/imu", rclcpp::SensorDataQoS());
  std::vector<Imu> messages;
  auto subscription = node->create_subscription<Imu>(
      "~/imu", rclcpp::SensorDataQoS(), [&](const Imu& msg) { messages.push_back(msg); });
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
  const std::string frame = "host/joystick/1";
  const std::string topic = publisher->get_topic_name();
  auto hudSource = SubscribeImuPose(*node, "ros-imu://" + topic + "#" + frame);
  ASSERT_TRUE(hudSource);
  ASSERT_TRUE(wait([&] { return publisher->get_subscription_count() == 2; }));

  CInputManager input;
  PERIPHERALS::CPeripherals peripherals(input, CServiceBroker::GetGameControllerManager());
  auto stick = std::make_shared<PERIPHERALS::CPeripheralJoystick>(
      peripherals, PERIPHERALS::PeripheralScanResult{}, nullptr);
  CRos2ControllerImu observer(stick, node->get_clock(), publisher, frame);

  const auto start = std::chrono::steady_clock::now() - 300ms;
  const std::array<std::chrono::nanoseconds, 3> offsets{0ns, 1ns, 200ms};
  const bool previousFocus = g_application.IsAppFocused();
  std::vector<std::optional<SPATIAL::PoseSample>> poses;
  for (size_t i = 0; i < offsets.size(); ++i)
  {
    g_application.SetAppFocused(i != 1);
    std::this_thread::sleep_for(1ms);
    const JOYSTICK::MotionState motion{{0, 9.81f, 0}, {0, static_cast<float>(i + 1), 0}};
    stick->OnInputFrame(std::array{JOYSTICK::MotionSample{motion, start + offsets[i], true}});
    poses.emplace_back(stick->GetPoseSample());
  }
  stick->OnInputFrame();
  g_application.SetAppFocused(previousFocus);

  ASSERT_TRUE(wait([&] { return messages.size() >= poses.size(); }));
  ASSERT_EQ(poses.size(), messages.size());
  for (size_t i = 0; i < messages.size(); ++i)
  {
    SCOPED_TRACE(i);
    ASSERT_TRUE(poses[i]);
    EXPECT_EQ(poses[i]->stamp.source, stick->MotionSourceId());
    EXPECT_EQ(poses[i]->stamp.session, poses[0]->stamp.session);
    EXPECT_EQ(poses[i]->stamp.received, start + offsets[i]);
    const auto& msg = messages[i];
    ASSERT_EQ(msg.header.frame_id, frame);
    EXPECT_EQ(msg.angular_velocity.z, static_cast<double>(i + 1));
    EXPECT_NEAR(msg.linear_acceleration.z, 9.81, 1e-5);
    EXPECT_EQ(msg.orientation_covariance[0], 0);
    const auto& q = msg.orientation;
    EXPECT_TRUE(poses[i]->estimate.Orientation()->SameRotation(
        CONTROLLER_TO_ROS.Inverse() * SPATIAL::Quaternion{q.x, q.y, q.z, q.w} * CONTROLLER_TO_ROS));
    const auto dt = RosHeaderTime(msg.header.stamp) - RosHeaderTime(messages.front().header.stamp);
    EXPECT_EQ(dt, offsets[i]);
  }

  const auto lastAcquisition = RosHeaderTime(messages.back().header.stamp);
  ASSERT_TRUE(wait(
      [&]
      {
        const auto pose = hudSource->GetPoseSample();
        return pose && pose->stamp.acquired && pose->stamp.acquired->ticks == lastAcquisition;
      }));
  const auto imageTransform = [](const SPATIAL::PoseSample& sample)
  {
    const auto rotation = GAME::CControllerAnimation::PhysicalRotation(sample, sample.stamp.received);
    return GUILIB::ImageRotation(rotation, {120, 75}, 1.2f);
  };
  const auto localImage = imageTransform(*poses.back());
  const auto hudImage = imageTransform(*hudSource->GetPoseSample());
  for (size_t row = 0; row < 3; ++row)
    for (size_t column = 0; column < 4; ++column)
      EXPECT_NEAR(localImage.m[row][column], hudImage.m[row][column], 1e-5f);
}
