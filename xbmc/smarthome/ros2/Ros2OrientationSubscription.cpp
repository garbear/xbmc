/*
 *  Copyright (C) 2026 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#include "Ros2OrientationSubscription.h"

#include <chrono>
#include <cmath>
#include <mutex>

#include <rclcpp/rclcpp.hpp>
#include <sensor_msgs/msg/imu.hpp>

using namespace KODI::SMART_HOME;
using namespace std::chrono_literals;

namespace
{
class COrientationSubscription : public IImuOrientation
{
public:
  using Imu = sensor_msgs::msg::Imu;
  using Clock = std::chrono::steady_clock;

  std::optional<std::array<double, 4>> GetOrientation() const override
  {
    std::lock_guard lock(m_mutex);
    return Clock::now() - m_received < 1s ? m_orientation : std::nullopt;
  }

  void OnImu(const Imu& message)
  {
    if (message.orientation_covariance[0] < 0)
      return;
    const auto& q = message.orientation;
    const double norm = std::hypot(std::hypot(q.x, q.y), std::hypot(q.z, q.w));
    if (!std::isfinite(norm) || norm == 0)
      return;

    std::lock_guard lock(m_mutex);
    const auto now = Clock::now();
    // Keep one controller selected while its stream is live
    if (message.header.frame_id != m_frame && m_orientation && now - m_received < 1s)
      return;
    m_frame = message.header.frame_id;
    m_orientation = {q.x / norm, q.y / norm, q.z / norm, q.w / norm};
    m_received = now;
  }

  rclcpp::Subscription<Imu>::SharedPtr subscription;

private:
  mutable std::mutex m_mutex;
  std::string m_frame;
  std::optional<std::array<double, 4>> m_orientation;
  Clock::time_point m_received{};
};
} // namespace

std::shared_ptr<IImuOrientation> KODI::SMART_HOME::SubscribeImuOrientation(rclcpp::Node& node,
                                                                           const std::string& topic)
{
  auto source = std::make_shared<COrientationSubscription>();
  source->subscription = node.create_subscription<COrientationSubscription::Imu>(
      topic, rclcpp::SensorDataQoS().keep_last(1),
      [weak = std::weak_ptr(source)](COrientationSubscription::Imu::ConstSharedPtr msg)
      {
        if (auto source = weak.lock())
          source->OnImu(*msg);
      });
  return source;
}
