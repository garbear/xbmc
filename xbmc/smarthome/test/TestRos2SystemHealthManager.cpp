/*
 *  Copyright (C) 2026 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#include "smarthome/ros2/Ros2SystemHealthManager.h"

#include <limits>
#include <thread>

#include <gtest/gtest.h>
#include <oasis_msgs/msg/system_telemetry.hpp>
#include <rclcpp/rclcpp.hpp>
#include <std_msgs/msg/float32.hpp>

using namespace KODI::SMART_HOME;
using namespace std::chrono_literals;

TEST(TestRos2SystemHealthManager, SubscribesToUPSOnFirstUPSRequest)
{
  const auto context = std::make_shared<rclcpp::Context>();
  context->init(0, nullptr);
  const auto node =
      std::make_shared<rclcpp::Node>("test_kodi_ups", rclcpp::NodeOptions{}.context(context));
  CRos2SystemHealthManager manager{"/test_kodi_ups"};
  manager.Initialize(node);

  manager.CPUUtilization("patio");
  manager.IsActive("patio", 2s, SystemActivitySource::Any);
  manager.Property("patio", "temperature", SmartHomePropertyType::FLOAT32);
  EXPECT_EQ(1U, node->count_subscribers("/test_kodi_ups/patio/system_telemetry"));
  EXPECT_EQ(0U, node->count_subscribers("/test_kodi_ups/patio/ups_status"));

  manager.IsActive("train", 2s, SystemActivitySource::UPS);
  EXPECT_EQ(1U, node->count_subscribers("/test_kodi_ups/train/ups_status"));
  manager.GetUPSDetails("train");
  manager.BatteryLoad("train");
  EXPECT_EQ(1U, node->count_subscribers("/test_kodi_ups/train/ups_status"));
  manager.BatteryCharge("patio");
  EXPECT_EQ(1U, node->count_subscribers("/test_kodi_ups/patio/ups_status"));

  manager.Deinitialize();
  EXPECT_EQ(0U, node->count_subscribers("/test_kodi_ups/train/ups_status"));
  context->shutdown("Test finished");
}

TEST(TestRos2SystemHealthManager, PropertyExpiryUsesTheLastMessageOnThatTopic)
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
  CRos2SystemHealthManager manager{"/test_kodi_property_age"};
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
  ASSERT_TRUE(receive(ir, "ir"));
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

TEST(TestRos2SystemHealthManager, ReceivesMemoryAndThermalStateFromSystemTelemetry)
{
  using SystemTelemetry = oasis_msgs::msg::SystemTelemetry;
  const auto context = std::make_shared<rclcpp::Context>();
  context->init(0, nullptr);
  const auto node = std::make_shared<rclcpp::Node>(
      "test_kodi_memory", rclcpp::NodeOptions{}.context(context).use_intra_process_comms(true));
  rclcpp::ExecutorOptions executorOptions;
  executorOptions.context = context;
  rclcpp::executors::SingleThreadedExecutor executor{executorOptions};
  CRos2SystemHealthManager manager{"/test_kodi_memory"};
  manager.Initialize(node);
  EXPECT_EQ(0U, manager.GetMemoryUsage("patio").totalBytes);
  EXPECT_TRUE(manager.CPUThermalState("patio").empty());
  EXPECT_EQ(0U, node->count_subscribers("/test_kodi_memory/patio/memory_used_bytes"));

  const auto publisher =
      node->create_publisher<SystemTelemetry>("/test_kodi_memory/patio/system_telemetry", 1);
  executor.add_node(node);
  SystemTelemetry message;
  message.cpu_thermal_state = SystemTelemetry::THERMAL_WARM;
  message.memory_used_bytes = 3ULL << 30;
  message.memory_free_bytes = 1ULL << 30;
  message.memory_total_bytes = 8ULL << 30;
  publisher->publish(message);
  executor.spin_some();
  EXPECT_EQ("WARM", manager.CPUThermalState("patio"));
  const auto memory = manager.GetMemoryUsage("patio");
  EXPECT_EQ(message.memory_used_bytes, memory.usedBytes);
  EXPECT_EQ(message.memory_free_bytes, memory.freeBytes);
  EXPECT_EQ(message.memory_total_bytes, memory.totalBytes);

  message = SystemTelemetry{};
  message.cpu_thermal_state = SystemTelemetry::THERMAL_UNKNOWN;
  publisher->publish(message);
  executor.spin_some();
  EXPECT_EQ("UNKNOWN", manager.CPUThermalState("patio"));
  EXPECT_EQ(0U, manager.GetMemoryUsage("patio").totalBytes);
  manager.Deinitialize();
  context->shutdown("Test finished");
}

TEST(TestRos2SystemHealthManager, AdvisoryUsesCurrentTemperatureAndPlatformLimit)
{
  using Telemetry = oasis_msgs::msg::SystemTelemetry;
  const auto context = std::make_shared<rclcpp::Context>();
  context->init(0, nullptr);
  const auto node = std::make_shared<rclcpp::Node>(
      "test_kodi_advisory", rclcpp::NodeOptions{}.context(context).use_intra_process_comms(true));
  rclcpp::ExecutorOptions options;
  options.context = context;
  rclcpp::executors::SingleThreadedExecutor executor{options};
  CRos2SystemHealthManager manager{"/test_kodi_advisory"};
  manager.Initialize(node);
  EXPECT_TRUE(manager.CPUThermalState("cpu", true).empty());
  auto publisher = node->create_publisher<Telemetry>("/test_kodi_advisory/cpu/system_telemetry", 1);
  executor.add_node(node);

  const auto check =
      [&](double temperature, double limit, const std::string& raw, const std::string& expected)
  {
    SCOPED_TRACE(::testing::Message() << temperature << " C, limit " << limit << ", " << raw);
    Telemetry msg;
    msg.cpu_temperature = temperature;
    msg.cpu_thermal_limit = limit;
    msg.cpu_thermal_state = raw;
    publisher->publish(msg);
    executor.spin_some();
    EXPECT_EQ(raw, manager.CPUThermalState("cpu"));
    EXPECT_EQ(expected, manager.CPUThermalState("cpu", true));
  };
  check(CTemperature::CreateFromFahrenheit(192.0).ToCelsius(), 110.0, "NORMAL", "WARM");
  check(CTemperature::CreateFromFahrenheit(160.0).ToCelsius(), 80.0, "NORMAL", "WARM");
  check(84.99, 110.0, "NORMAL", "NORMAL");
  check(85.0, 110.0, "NORMAL", "WARM");
  check(89.99, 110.0, "NORMAL", "WARM");
  check(90.0, 110.0, "NORMAL", "HOT");
  check(90.0, 110.0, "WARM", "HOT");
  check(99.99, 110.0, "NORMAL", "HOT");
  check(100.0, 110.0, "NORMAL", "HOT");
  check(100.01, 110.0, "NORMAL", "CRITICAL");
  check(100.01, 110.0, "WARM", "CRITICAL");
  check(100.01, 110.0, "HOT", "CRITICAL");
  check(CTemperature::CreateFromFahrenheit(216.0).ToCelsius(), 110.0, "NORMAL", "CRITICAL");
  check(67.99, 80.0, "NORMAL", "NORMAL");
  check(68.0, 80.0, "NORMAL", "WARM");
  check(74.99, 80.0, "NORMAL", "WARM");
  check(75.0, 80.0, "NORMAL", "HOT");
  check(75.0, 80.0, "WARM", "HOT");
  check(77.99, 90.0, "NORMAL", "NORMAL");
  check(78.0, 90.0, "NORMAL", "WARM");

  const double nan = std::numeric_limits<double>::quiet_NaN();
  const double infinity = std::numeric_limits<double>::infinity();
  check(0.0, 80.0, "NORMAL", "NORMAL");
  check(nan, 80.0, "NORMAL", "NORMAL");
  check(infinity, 80.0, "NORMAL", "NORMAL");
  check(95.0, 0.0, "NORMAL", "NORMAL");
  check(95.0, -1.0, "NORMAL", "NORMAL");
  check(95.0, nan, "NORMAL", "NORMAL");
  check(95.0, infinity, "NORMAL", "NORMAL");
  check(95.0, nan, "WARM", "WARM");
  check(102.0, nan, "HOT", "CRITICAL");
  check(102.0, 0.0, "NORMAL", "CRITICAL");
  check(102.0, 110.0, "UNKNOWN", "CRITICAL");
  check(102.0, nan, "", "CRITICAL");
  check(100.0, nan, "UNKNOWN", "UNKNOWN");
  check(100.0, nan, "CRITICAL", "CRITICAL");
  check(nan, nan, "", "");
  check(infinity, 110.0, "UNKNOWN", "UNKNOWN");
  check(95.0, 80.0, "", "");
  check(95.0, 80.0, "UNKNOWN", "UNKNOWN");
  check(30.0, 80.0, "WARM", "WARM");
  check(30.0, 80.0, "HOT", "HOT");
  check(30.0, 80.0, "CRITICAL", "CRITICAL");
  check(90.0, 80.0, "HOT", "HOT");
  check(95.0, 80.0, "CRITICAL", "CRITICAL");

  manager.Deinitialize();
  context->shutdown("Test finished");
}
