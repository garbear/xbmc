/*
 *  Copyright (C) 2026 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#include "Ros2PoseSubscription.h"

#include "Ros2Observation.h"
#include "spatial/imu/ImuAttitudeTracker.h"

#include <chrono>
#include <mutex>
#include <string_view>
#include <utility>

#include <rclcpp/rclcpp.hpp>

using namespace KODI;
using namespace SMART_HOME;

namespace
{
using Imu = sensor_msgs::msg::Imu;

class CImuPoseSubscription : public SPATIAL::IPoseSource
{
public:
  CImuPoseSubscription(bool raw, std::string frame)
    : m_raw(raw),
      m_autoSelect(!raw && frame.empty()),
      m_frame(std::move(frame))
  {
  }

  std::optional<SPATIAL::PoseSample> GetPoseSample() const override
  {
    std::lock_guard lock(m_mutex);
    return m_pose;
  }

  void OnImu(const Imu& msg, const rclcpp::MessageInfo& info, rclcpp::Clock& clock)
  {
    const auto received = std::chrono::steady_clock::now();
    std::lock_guard lock(m_mutex);
    const auto& delivery = info.get_rmw_message_info();
    // A reconnect can assign a different peripheral address. Keep explicit
    // selectors and raw sensor fusion bound to the original device.
    if (m_autoSelect && !m_frame.empty() && m_frame != msg.header.frame_id &&
        received - m_lastFrame > std::chrono::milliseconds{250})
    {
      m_pose.reset();
      m_frame.clear();
    }
    if (!m_frame.empty() && m_frame != msg.header.frame_id)
    {
      if (m_raw)
        m_stream.SkipFrame(delivery);
      return;
    }
    const auto stamp = m_stream.Stamp(msg.header.frame_id, RosHeaderTime(msg.header.stamp),
                                      std::chrono::nanoseconds(clock.now().nanoseconds()), received,
                                      delivery.publisher_gid, clock.ros_time_is_active(),
                                      m_raw ? delivery.publication_sequence_number
                                            : RMW_MESSAGE_INFO_SEQUENCE_NUMBER_UNSUPPORTED);
    if (!stamp)
      return;

    const SPATIAL::FrameId body{msg.header.frame_id + "/controller", stamp->source,
                                stamp->continuity};
    const SPATIAL::FrameId reference{"controller-gravity", stamp->source, stamp->continuity};
    if (m_raw)
    {
      const auto raw = ReadImuMeasurements(msg, *stamp);
      if (!m_tracker || m_tracker->SensorFrame() != raw.sensor)
        m_tracker.emplace(raw.sensor, body, reference, SPATIAL::ImuBiasParameters{},
                          CONTROLLER_TO_ROS.Inverse());
      if (m_tracker->Update(raw))
      {
        const auto attitude = m_tracker->GetPose();
        m_pose = attitude ? std::optional{attitude->pose} : std::nullopt;
      }
    }
    else
    {
      const SPATIAL::FrameId rosReference{"ros-gravity", stamp->source, stamp->continuity};
      const bool hadPose = m_pose.has_value();
      m_pose = ReadImuOrientation(msg, *stamp, rosReference);
      if (m_pose)
      {
        if (!hadPose)
          ++m_session;
        m_pose->stamp.session = m_session;
      }
      if (m_pose)
        m_pose = m_pose->WithMount({m_pose->stamp.body, body, {CONTROLLER_TO_ROS, {}}});
      if (m_pose)
        m_pose = m_pose->InReference({reference, rosReference, {CONTROLLER_TO_ROS.Inverse(), {}}});
    }
    if (m_pose)
    {
      m_lastFrame = received;
      if (m_frame.empty())
        m_frame = msg.header.frame_id;
    }
  }

  rclcpp::Subscription<Imu>::SharedPtr subscription;

private:
  const bool m_raw;
  const bool m_autoSelect;
  std::chrono::steady_clock::time_point m_lastFrame{};
  std::string m_frame;
  uint64_t m_session{};
  mutable std::mutex m_mutex;
  CRos2ObservationStream m_stream;
  std::optional<SPATIAL::CImuAttitudeTracker> m_tracker;
  std::optional<SPATIAL::PoseSample> m_pose;
};
} // namespace

std::shared_ptr<SPATIAL::IPoseSource> SMART_HOME::SubscribeImuPose(rclcpp::Node& node,
                                                                   const std::string& address)
{
  constexpr std::string_view supplied = "ros-imu://";
  constexpr std::string_view raw = "ros-imu-raw://";
  const bool estimate = address.starts_with(raw);
  if (!estimate && !address.starts_with(supplied))
    return {};
  const auto start = estimate ? raw.size() : supplied.size();
  const auto hash = address.find('#', start);
  const auto topic = address.substr(start, hash - start);
  const auto frame = hash == std::string::npos ? "" : address.substr(hash + 1);
  if (!topic.starts_with('/') || (hash != std::string::npos && frame.empty()))
    return {};

  auto source = std::make_shared<CImuPoseSubscription>(estimate, frame);
  // Frame selection happens after DDS queues messages from every device on the topic.
  source->subscription =
      node.create_subscription<Imu>(topic, rclcpp::SensorDataQoS().keep_last(128),
                                    [weak = std::weak_ptr(source), clock = node.get_clock()](
                                        const Imu& message, const rclcpp::MessageInfo& info)
                                    {
                                      if (auto source = weak.lock())
                                        source->OnImu(message, info, *clock);
                                    });
  return source;
}
