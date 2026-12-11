/*
 *  Copyright (C) 2026 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#pragma once

#include "spatial/Pose.h"
#include "spatial/imu/ImuSample.h"

#include <array>
#include <chrono>
#include <optional>
#include <string>

#include <rmw/types.h>
#include <sensor_msgs/msg/imu.hpp>

namespace KODI::SMART_HOME
{
// Right/up/back controller coordinates expressed in ROS forward/left/up axes.
inline constexpr SPATIAL::Quaternion CONTROLLER_TO_ROS{0.5, -0.5, -0.5, 0.5};

std::chrono::nanoseconds RosHeaderTime(const builtin_interfaces::msg::Time& time);

// One ordered stream per subscription. Its owner serializes callbacks.
class CRos2ObservationStream
{
public:
  std::optional<SPATIAL::SampleStamp> Stamp(
      const std::string& frame,
      std::chrono::nanoseconds acquired,
      std::chrono::nanoseconds rosNow,
      std::chrono::steady_clock::time_point received,
      const rmw_gid_t& publisher = {},
      bool simulatedTime = false,
      uint64_t publication = RMW_MESSAGE_INFO_SEQUENCE_NUMBER_UNSUPPORTED);

  // A multiplexed topic may deliver other frames between two readings of this sensor.
  void SkipFrame(const rmw_message_info_t& info);

private:
  bool RecordPublication(uint64_t publication);

  rmw_gid_t m_publisher{};
  std::optional<uint64_t> m_lastPublication;
  bool m_lostSample{false};
  std::string m_frame;
  std::optional<SPATIAL::SampleStamp> m_last;
  std::chrono::nanoseconds m_rosNow{};
  uint64_t m_epoch{0};
  bool m_simulatedTime{false};
};

std::optional<SPATIAL::PoseMatrix> ReadImuCovariance(const std::array<double, 9>& covariance);
using ImuCovarianceConversion = std::optional<SPATIAL::PoseMatrix> (*)(const SPATIAL::Quaternion&,
                                                                       const SPATIAL::PoseMatrix&);
std::optional<SPATIAL::PoseSample> ReadImuOrientation(const sensor_msgs::msg::Imu& message,
                                                      const SPATIAL::SampleStamp& stamp,
                                                      const SPATIAL::FrameId& reference,
                                                      ImuCovarianceConversion convert = nullptr);
SPATIAL::ImuSample ReadImuMeasurements(const sensor_msgs::msg::Imu& message,
                                       const SPATIAL::SampleStamp& stamp);

sensor_msgs::msg::Imu ControllerImuMessage(const SPATIAL::ImuSample& raw,
                                           const std::optional<SPATIAL::PoseSample>& sensorPose);
} // namespace KODI::SMART_HOME
