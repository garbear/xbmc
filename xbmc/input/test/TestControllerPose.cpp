/*
 *  Copyright (C) 2026 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#include "input/spatial/ControllerMotionBuffer.h"
#include "input/spatial/ControllerPose.h"
#include "input/spatial/MotionSample.h"
#include "spatial/Gravity.h"
#include "utils/math/Quaternion.h"

#include <chrono>
#include <cmath>
#include <limits>
#include <numbers>

#include <gtest/gtest.h>

using namespace KODI::INPUT;
using namespace KODI::JOYSTICK;
using KODI::UTILS::Quaternion;
using namespace std::chrono_literals;

namespace
{
constexpr float GRAVITY = KODI::SPATIAL::GRAVITY;
constexpr float RAD = std::numbers::pi_v<float> / 180;
constexpr MotionState LEVEL{{0, GRAVITY, 0}, {}};

MotionSample Frame(int frame, const MotionState& state)
{
  using Frames = std::chrono::duration<int, std::ratio<1, 60>>;
  return {state,
          CControllerPose::Clock::time_point{} +
              std::chrono::duration_cast<CControllerPose::Clock::duration>(Frames(frame)),
          true};
}

double Heading(const CControllerPose& pose)
{
  const auto q = pose.GetPose()->pose.estimate.Orientation().value();
  return 2.0 * std::atan2(q.y, q.w) / static_cast<double>(RAD);
}
} // namespace

TEST(TestControllerPose, InitializesTiltAndIntegratesInTheMountedBodyFrame)
{
  const Quaternion mounting{0.5, -0.5, 0.5, 0.5};
  CControllerPose pose{1, mounting};
  pose.Update(Frame(-1, {{0, 2 * GRAVITY, 0}, {}}));
  EXPECT_FALSE(pose.GetPose());

  // Sensor -Z points along body +Y and sensor +X along body +Z.
  // Pitch the body up 45 degrees and turn 90 degrees around gravity.
  const float g = GRAVITY * std::sqrt(0.5f);
  const float rate = 90 * RAD * std::sqrt(0.5f);
  const MotionState motion{{-g, 0, -g}, {-rate, 0, -rate}};
  for (int i = 0; i <= 60; ++i)
    pose.Update(Frame(i, motion));

  const double halfTilt = std::numbers::pi / 8.0;
  const double half = std::sqrt(0.5);
  const Quaternion expected{half * std::sin(halfTilt), half * std::cos(halfTilt),
                            -half * std::sin(halfTilt), half * std::cos(halfTilt)};
  ASSERT_TRUE(pose.GetPose());
  EXPECT_TRUE(pose.GetPose()->pose.estimate.Orientation().value().SameRotation(expected));
  const auto sensorPose = pose.GetSensorPose();
  ASSERT_TRUE(sensorPose);
  EXPECT_EQ(sensorPose->stamp.body.name, "controller-imu");
  EXPECT_EQ(sensorPose->stamp.received, pose.GetPose()->pose.stamp.received);
  EXPECT_TRUE(sensorPose->estimate.Orientation()->SameRotation(expected * mounting));
  EXPECT_FALSE(sensorPose->estimate.Position());

  const auto [x, y, z, w] = pose.GetPose()->pose.estimate.Orientation().value();
  EXPECT_NEAR(x * x + y * y + z * z + w * w, 1.0, 1e-12);
}

TEST(TestControllerPose, GravityCorrectsTiltWithoutErasingHeading)
{
  CControllerPose pose{1};
  pose.Update(Frame(0, LEVEL));
  for (int i = 1; i <= 30; ++i)
    pose.Update(Frame(i, {{0, 2 * GRAVITY, 0}, {0, 180 * RAD, 0}}));
  for (int i = 31; i <= 60; ++i)
    pose.Update(Frame(i, {{}, {60 * RAD, 0, 0}}));

  pose.Update(Frame(61, LEVEL));
  ASSERT_TRUE(pose.GetPose());
  EXPECT_GT(pose.GetPose()->pose.estimate.Orientation().value().x, 0.1);
  for (int i = 62; i <= 600; ++i)
    pose.Update(Frame(i, LEVEL));
  const double half = std::sqrt(0.5);
  EXPECT_TRUE(
      pose.GetPose()->pose.estimate.Orientation().value().SameRotation({0.0, half, 0.0, half}));
}

TEST(TestControllerPose, BiasCalibrationCarriesThroughTurns)
{
  CControllerPose pose{1};
  constexpr float bias = 0.12f * RAD;
  pose.SetCalibration(
      MotionCalibration{{}, {0.0, static_cast<double>(bias), 0.0}, 0.0, 0.0});
  for (int i = 0; i <= 3600; ++i)
  {
    const float noise = (i % 2 ? -0.06f : 0.06f) * RAD;
    pose.Update(Frame(i, {LEVEL.accelerometer, {0, bias + noise, 0}}));
  }
  const double atRest = Heading(pose);
  EXPECT_NEAR(atRest, 0.0, 0.5);
  for (int i = 3601; i <= 3720; ++i)
    pose.Update(Frame(i, {LEVEL.accelerometer, {0, bias + 45 * RAD, 0}}));
  EXPECT_NEAR(Heading(pose), atRest + 90.0, 0.03);
  for (int i = 3721; i <= 7320; ++i)
    pose.Update(Frame(i, {LEVEL.accelerometer, {0, bias + 0.12f * RAD, 0}}));
  EXPECT_NEAR(Heading(pose), atRest + 97.2, 0.05);
}

TEST(TestControllerPose, SlowInitialPanAndChangingMeasurementsCannotCalibrate)
{
  CControllerPose turn{1}, sliding{2}, shaking{3};
  for (int i = 0; i <= 1200; ++i)
  {
    const float sign = i % 2 ? -1 : 1;
    turn.Update(Frame(i, {LEVEL.accelerometer, {0, 0.3f * RAD, 0}}));
    sliding.Update(Frame(i, {{0, GRAVITY + sign * 0.24f, 0}, {0, 0.12f * RAD, 0}}));
    shaking.Update(Frame(i, {LEVEL.accelerometer, {0, (0.12f + sign * 0.28f) * RAD, 0}}));
  }
  EXPECT_NEAR(Heading(turn), 6.0, 0.02);
  EXPECT_NEAR(Heading(sliding), 2.4, 0.02);
  EXPECT_NEAR(Heading(shaking), 2.4, 0.02);
  EXPECT_FALSE(turn.GetPose()->lowMotion);
}

TEST(TestControllerPose, InvalidGyroAndGapsStartANewReference)
{
  constexpr float nan = std::numeric_limits<float>::quiet_NaN();
  CControllerPose pose{1};
  const MotionState bias{LEVEL.accelerometer, {0, 0.12f * RAD, 0}};
  for (int i = 0; i <= 600; ++i)
    pose.Update(Frame(i, bias));
  const auto beforeInvalid = pose.GetPose()->pose.stamp;
  pose.Update(Frame(601, {LEVEL.accelerometer, {0, nan, 0}}));
  EXPECT_FALSE(pose.GetPose());
  pose.Update(Frame(600, LEVEL));
  pose.Update(Frame(601, LEVEL));
  EXPECT_FALSE(pose.GetPose());
  for (int i = 602; i <= 662; ++i)
    pose.Update(Frame(i, bias));
  EXPECT_FALSE(pose.GetPose()->pose.stamp.SameStream(beforeInvalid));
  EXPECT_NEAR(Heading(pose), 0.12, 0.002);
  const MotionSample turn = Frame(677, {{nan, 0, 0}, {0, 180 * RAD, 0}});
  pose.Update(turn);
  pose.Update(turn);
  pose.Update(Frame(676, LEVEL));
  EXPECT_NEAR(Heading(pose), 45.12, 0.002);
  EXPECT_EQ(pose.GetPose()->pose.stamp.received, turn.time);
  const auto beforeGap = pose.GetPose()->pose.stamp;
  pose.Update(Frame(720, {}));
  EXPECT_FALSE(pose.GetPose());
  pose.Update(Frame(721, LEVEL));
  ASSERT_TRUE(pose.GetPose());
  EXPECT_FALSE(pose.GetPose()->pose.stamp.SameStream(beforeGap));
  EXPECT_TRUE(pose.GetPose()->pose.estimate.Orientation().value().SameRotation({}));
}

TEST(TestControllerPose, CallbackOverflowStartsANewReference)
{
  CControllerMotionBuffer queue;
  CControllerPose pose{1};
  pose.Update(Frame(0, LEVEL));
  const auto initial = pose.GetPose()->pose.stamp;
  for (int i = 1; i < 320; ++i)
  {
    MotionSample report{LEVEL, initial.received + std::chrono::microseconds(100 * i), true};
    queue.Push(report);
    queue.Push(report);
  }
  const auto batch = queue.Take();
  ASSERT_FALSE(batch.empty());
  EXPECT_LE(batch.size(), 256u);
  EXPECT_TRUE(batch.front().discontinuity);
  for (const auto& sample : batch)
    pose.Update(sample);
  EXPECT_NE(pose.GetPose()->pose.stamp.reference, initial.reference);
  EXPECT_TRUE(queue.Take().empty());
  EXPECT_EQ(pose.GetPose()->pose.stamp.received, initial.received + 31900us);
}
