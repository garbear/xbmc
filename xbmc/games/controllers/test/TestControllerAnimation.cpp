/*
 *  Copyright (C) 2026 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#include "games/controllers/spatial/ControllerAnimation.h"
#include "games/controllers/spatial/ControllerOrientation.h"
#include "guilib/GUIImageTransform.h"
#include "input/spatial/ControllerPose.h"
#include "spatial/Gravity.h"

#include <chrono>
#include <cmath>
#include <numbers>

#include <gtest/gtest.h>

using namespace KODI;
using namespace std::chrono_literals;

TEST(TestControllerAnimation, ReturnsHeadingWhilePreservingTiltAndPhysicalPose)
{
  constexpr float tilt = std::numbers::pi_v<float> / 4;
  const float c = std::cos(tilt);
  const float s = std::sin(tilt);
  constexpr float turnRate = std::numbers::pi_v<float> / 2;
  JOYSTICK::MotionSample sample{{{0, 9.80665f * c, -9.80665f * s}, {}}, {}, true};
  JOYSTICK::CControllerPose pose{1};
  GAME::CControllerAnimation icon;
  auto advance = [&](int count)
  {
    for (int i = 0; i < count; ++i, sample.time += 10ms)
    {
      pose.Update(sample);
      const auto observation = pose.GetPose().value();
      icon.Update(observation);
    }
  };
  auto expected = [](double yawDegrees)
  {
    const double yaw = yawDegrees * std::numbers::pi / 360.0;
    constexpr double halfTilt = std::numbers::pi / 8.0;
    return UTILS::Quaternion{std::cos(yaw) * std::sin(halfTilt), std::sin(yaw) * std::cos(halfTilt),
                             -std::sin(yaw) * std::sin(halfTilt),
                             std::cos(yaw) * std::cos(halfTilt)};
  };

  auto expectIcon = [&](double yawDegrees)
  { EXPECT_TRUE(icon.GetRotation(sample.time).SameRotation(expected(yawDegrees))); };

  advance(1);
  expectIcon(0.0);
  sample.state.gyroscope = {0, turnRate * c, -turnRate * s};
  advance(100);
  expectIcon(90.0);
  sample.state.gyroscope = {};
  advance(150);
  expectIcon(66.0);
  EXPECT_TRUE(pose.GetPose()->pose.estimate.Orientation()->SameRotation(expected(90.0)));

  sample.state.gyroscope = {0, turnRate * c, -turnRate * s};
  advance(10);
  expectIcon(75.0);
  sample.state.gyroscope = {};
  advance(1000);
  expectIcon(0.0);
  EXPECT_TRUE(pose.GetPose()->pose.estimate.Orientation()->SameRotation(expected(99.0)));
}

TEST(TestControllerAnimation, NoisyPadRecentersWithSharedCalibration)
{
  JOYSTICK::CControllerPose pose{1};
  pose.SetCalibration(
      JOYSTICK::MotionCalibration{{}, {-0.00716, -0.00268, 0.01553}, 0.035, 0.0016});
  GAME::CControllerAnimation icon;
  JOYSTICK::MotionSample sample{{{0, static_cast<float>(SPATIAL::GRAVITY), 0}, {}}, {}, true};
  auto advance = [&](int frames, float yawRate)
  {
    for (int i = 0; i < frames; ++i)
    {
      sample.time += 4ms;
      const float noise = i % 2 ? -0.0063f : 0.0063f;
      sample.state.gyroscope = {0.0202f + noise, -0.0140f + yawRate, 0.0018f};
      pose.Update(sample);
      const auto observation = pose.GetPose().value();
      icon.Update(observation);
    }
    const auto q = icon.GetRotation(sample.time);
    return 2.0 * std::atan2(q.y, q.w) * 180.0 / std::numbers::pi;
  };

  EXPECT_NEAR(advance(2500, 0.0f), 0.0, 0.1);
  EXPECT_NEAR(advance(2500, std::numbers::pi_v<float> / 180), 10.0, 0.2);
  EXPECT_NEAR(advance(2500, 0.0f), 0.0, 0.1);
  EXPECT_NEAR(advance(500, std::numbers::pi_v<float> / 4), 90.0, 0.2);
  EXPECT_NEAR(advance(2500, 0.0f), 0.0, 0.1);
  EXPECT_NEAR(advance(7500, 0.0f), 0.0, 0.1);
}

TEST(TestControllerAnimation, LossAndReacquisitionClearThePresentationOffset)
{
  GAME::CControllerAnimation icon;
  const double half = std::sqrt(0.5);
  SPATIAL::PoseSample pose{
      *SPATIAL::PoseEstimate::Create({}, UTILS::Quaternion{0.0, half, 0.0, half}), {}};
  pose.stamp.reference = {"gravity"};
  pose.stamp.body = {"pad"};
  for (int i = 0; i <= 50; ++i)
  {
    ++pose.stamp.sequence;
    pose.stamp.received += 100ms;
    icon.Update({pose, true});
  }
  EXPECT_TRUE(icon.GetRotation(pose.stamp.received).SameRotation({}));
  ++pose.stamp.reference.generation;
  ++pose.stamp.sequence;
  pose.stamp.received += 1ms;
  icon.Update({pose, true});
  EXPECT_TRUE(icon.GetRotation(pose.stamp.received).SameRotation({0.0, half, 0.0, half}));
  EXPECT_TRUE(icon.GetRotation(pose.stamp.received + 251ms).SameRotation({}));
  icon.Update({{{}, pose.stamp}, false});
  EXPECT_TRUE(icon.GetRotation(pose.stamp.received).SameRotation({}));
}

TEST(TestControllerAnimation, OverheadViewRotatesAboutImageCenterInPhysicalPixels)
{
  const CPoint center{1670, 562.5f};
  const double half = std::sqrt(0.5);
  auto project = [&](UTILS::Quaternion body, float dx, float dy)
  {
    GAME::CControllerAnimation icon;
    icon.Update({{*SPATIAL::PoseEstimate::Create({}, body), {}}, false});
    const auto rotation = GAME::ControllerIconRotationInView(icon.GetRotation({}),
                                                             GAME::ControllerOrientation::OVERHEAD);
    const auto transform = GUILIB::ImageRotation(rotation, center, 1.5f, 2.0f);
    std::array<float, 3> point{center.x + dx, center.y + dy, 0};
    transform.TransformPosition(point[0], point[1], point[2]);
    return point;
  };
  EXPECT_EQ(project({}, 45, -15), (std::array<float, 3>{center.x + 45, center.y - 15, 0}));
  EXPECT_EQ(project({0.5, 0.5, 0.5, 0.5}, 0, 0), (std::array<float, 3>{center.x, center.y, 0}));

  // A yaw lifts the right edge toward the top of the screen. Pitch and roll produce depth.
  const auto yaw = project({0.0, half, 0.0, half}, 40, 0);
  EXPECT_NEAR(yaw[0], center.x, 0.001f);
  EXPECT_NEAR(yaw[1], center.y - 60, 0.001f);
  EXPECT_NEAR(yaw[2], 0.0, 0.001f);
  EXPECT_NEAR(project({half, 0.0, 0.0, half}, 0, -40)[2], -80.0, 0.001f);
  EXPECT_NEAR(project({0.0, 0.0, half, half}, 40, 0)[2], -120.0, 0.001f);
}

TEST(TestControllerAnimation, LevelQuarterTurnSpinsAboutTheScreenVertical)
{
  JOYSTICK::MotionSample sample{
      {{0, static_cast<float>(SPATIAL::GRAVITY), 0}, {0, std::numbers::pi_v<float> / 2, 0}},
      {},
      true};
  JOYSTICK::CControllerPose pose{1};
  GAME::CControllerAnimation icon;
  for (int i = 0; i <= 100; ++i)
  {
    sample.time = std::chrono::steady_clock::time_point{} + i * 10ms;
    pose.Update(sample);
    const auto observation = pose.GetPose().value();
    icon.Update(observation);
  }

  const CPoint center{100, 50};
  const auto rotation = GAME::ControllerIconRotationInView(icon.GetRotation(sample.time));
  const auto transform = GUILIB::ImageRotation(rotation, center, 1.0f);
  std::array<float, 3> top{center.x, center.y - 10, 0};
  std::array<float, 3> right{center.x + 20, center.y, 0};
  transform.TransformPosition(top[0], top[1], top[2]);
  transform.TransformPosition(right[0], right[1], right[2]);

  EXPECT_EQ(top, (std::array<float, 3>{center.x, center.y - 10, 0}));
  EXPECT_NEAR(right[0], center.x, 1e-4f);
  EXPECT_NEAR(right[1], center.y, 1e-4f);
  EXPECT_NEAR(right[2], 20.0, 1e-4f);
}

TEST(TestControllerAnimation, PhysicalPoseIsFreshOnlyAtItsOwnReceiptTime)
{
  using Clock = std::chrono::steady_clock;
  const auto received = Clock::now();
  const UTILS::Quaternion rotation{0.5, 0.5, 0.5, 0.5};
  const SPATIAL::PoseSample sample{*SPATIAL::PoseEstimate::Create({}, rotation),
                                   {{17, 1, {}, received}, {"session"}, {"sensor"}}};
  for (const auto now : {received, received + 250ms})
    EXPECT_TRUE(GAME::CControllerAnimation::PhysicalRotation(sample, now).SameRotation(rotation));
  for (const auto now : {received - 1ms, received + 251ms})
    EXPECT_TRUE(GAME::CControllerAnimation::PhysicalRotation(sample, now).SameRotation({}));
}
