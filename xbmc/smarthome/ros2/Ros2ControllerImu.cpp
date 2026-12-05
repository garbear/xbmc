/*
 *  Copyright (C) 2026 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#include "Ros2ControllerImu.h"

#include "peripherals/devices/Peripheral.h"
#include "spatial/MotionSample.h"

#include <array>
#include <chrono>
#include <utility>

using namespace KODI;
using namespace SMART_HOME;

namespace
{
// SDL reports right, up, and toward the player. ROS uses forward, left, up
std::array<double, 3> ToBodyFrame(const std::array<float, 3>& vector)
{
  return {-static_cast<double>(vector[2]), -static_cast<double>(vector[0]),
          static_cast<double>(vector[1])};
}
} // namespace

CRos2ControllerImu::CRos2ControllerImu(
    PERIPHERALS::PeripheralPtr peripheral,
    rclcpp::Clock::SharedPtr clock,
    rclcpp::Publisher<sensor_msgs::msg::Imu>::SharedPtr publisher,
    std::string frameId)
  : m_peripheral(std::move(peripheral)),
    m_clock(std::move(clock)),
    m_publisher(std::move(publisher)),
    m_frameId(std::move(frameId))
{
  m_peripheral->RegisterJoystickDriverHandler(this, true);
}

CRos2ControllerImu::~CRos2ControllerImu()
{
  m_peripheral->UnregisterJoystickDriverHandler(this);
}

bool CRos2ControllerImu::WantsBackgroundMotion() const
{
#if defined(TARGET_DARWIN_OSX)
  return m_peripheral->GetBusType() == PERIPHERALS::PERIPHERAL_BUS_GCCONTROLLER;
#else
  return false;
#endif
}

void CRos2ControllerImu::OnMotion(const SPATIAL::MotionState& state)
{
  sensor_msgs::msg::Imu message;
  message.header.stamp = m_clock->now();
  message.header.frame_id = m_frameId;

  const auto acceleration = ToBodyFrame(state.accelerometer);
  message.linear_acceleration.x = acceleration[0];
  message.linear_acceleration.y = acceleration[1];
  message.linear_acceleration.z = acceleration[2];

  const auto angularVelocity = ToBodyFrame(state.gyroscope);
  message.angular_velocity.x = angularVelocity[0];
  message.angular_velocity.y = angularVelocity[1];
  message.angular_velocity.z = angularVelocity[2];

  const auto elapsed = std::chrono::steady_clock::now().time_since_epoch();
  const auto orientation = m_orientation.Update(acceleration, angularVelocity,
                                                std::chrono::duration<double>(elapsed).count());
  if (orientation)
  {
    message.orientation.x = (*orientation)[0];
    message.orientation.y = (*orientation)[1];
    message.orientation.z = (*orientation)[2];
    message.orientation.w = (*orientation)[3];
  }
  else
    message.orientation_covariance[0] = -1.0;

  m_publisher->publish(message);
}
