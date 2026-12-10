/*
 *  Copyright (C) 2026 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#include "spatial/ImuAttitudeEstimator.h"

#include <cmath>
#include <limits>

#include <gtest/gtest.h>

using namespace KODI::SPATIAL;
using namespace std::chrono_literals;

TEST(TestImuAttitudeEstimator, AcquisitionClockDrivesTiltAndHeadingAcrossBatches)
{
  const FrameId sensor{"tripod-imu", 7};
  const FrameId body{"tripod-head", 7};
  const ImuBiasParameters bias{0.1, 0.001, 0.002, 0.001, 0.01, 0.05};
  CImuAttitudeEstimator streamed(sensor, body, {"level", 7}, bias);
  CImuAttitudeEstimator batched = streamed;
  ImuSample sample{sensor,
                   {7, 0, AcquisitionTime{"hardware", 1, 0ms}, {}},
                   PoseVector{0, 1, 0},
                   PoseVector{0, 9.80665, 0}};
  for (int i = 0; i <= 100; ++i)
  {
    sample.stamp.sequence = i;
    sample.stamp.acquired->ticks = i * 10ms;
    sample.stamp.received = std::chrono::steady_clock::time_point{} + i * 10ms;
    streamed.Update(sample, {});
    sample.stamp.received += (9 - i % 10) * 10ms;
    batched.Update(sample, {});
  }
  const auto observation = batched.GetPose().value();
  EXPECT_EQ(observation.pose.stamp.body, body);
  EXPECT_EQ(observation.pose.stamp.acquired->ticks, 1s);
  EXPECT_EQ(observation.pose.stamp.received, sample.stamp.received);
  const Quaternion turn{0, std::sin(0.5), 0, std::cos(0.5)};
  EXPECT_TRUE(observation.pose.estimate.Orientation()->SameRotation(turn));
  EXPECT_TRUE(streamed.GetPose()->pose.estimate.Orientation()->SameRotation(turn));

  ++sample.stamp.sequence;
  sample.stamp.received += 10ms;
  sample.angularRate.reset();
  batched.Update(sample, {}); // Duplicate acquisition time, later delivery
  EXPECT_EQ(batched.GetPose()->pose.stamp.received, observation.pose.stamp.received);
  sample.stamp.acquired->ticks += 10ms;
  batched.Update(sample, {});
  EXPECT_FALSE(batched.GetPose());
  sample.angularRate = PoseVector{};
  ++sample.stamp.sequence;
  sample.stamp.acquired->ticks += 10ms;
  batched.Update(sample, {});
  const auto recovered = batched.GetPose().value();
  EXPECT_TRUE(recovered.pose.estimate.Orientation()->SameRotation({}));
  EXPECT_FALSE(recovered.pose.stamp.SameStream(observation.pose.stamp));
  EXPECT_EQ(recovered.pose.stamp.continuity, observation.pose.stamp.continuity);

  const auto oldSegment = sample;
  ++sample.stamp.continuity;
  sample.stamp.acquired->epoch++;
  sample.stamp.acquired->ticks = 0ms;
  batched.Update(sample, {});
  const auto restarted = batched.GetPose().value();
  EXPECT_FALSE(restarted.pose.stamp.SameStream(recovered.pose.stamp));
  batched.Update(oldSegment, {});
  EXPECT_EQ(batched.GetPose()->pose.stamp.continuity, restarted.pose.stamp.continuity);
  sample.sensor = {"another-sensor"};
  ++sample.stamp.sequence;
  sample.stamp.acquired->ticks += 10ms;
  batched.Update(sample, {});
  EXPECT_EQ(batched.GetPose()->pose.stamp.sequence, restarted.pose.stamp.sequence);

  sample.sensor = sensor;
  sample.angularRate = PoseVector{0, std::numeric_limits<double>::quiet_NaN(), 0};
  batched.Update(sample, {});
  EXPECT_FALSE(batched.GetPose());
}
