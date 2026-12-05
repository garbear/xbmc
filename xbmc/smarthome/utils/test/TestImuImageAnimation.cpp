/*
 *  Copyright (C) 2026 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#include "smarthome/guicontrols/ImuImageAnimation.h"

#include <cmath>
#include <limits>
#include <numbers>
#include <numeric>

#include <gtest/gtest.h>

using namespace KODI::SMART_HOME;

namespace
{
using Quaternion = CImuImageAnimation::Quaternion;

Quaternion Yaw(double degrees)
{
  const double halfAngle = degrees * std::numbers::pi / 360.0;
  return {0.0, 0.0, std::sin(halfAngle), std::cos(halfAngle)};
}

// Compose world heading about Z with body pitch about Y
Quaternion Pose(double heading, double tilt)
{
  const double yaw = heading * std::numbers::pi / 360.0;
  const double pitch = tilt * std::numbers::pi / 360.0;
  return {-std::sin(yaw) * std::sin(pitch), std::cos(yaw) * std::sin(pitch),
          std::sin(yaw) * std::cos(pitch), std::cos(yaw) * std::cos(pitch)};
}

double Agreement(const Quaternion& first, const Quaternion& second)
{
  return std::abs(std::inner_product(first.begin(), first.end(), second.begin(), 0.0));
}

TEST(TestImuImageAnimation, SustainedStationaryStreamMakesOneTurnAndSettles)
{
  CImuImageAnimation animation;
  const Quaternion pose{std::sqrt(0.5), 0.0, 0.0, std::sqrt(0.5)};
  animation.Update(0, pose);
  animation.Update(1900, pose);
  EXPECT_NEAR(Agreement(animation.Orientation(), pose), 1.0, 1e-8);
  for (unsigned int ms = 2000; ms <= 4000; ms += 16)
    animation.Update(ms, pose);

  // Halfway through the roll the image faces away from its level pose
  EXPECT_LT(Agreement(animation.Orientation(), CImuImageAnimation::LEVEL), 0.02);
  animation.Update(6100, pose);
  EXPECT_EQ(animation.Orientation(), CImuImageAnimation::LEVEL);
  EXPECT_FALSE(animation.Update(10100, pose));
  EXPECT_EQ(animation.Orientation(), CImuImageAnimation::LEVEL);
}

TEST(TestImuImageAnimation, JitterAndQuaternionSignDoNotRestartReturn)
{
  CImuImageAnimation animation;
  for (unsigned int ms = 0; ms < 7000; ms += 20)
  {
    Quaternion noisy = Yaw(30.0 + 0.15 * std::cos(ms));
    if (ms % 40 == 0)
      for (double& component : noisy)
        component = -component;
    animation.Update(ms, noisy);
  }
  EXPECT_EQ(animation.Orientation(), CImuImageAnimation::LEVEL);
}

TEST(TestImuImageAnimation, LossOfDataUsesElapsedTimeAcrossTimerWrap)
{
  CImuImageAnimation animation;
  const unsigned int start = std::numeric_limits<unsigned int>::max() - 1500;
  const auto pose = Yaw(45.0);
  animation.Update(start, pose);
  animation.Update(start + 300, pose);
  animation.Update(start + 1700, std::nullopt);
  EXPECT_NEAR(Agreement(animation.Orientation(), pose), 1.0, 1e-8);
  animation.Update(start + 4000, std::nullopt);
  EXPECT_LT(Agreement(animation.Orientation(), pose), 0.02);
  animation.Update(start + 6000, std::nullopt);
  EXPECT_EQ(animation.Orientation(), CImuImageAnimation::LEVEL);
}

TEST(TestImuImageAnimation, MotionInterruptsTurnAndRejoinsLivePose)
{
  CImuImageAnimation animation;
  const auto start = Pose(-50.0, 40.0);
  animation.Update(0, start);
  animation.Update(300, start);
  animation.Update(3500, start);
  const auto duringTurn = animation.Orientation();
  const auto moved = Yaw(40.0);
  animation.Update(3501, moved);
  EXPECT_NEAR(Agreement(animation.Orientation(), duringTurn), 1.0, 1e-8);
  animation.Update(3600, moved);
  EXPECT_LT(Agreement(animation.Orientation(), duringTurn), 0.999);
  animation.Update(3800, moved);
  EXPECT_NEAR(Agreement(animation.Orientation(), moved), 1.0, 1e-8);
}

TEST(TestImuImageAnimation, BriefDisconnectRejoinsFromTheLastDrawnPose)
{
  CImuImageAnimation animation;
  const auto pose = Yaw(40.0);
  const auto moved = Yaw(-120.0);
  animation.Update(0, pose);
  animation.Update(300, pose);
  animation.Update(1300, std::nullopt);
  animation.Update(1500, moved);
  EXPECT_NEAR(Agreement(animation.Orientation(), pose), 1.0, 1e-8);
  animation.Update(1800, moved);
  EXPECT_NEAR(Agreement(animation.Orientation(), moved), 1.0, 1e-8);
}

TEST(TestImuImageAnimation, ReconnectionPicksUpSmoothlyFromRest)
{
  CImuImageAnimation animation;
  const auto pose = Yaw(100.0);
  animation.Update(0, pose);
  animation.Update(300, pose);
  animation.Update(12000, std::nullopt);
  EXPECT_EQ(animation.Orientation(), CImuImageAnimation::LEVEL);
  animation.Update(15000, pose);
  EXPECT_EQ(animation.Orientation(), CImuImageAnimation::LEVEL);
  animation.Update(15300, pose);
  EXPECT_NEAR(Agreement(animation.Orientation(), pose), 1.0, 1e-8);
}

TEST(TestImuImageAnimation, QuietFlatHandBecomesNeutralAtAnyHeading)
{
  for (const double heading : {-143.0, 0.0, 97.0, 180.0})
  {
    CImuImageAnimation animation;
    const auto pose = Pose(heading, 10.0);
    animation.Update(0, pose);
    animation.Update(300, pose);
    animation.Update(600, pose);
    EXPECT_NEAR(Agreement(animation.Orientation(), pose), 1.0, 1e-8);
    animation.Update(1050, pose);
    EXPECT_GT(Agreement(animation.Orientation(), CImuImageAnimation::LEVEL),
              Agreement(pose, CImuImageAnimation::LEVEL));
    animation.Update(1700, pose);
    EXPECT_EQ(animation.Orientation(), CImuImageAnimation::LEVEL);
    EXPECT_FALSE(animation.Update(3000, pose));
  }
}

TEST(TestImuImageAnimation, TracksSubsequentSmallTurnAndTiltFromNewNeutral)
{
  CImuImageAnimation animation;
  const auto pose = Pose(120.0, 9.0);
  for (unsigned int ms = 0; ms <= 2000; ms += 20)
    animation.Update(ms, pose);
  animation.Update(2050, Pose(125.0, 13.0));
  EXPECT_EQ(animation.Orientation(), CImuImageAnimation::LEVEL);
  animation.Update(2350, Pose(125.0, 13.0));
  const auto delta = animation.Orientation();
  // The heading advances five degrees and tilt another four degrees. Only
  // that small change should appear, even though the raw heading is 125°.
  EXPECT_LT(Agreement(delta, CImuImageAnimation::LEVEL), 0.999);
  EXPECT_GT(Agreement(delta, Pose(5.0, 4.0)), 0.9999);
}

TEST(TestImuImageAnimation, FlatMotionRemainsLive)
{
  CImuImageAnimation animation;
  for (unsigned int ms = 0; ms <= 3000; ms += 20)
  {
    const Quaternion moving = Yaw(40.0 + 0.025 * ms);
    animation.Update(ms, moving);
    if (ms >= 300)
    {
      EXPECT_NEAR(Agreement(animation.Orientation(), moving), 1.0, 1e-8);
    }
  }
}

TEST(TestImuImageAnimation, TabletopTurnStaysOnGravityAxisAfterTrimmingGripTilt)
{
  CImuImageAnimation animation;
  const Quaternion grip = Pose(113.0, 12.0);
  for (unsigned int ms = 0; ms <= 2000; ms += 20)
    animation.Update(ms, grip);

  // Rotate around world up while keeping the same pitch relative to gravity
  for (unsigned int step = 1; step <= 60; ++step)
  {
    const double turn = 2.0 * step;
    animation.Update(2000 + step * 20, Pose(113.0 + turn, 12.0));
    if (step >= 15)
    {
      EXPECT_NEAR(Agreement(animation.Orientation(), Yaw(turn)), 1.0, 1e-8);
    }
  }
}

TEST(TestImuImageAnimation, FlatDetectionHasHysteresisAndRequiresFaceUp)
{
  for (const double tilt : {18.0, 24.0, 170.0, 180.0})
  {
    CImuImageAnimation animation;
    const Quaternion pose = Pose(50.0, tilt);
    for (unsigned int ms = 0; ms <= 1800; ms += 20)
      animation.Update(ms, pose);
    EXPECT_NEAR(Agreement(animation.Orientation(), pose), 1.0, 1e-8);
  }

  CImuImageAnimation animation;
  animation.Update(0, Pose(90, 14));
  for (unsigned int ms = 20; ms <= 2000; ms += 20)
    animation.Update(ms, Pose(90, 17.0 + 0.12 * std::sin(ms)));
  EXPECT_EQ(animation.Orientation(), CImuImageAnimation::LEVEL);
}

TEST(TestImuImageAnimation, MovingDuringFlatReturnKeepsPartialRecenter)
{
  CImuImageAnimation animation;
  const Quaternion pose = Yaw(100.0);
  animation.Update(0, pose);
  animation.Update(300, pose);
  animation.Update(1080, pose);
  const auto partway = animation.Orientation();
  EXPECT_LT(Agreement(partway, pose), 0.99);
  EXPECT_LT(Agreement(partway, CImuImageAnimation::LEVEL), 0.99);
  const Quaternion moved = Yaw(106.0);
  animation.Update(1081, moved);
  EXPECT_NEAR(Agreement(animation.Orientation(), partway), 1.0, 1e-8);
  animation.Update(1350, moved);
  // The interrupted return keeps its progress; movement adds six degrees
  EXPECT_NEAR(Agreement(animation.Orientation(), partway), std::cos(3.0 * std::numbers::pi / 180.0),
              1e-8);
}

TEST(TestImuImageAnimation, LossDuringFlatReturnFinishesWithoutJump)
{
  CImuImageAnimation animation;
  const auto pose = Pose(-100, 8);
  animation.Update(0, pose);
  animation.Update(300, pose);
  animation.Update(900, pose);
  const auto partway = animation.Orientation();
  animation.Update(901, std::nullopt);
  EXPECT_GT(Agreement(animation.Orientation(), partway), 0.999);
  animation.Update(1700, std::nullopt);
  EXPECT_EQ(animation.Orientation(), CImuImageAnimation::LEVEL);
}
} // namespace

TEST(TestImuImageAnimation, IdleSpinTracksRelativeToTheRestingGrip)
{
  CImuImageAnimation animation;
  constexpr unsigned int period = 7000;
  const auto grip = Yaw(80);
  animation.Update(1000, grip, period);
  animation.Update(2750, grip, period);
  EXPECT_NEAR(Agreement(animation.Orientation(), Yaw(-90)), 1.0, 1e-8);

  // A small movement from a turned controller starts near the flat pose.
  animation.Update(2760, Yaw(85), period);
  animation.Update(3010, Yaw(85), period);
  EXPECT_NEAR(Agreement(animation.Orientation(), Yaw(5)), 1.0, 1e-8);
  animation.Update(3050, Yaw(120), period);
  EXPECT_NEAR(Agreement(animation.Orientation(), Yaw(40)), 1.0, 1e-8);

  animation.Update(5050, Yaw(120), period);
  animation.Update(5950, Yaw(120), period);
  animation.Update(5960, Yaw(120), period);
  animation.Update(7710, Yaw(120), period);
  EXPECT_NEAR(Agreement(animation.Orientation(), Yaw(-90)), 1.0, 1e-8);
}

TEST(TestImuImageAnimation, LostControllerResumesIdleSpin)
{
  CImuImageAnimation animation;
  constexpr unsigned int period = 7000;
  animation.Update(0, std::nullopt, period);
  animation.Update(1750, std::nullopt, period);
  EXPECT_NEAR(Agreement(animation.Orientation(), Yaw(-90)), 1.0, 1e-8);
  animation.Update(1800, Yaw(70), period);
  animation.Update(1810, Yaw(100), period);
  animation.Update(2060, Yaw(100), period);
  EXPECT_NEAR(Agreement(animation.Orientation(), Yaw(30)), 1.0, 1e-8);
  animation.Update(2200, std::nullopt, period);
  animation.Update(3100, std::nullopt, period);
  animation.Update(3110, std::nullopt, period);
  animation.Update(4860, std::nullopt, period);
  EXPECT_NEAR(Agreement(animation.Orientation(), Yaw(-90)), 1.0, 1e-8);
}
