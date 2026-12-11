/*
 *  Copyright (C) 2026 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#include "Ros2ControllerImu.h"

#include "Ros2Observation.h"
#include "peripherals/devices/PeripheralJoystick.h"

#include <chrono>
#include <utility>

using namespace KODI;
using namespace SMART_HOME;

CRos2ControllerImu::CRos2ControllerImu(
    std::shared_ptr<PERIPHERALS::CPeripheralJoystick> joystick,
    rclcpp::Clock::SharedPtr clock,
    rclcpp::Publisher<sensor_msgs::msg::Imu>::SharedPtr publisher,
    std::string frameId)
  : m_joystick(std::move(joystick)),
    m_clock(std::move(clock)),
    m_publisher(std::move(publisher)),
    m_frameId(std::move(frameId))
{
  m_joystick->RegisterMotionObserver(this);
}

CRos2ControllerImu::~CRos2ControllerImu()
{
  m_joystick->UnregisterMotionObserver(this);
}

void CRos2ControllerImu::OnControllerMotion(const SPATIAL::ImuSample& raw,
                                            const std::optional<SPATIAL::PoseSample>& sensorPose)
{
  auto message = ControllerImuMessage(raw, sensorPose);
  message.header.frame_id = m_frameId;
  if (m_clock->ros_time_is_active())
    m_lastRosTime.reset();
  else
  {
    const std::chrono::nanoseconds rosNow{m_clock->now().nanoseconds()};
    // Keep one offset per connection and clock epoch so callback latency
    // cannot reorder closely spaced device receipts.
    if (!m_lastRosTime || rosNow < *m_lastRosTime)
    {
      const auto steadyNow = std::chrono::steady_clock::now().time_since_epoch();
      m_rosOffset = rosNow - std::chrono::duration_cast<std::chrono::nanoseconds>(steadyNow);
    }
    m_lastRosTime = rosNow;

    const auto receipt = raw.stamp.received.time_since_epoch();
    const auto rosReceipt =
        m_rosOffset + std::chrono::duration_cast<std::chrono::nanoseconds>(receipt);
    if (rosReceipt.count() > 0)
      message.header.stamp = rclcpp::Time(rosReceipt.count());
  }
  m_publisher->publish(message);
}
