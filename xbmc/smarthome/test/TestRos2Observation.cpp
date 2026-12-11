/*
 *  Copyright (C) 2026 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#include "smarthome/ros2/Ros2Observation.h"

#include <chrono>
#include <limits>

#include <gtest/gtest.h>

using namespace KODI;
using namespace SMART_HOME;
using namespace std::chrono_literals;

TEST(TestRos2Observation, SeparatesReceiptOrderingClockEpochAndPublisher)
{
  CRos2ObservationStream stream;
  const auto received = std::chrono::steady_clock::time_point(50s);
  const auto first = stream.Stamp("imu", 5s, 6s, received);
  ASSERT_TRUE(first && first->acquired);
  EXPECT_EQ(first->acquired->ticks, 5s);
  EXPECT_EQ(first->received, received);
  EXPECT_FALSE(stream.Stamp("imu", 5s, 7s, received + 1s));
  EXPECT_FALSE(stream.Stamp("imu", 4s, 8s, received + 2s));
  const auto reset = stream.Stamp("imu", 1s, 2s, received + 3s);
  ASSERT_TRUE(reset && reset->acquired);
  EXPECT_NE(first->acquired->epoch, reset->acquired->epoch);
  EXPECT_FALSE(reset->SameStream(*first));
  const auto unstamped = stream.Stamp("imu", 0s, 3s, received + 4s);
  ASSERT_TRUE(unstamped);
  EXPECT_FALSE(unstamped->acquired);
  EXPECT_FALSE(unstamped->SameStream(*reset));
  EXPECT_FALSE(stream.Stamp("imu", 0s, 4s, received + 4s));
  const auto newFrame = stream.Stamp("other", 0s, 5s, received + 5s);
  ASSERT_TRUE(newFrame);
  EXPECT_NE(unstamped->continuity, newFrame->continuity);
  rmw_gid_t newPublisher{};
  newPublisher.data[0] = 1;
  const auto replacement = stream.Stamp("other", 1ms, 6s, received + 6s, newPublisher);
  ASSERT_TRUE(replacement);
  EXPECT_NE(replacement->source, newFrame->source);
  EXPECT_FALSE(stream.Stamp("", 2ms, 6s, received));
  EXPECT_FALSE(stream.Stamp("other", -1ns, 6s, received));
}

TEST(TestRos2Observation, LostRawPublicationsSplitIntegrationAcrossInterleavedFrames)
{
  CRos2ObservationStream stream;
  rmw_message_info_t delivery{};
  const auto receive = [&](uint64_t sequence)
  {
    return stream.Stamp("selected", sequence * 1ms, sequence * 1ms, {}, delivery.publisher_gid,
                        false, sequence);
  };
  const auto first = receive(1);
  ASSERT_TRUE(first);
  delivery.publication_sequence_number = 2;
  stream.SkipFrame(delivery);
  const auto selected = receive(3);
  ASSERT_TRUE(selected);
  EXPECT_TRUE(selected->SameStream(*first));
  delivery.publication_sequence_number = 5;
  stream.SkipFrame(delivery);
  EXPECT_FALSE(receive(4));
  const auto resumed = receive(6);
  ASSERT_TRUE(resumed);
  EXPECT_FALSE(resumed->SameStream(*selected));
  EXPECT_FALSE(receive(6));
}

TEST(TestRos2Observation, SuppliedPoseKeepsFramesAndUncertainty)
{
  sensor_msgs::msg::Imu msg;
  msg.header.frame_id = "sensor";
  msg.orientation.x = 1.0;
  msg.orientation.w = 1.0;
  msg.orientation_covariance = {1, 0, 0, 0, 4, 0, 0, 0, 9};
  const SPATIAL::SampleStamp stamp{31, 52, {}, {}, 23};
  const SPATIAL::FrameId reference{"local-gravity", 31, 23};
  const auto pose = ReadImuOrientation(msg, stamp, reference);
  ASSERT_TRUE(pose && pose->estimate.Covariance().angle);
  EXPECT_EQ(pose->stamp.reference, reference);
  EXPECT_EQ(pose->stamp.body.name, "sensor");
  EXPECT_EQ(pose->stamp.sequence, 52u);
  EXPECT_FALSE(pose->estimate.Position());
  EXPECT_NEAR((*pose->estimate.Covariance().angle)[1][1], 9.0, 1e-10);
  msg.orientation_covariance = {};
  const auto unknown = ReadImuOrientation(msg, stamp, reference);
  ASSERT_TRUE(unknown);
  EXPECT_FALSE(unknown->estimate.Covariance().angle);
  msg.orientation_covariance[0] = -1;
  EXPECT_FALSE(ReadImuOrientation(msg, stamp, reference));
  msg.orientation_covariance[0] = 0;
  msg.orientation.x = std::numeric_limits<double>::quiet_NaN();
  EXPECT_FALSE(ReadImuOrientation(msg, stamp, reference));
}

TEST(TestRos2Observation, InvalidCovarianceLeavesTheOrientationAvailable)
{
  sensor_msgs::msg::Imu msg;
  msg.header.frame_id = "sensor";
  msg.orientation.w = 1;
  msg.orientation_covariance = {1, 2, 0, 2, 1, 0, 0, 0, 1};
  auto pose = ReadImuOrientation(msg, {}, {"gravity"});
  ASSERT_TRUE(pose);
  EXPECT_FALSE(pose->estimate.Covariance().angle);
  EXPECT_FALSE(ReadImuCovariance({1, -0.8, -0.8, -0.8, 1, -0.8, -0.8, -0.8, 1}));
  EXPECT_TRUE(ReadImuCovariance({1, 1, 0, 1, 1, 0, 0, 0, 0}));
}

TEST(TestRos2Observation, PublishesOnlyAssociatedPhysicalMeasurements)
{
  const SPATIAL::FrameId sensor{"sensor", 7};
  const SPATIAL::SampleStamp stamp{7, 20, {}, {}, 5};
  const SPATIAL::ImuSample raw{sensor, stamp, SPATIAL::PoseVector{1, 2, 3}, {}};
  const auto q = SPATIAL::Quaternion{0.4, 0.1, 0.5, 0.76}.Normalized();
  SPATIAL::PoseSample pose{*SPATIAL::PoseEstimate::Create({}, q),
                           {stamp, {"gravity", 7}, sensor, 2}};
  auto msg = ControllerImuMessage(raw, pose);
  EXPECT_EQ(msg.angular_velocity.x, -3);
  EXPECT_EQ(msg.angular_velocity.y, -1);
  EXPECT_EQ(msg.angular_velocity.z, 2);
  EXPECT_EQ(msg.linear_acceleration_covariance[0], -1);
  EXPECT_EQ(msg.orientation_covariance[0], 0);
  msg.header.frame_id = "ros/sensor";
  const auto read = ReadImuMeasurements(msg, stamp);
  ASSERT_TRUE(read.angularRate);
  EXPECT_FALSE(read.specificForce);
  auto returned = ReadImuOrientation(msg, stamp, {"ros-gravity", 7});
  ASSERT_TRUE(returned);
  EXPECT_TRUE(q->SameRotation(CONTROLLER_TO_ROS.Inverse() * *returned->estimate.Orientation() *
                              CONTROLLER_TO_ROS));

  msg.angular_velocity.x = std::numeric_limits<double>::infinity();
  EXPECT_FALSE(ReadImuMeasurements(msg, stamp).angularRate);
  msg.linear_acceleration_covariance[0] = 0;
  ASSERT_TRUE(ReadImuMeasurements(msg, stamp).specificForce);
  pose.stamp.sequence--;
  EXPECT_EQ(ControllerImuMessage(raw, pose).orientation_covariance[0], -1);
  EXPECT_EQ(ControllerImuMessage(raw, {}).orientation_covariance[0], -1);
}
