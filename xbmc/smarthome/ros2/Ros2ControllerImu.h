/*
 *  Copyright (C) 2026 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#pragma once

#include "input/joysticks/interfaces/IDriverHandler.h"
#include "peripherals/PeripheralTypes.h"
#include "smarthome/utils/ImuOrientation.h"

#include <string>

#include <rclcpp/clock.hpp>
#include <rclcpp/publisher.hpp>
#include <sensor_msgs/msg/imu.hpp>

namespace KODI::SMART_HOME
{
// Observe motion without capturing buttons or axes from other Kodi handlers
class CRos2ControllerImu : public JOYSTICK::IDriverHandler
{
public:
  CRos2ControllerImu(PERIPHERALS::PeripheralPtr peripheral,
                     rclcpp::Clock::SharedPtr clock,
                     rclcpp::Publisher<sensor_msgs::msg::Imu>::SharedPtr publisher,
                     std::string frameId);
  ~CRos2ControllerImu() override;

  bool OnButtonMotion(unsigned int, bool) override { return false; }
  bool OnHatMotion(unsigned int, JOYSTICK::HAT_STATE) override { return false; }
  bool OnAxisMotion(unsigned int, float, int, unsigned int) override { return false; }
  void OnInputFrame() override {}
  bool WantsBackgroundMotion() const override;
  void OnMotion(const JOYSTICK::MotionState& state) override;

private:
  const PERIPHERALS::PeripheralPtr m_peripheral;
  const rclcpp::Clock::SharedPtr m_clock;
  const rclcpp::Publisher<sensor_msgs::msg::Imu>::SharedPtr m_publisher;
  const std::string m_frameId;
  CImuOrientation m_orientation;
};
} // namespace KODI::SMART_HOME
