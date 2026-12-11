/*
 *  Copyright (C) 2026 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#include "Ros2VehicleSubscriber.h"

#include "Ros2Observation.h"
#include "smarthome/utils/RosNameUtils.h"
#include "spatial/Attitude.h"

#include <mutex>

#include <rclcpp/rclcpp.hpp>

using namespace KODI;
using namespace SMART_HOME;
using namespace SPATIAL;

namespace
{
using Imu = sensor_msgs::msg::Imu;

std::optional<SampleStamp> Stamp(CRos2ObservationStream& stream,
                                 const std_msgs::msg::Header& header,
                                 rclcpp::Clock& clock,
                                 const rclcpp::MessageInfo& info)
{
  return stream.Stamp(header.frame_id, RosHeaderTime(header.stamp),
                      std::chrono::nanoseconds(clock.now().nanoseconds()),
                      std::chrono::steady_clock::now(), info.get_rmw_message_info().publisher_gid,
                      clock.ros_time_is_active());
}
} // namespace

struct CRos2VehicleSubscriber::State
{
  explicit State(const std::string& vehicleNamespace)
    : body{BuildRosName(vehicleNamespace, {"base_link"})},
      odom{BuildRosName(vehicleNamespace, {"odom"})}
  {
  }

  void UpdateAttitude(const Imu& message, const SampleStamp& stamp)
  {
    // The vehicle AHRS applies the sensor mount and zeroes yaw in its odometry session.
    const FrameId reference{odom, stamp.source, stamp.continuity};
    if (message.header.frame_id == "base_link")
    {
      // ahrs/imu propagates gravity uncertainty into its output RPY coordinates.
      snapshot.attitude = ReadImuOrientation(message, stamp, reference, FromEulerCovariance);
      if (snapshot.attitude)
        snapshot.attitude->stamp.body = body;
    }
    else
      snapshot.attitude.reset();
  }

  const FrameId body;
  const std::string odom;
  VehicleSnapshot snapshot;
  CRos2ObservationStream imuStream;
  std::mutex mutex;
};

CRos2VehicleSubscriber::CRos2VehicleSubscriber(const std::shared_ptr<rclcpp::Node>& node,
                                               const std::string& vehicleNamespace)
  : m_state(std::make_shared<State>(vehicleNamespace))
{
  auto clock = node->get_clock();
  m_imuSubscriber = node->create_subscription<Imu>(
      BuildRosName(vehicleNamespace, {"ahrs/imu"}), rclcpp::SensorDataQoS(),
      [state = m_state, clock](const Imu& message, const rclcpp::MessageInfo& info)
      {
        std::lock_guard lock(state->mutex);
        if (auto stamp = Stamp(state->imuStream, message.header, *clock, info))
          state->UpdateAttitude(message, *stamp);
      });
}

VehicleSnapshot CRos2VehicleSubscriber::Snapshot() const
{
  std::lock_guard lock(m_state->mutex);
  return m_state->snapshot;
}
