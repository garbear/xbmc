/*
 *  Copyright (C) 2026 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#include "smarthome/ros2/Ros2PropertyManager.h"

#include <thread>

#include <gtest/gtest.h>
#include <rclcpp/rclcpp.hpp>
#include <std_msgs/msg/float32.hpp>

using namespace KODI::SMART_HOME;
using namespace std::chrono_literals;

TEST(TestRos2PropertyManager, PropertyExpiryUsesTheLastMessageOnThatTopic)
{
  using Float32 = std_msgs::msg::Float32;
  const auto context = std::make_shared<rclcpp::Context>();
  context->init(0, nullptr);
  const auto node = std::make_shared<rclcpp::Node>(
      "test_kodi_property_age",
      rclcpp::NodeOptions{}.context(context).use_intra_process_comms(true));
  rclcpp::ExecutorOptions options;
  options.context = context;
  rclcpp::executors::SingleThreadedExecutor executor{options};
  std::string activeSystem;
  CRos2PropertyManager manager{"/test_kodi_property_age",
                               [&](const std::string& name) { activeSystem = name; }};
  manager.Initialize(node);
  const auto read = [&manager](const char* name, std::chrono::milliseconds age)
  { return manager.Property("airlab", name, SmartHomePropertyType::FLOAT32, age); };
  const auto ir = node->create_publisher<Float32>("/test_kodi_property_age/airlab/ir", 1);
  const auto rtc = node->create_publisher<Float32>("/test_kodi_property_age/airlab/rtc", 1);
  EXPECT_FALSE(read("ir", 2s));
  EXPECT_FALSE(read("rtc", 2s));
  Float32 sample;
  sample.data = 3.25f;
  executor.add_node(node);
  const auto receive = [&](const auto& publisher, const char* name)
  {
    const auto start = std::chrono::steady_clock::now();
    publisher->publish(sample);
    while (std::chrono::steady_clock::now() - start < 2s)
    {
      executor.spin_once(10ms);
      // Allow for scheduling delays while requiring a message from this call
      const auto elapsed = std::chrono::steady_clock::now() - start;
      if (read(name, std::chrono::ceil<std::chrono::milliseconds>(elapsed)))
        return true;
    }
    return false;
  };
  EXPECT_TRUE(activeSystem.empty());
  ASSERT_TRUE(receive(ir, "ir"));
  EXPECT_EQ("airlab", activeSystem);
  std::this_thread::sleep_for(10ms);
  ASSERT_TRUE(receive(rtc, "rtc"));
  EXPECT_FALSE(read("ir", 5ms));
  EXPECT_TRUE(read("rtc", 2s));
  EXPECT_TRUE(read("ir", 0ms));

  // A repeated value still renews its own freshness
  EXPECT_TRUE(receive(ir, "ir"));
  EXPECT_EQ(1U, node->count_subscribers("/test_kodi_property_age/airlab/ir"));
  manager.Deinitialize();
  context->shutdown("Test finished");
}
