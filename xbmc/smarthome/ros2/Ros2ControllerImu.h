/*
 *  Copyright (C) 2026 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#pragma once

#include "input/spatial/IControllerMotionObserver.h"

#include <chrono>
#include <memory>
#include <optional>
#include <string>

#include <rclcpp/clock.hpp>
#include <rclcpp/publisher.hpp>
#include <sensor_msgs/msg/imu.hpp>

namespace PERIPHERALS
{
class CPeripheralJoystick;
}

namespace KODI::SMART_HOME
{
class CRos2ControllerImu : public JOYSTICK::IControllerMotionObserver
{
public:
  CRos2ControllerImu(std::shared_ptr<PERIPHERALS::CPeripheralJoystick> joystick,
                     rclcpp::Clock::SharedPtr clock,
                     rclcpp::Publisher<sensor_msgs::msg::Imu>::SharedPtr publisher,
                     std::string frameId);
  ~CRos2ControllerImu() override;

  void OnControllerMotion(const SPATIAL::ImuSample& raw,
                          const std::optional<SPATIAL::PoseSample>& sensorPose) override;

private:
  const std::shared_ptr<PERIPHERALS::CPeripheralJoystick> m_joystick;
  const rclcpp::Clock::SharedPtr m_clock;
  const rclcpp::Publisher<sensor_msgs::msg::Imu>::SharedPtr m_publisher;
  const std::string m_frameId;
  std::optional<std::chrono::nanoseconds> m_lastRosTime;
  std::chrono::nanoseconds m_rosOffset{};
};
} // namespace KODI::SMART_HOME
