/*
 *  Copyright (C) 2026 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#include "Ros2Observation.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <numeric>

using namespace KODI;
using namespace SMART_HOME;
using namespace std::chrono_literals;

namespace
{
using Vector3 = geometry_msgs::msg::Vector3;
using Covariance = std::array<double, 9>;

std::optional<SPATIAL::PoseVector> ReadVector(const Vector3& value, const Covariance& covariance)
{
  if (covariance[0] == -1 || !std::isfinite(value.x) || !std::isfinite(value.y) ||
      !std::isfinite(value.z))
    return {};
  return SPATIAL::PoseVector{value.x, value.y, value.z};
}

void WriteVector(const std::optional<SPATIAL::PoseVector>& measurement,
                 Vector3& value,
                 Covariance& covariance)
{
  if (!measurement || !std::ranges::all_of(*measurement, [](double v) { return std::isfinite(v); }))
  {
    covariance[0] = -1;
    return;
  }
  const auto [x, y, z] = CONTROLLER_TO_ROS.Rotate(*measurement);
  value.x = x;
  value.y = y;
  value.z = z;
}
} // namespace

std::chrono::nanoseconds SMART_HOME::RosHeaderTime(const builtin_interfaces::msg::Time& time)
{
  if (time.nanosec >= 1'000'000'000)
    return -1ns;
  return std::chrono::seconds(time.sec) + std::chrono::nanoseconds(time.nanosec);
}

std::optional<SPATIAL::SampleStamp> CRos2ObservationStream::Stamp(
    const std::string& frame,
    std::chrono::nanoseconds acquired,
    std::chrono::nanoseconds rosNow,
    std::chrono::steady_clock::time_point received,
    const rmw_gid_t& publisher,
    bool simulatedTime,
    uint64_t publication)
{
  if (frame.empty() || acquired < 0ns)
    return {};

  const bool newSource = !m_last || !std::ranges::equal(publisher.data, m_publisher.data);
  if (newSource)
  {
    m_lastPublication.reset();
    m_lostSample = false;
  }
  if (!RecordPublication(publication))
    return {};
  const bool clockReset = m_last && (rosNow < m_rosNow || simulatedTime != m_simulatedTime);
  m_rosNow = rosNow;
  m_simulatedTime = simulatedTime;
  if (clockReset || newSource)
    ++m_epoch;

  const bool stamped = acquired != 0ns;
  const bool newSegment =
      newSource || clockReset || frame != m_frame || stamped != m_last->acquired.has_value();
  if (!newSegment && (stamped ? acquired <= m_last->acquired->ticks : received <= m_last->received))
    return {};

  SPATIAL::SampleStamp stamp;
  stamp.source = newSource ? SPATIAL::AllocateSourceId() : m_last->source;
  stamp.sequence = m_last ? m_last->sequence + 1 : 1;
  stamp.continuity = m_last ? m_last->continuity + (newSegment || m_lostSample) : 1;
  m_lostSample = false;
  stamp.received = received;
  if (stamped)
    stamp.acquired = SPATIAL::AcquisitionTime{"ros", m_epoch, acquired};
  m_frame = frame;
  m_publisher = publisher;
  m_last = stamp;
  return stamp;
}

void CRos2ObservationStream::SkipFrame(const rmw_message_info_t& info)
{
  if (m_last && std::ranges::equal(info.publisher_gid.data, m_publisher.data))
    RecordPublication(info.publication_sequence_number);
}

bool CRos2ObservationStream::RecordPublication(uint64_t publication)
{
  if (publication == RMW_MESSAGE_INFO_SEQUENCE_NUMBER_UNSUPPORTED)
    return true;
  if (m_lastPublication)
  {
    if (publication <= *m_lastPublication)
      return false;
    if (publication - *m_lastPublication > 1)
      m_lostSample = true;
  }
  m_lastPublication = publication;
  return true;
}

std::optional<SPATIAL::PoseMatrix> SMART_HOME::ReadImuCovariance(const Covariance& covariance)
{
  if (std::ranges::all_of(covariance, [](double x) { return x == 0; }) ||
      !std::ranges::all_of(covariance, [](double x) { return std::isfinite(x); }))
    return {};
  SPATIAL::PoseMatrix block{};
  SPATIAL::PoseMatrix correlation{};
  constexpr double tolerance = 64.0 * std::numeric_limits<double>::epsilon();
  for (size_t i = 0; i < 3; ++i)
  {
    block[i][i] = covariance[i * 3 + i];
    if (block[i][i] < 0)
      return {};
    for (size_t j = 0; j < i; ++j)
    {
      const double scale = std::sqrt(block[i][i]) * std::sqrt(block[j][j]);
      const double a = covariance[i * 3 + j], b = covariance[j * 3 + i];
      if (std::abs(a - b) > tolerance * scale)
        return {};
      block[i][j] = block[j][i] = std::midpoint(a, b);
      if (scale == 0.0 && block[i][j] != 0.0)
        return {};
      const double r = scale > 0.0 ? block[i][j] / scale : 0.0;
      if (std::abs(r) > 1.0 + tolerance)
        return {};
      correlation[i][j] = r;
    }
  }
  // The remaining principal minor is the determinant of the correlation matrix.
  const double xy = correlation[1][0], xz = correlation[2][0], yz = correlation[2][1];
  if (1.0 + 2.0 * xy * xz * yz - xy * xy - xz * xz - yz * yz < -tolerance)
    return {};
  return block;
}

std::optional<SPATIAL::PoseSample> SMART_HOME::ReadImuOrientation(
    const sensor_msgs::msg::Imu& message,
    const SPATIAL::SampleStamp& stamp,
    const SPATIAL::FrameId& reference,
    ImuCovarianceConversion convert)
{
  if (message.orientation_covariance[0] == -1 || message.header.frame_id.empty() ||
      reference.name.empty())
    return {};
  const auto& q = message.orientation;
  const auto rotation = SPATIAL::Quaternion{q.x, q.y, q.z, q.w}.Normalized();
  if (!rotation)
    return {};
  SPATIAL::PoseCovariance uncertainty;
  if (const auto covariance = ReadImuCovariance(message.orientation_covariance))
    uncertainty.angle = convert ? convert(*rotation, *covariance)
                                : SPATIAL::RotateCovariance(*covariance, *rotation);
  auto estimate = SPATIAL::PoseEstimate::Create({}, rotation, uncertainty);
  if (!estimate)
    estimate = SPATIAL::PoseEstimate::Create({}, rotation);
  return SPATIAL::PoseSample{*estimate,
                             {stamp,
                              reference,
                              {message.header.frame_id, stamp.source, stamp.continuity},
                              stamp.continuity}};
}

SPATIAL::ImuSample SMART_HOME::ReadImuMeasurements(const sensor_msgs::msg::Imu& message,
                                                   const SPATIAL::SampleStamp& stamp)
{
  return {{message.header.frame_id, stamp.source, stamp.continuity},
          stamp,
          ReadVector(message.angular_velocity, message.angular_velocity_covariance),
          ReadVector(message.linear_acceleration, message.linear_acceleration_covariance)};
}

sensor_msgs::msg::Imu SMART_HOME::ControllerImuMessage(
    const SPATIAL::ImuSample& raw, const std::optional<SPATIAL::PoseSample>& sensorPose)
{
  sensor_msgs::msg::Imu message;
  WriteVector(raw.angularRate, message.angular_velocity, message.angular_velocity_covariance);
  WriteVector(raw.specificForce, message.linear_acceleration,
              message.linear_acceleration_covariance);

  if (sensorPose && sensorPose->estimate.Orientation() && sensorPose->stamp.body == raw.sensor &&
      raw.stamp.SameStream(sensorPose->stamp) && raw.stamp.sequence == sensorPose->stamp.sequence)
  {
    const auto q =
        CONTROLLER_TO_ROS * *sensorPose->estimate.Orientation() * CONTROLLER_TO_ROS.Inverse();
    message.orientation.x = q.x;
    message.orientation.y = q.y;
    message.orientation.z = q.z;
    message.orientation.w = q.w;
    if (const auto& covariance = sensorPose->estimate.Covariance().angle)
    {
      const auto axes = CONTROLLER_TO_ROS * sensorPose->estimate.Orientation()->Inverse();
      const auto block = SPATIAL::RotateCovariance(*covariance, axes);
      for (size_t i = 0; i < 3; ++i)
        std::ranges::copy(block[i], message.orientation_covariance.begin() + 3 * i);
    }
  }
  else
    message.orientation_covariance[0] = -1;

  return message;
}
