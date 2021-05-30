/*
 *  Copyright (C) 2026 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#include "smarthome/utils/ImuOrientation.h"
#include "smarthome/utils/QuaternionEuler.h"

#include <cmath>
#include <limits>
#include <numbers>

#include <gtest/gtest.h>

using namespace KODI::SMART_HOME;

namespace
{
constexpr double GRAVITY{9.80665};
constexpr std::array<double, 3> LEVEL{0, 0, GRAVITY};
constexpr std::array<double, 3> ZERO{};

void ExpectAttitude(const std::optional<CImuOrientation::Quaternion>& q,
                    double roll,
                    double pitch,
                    double yaw,
                    double tolerance = 1e-4)
{
  ASSERT_TRUE(q);
  const auto& [x, y, z, w] = *q;
  EXPECT_NEAR(x * x + y * y + z * z + w * w, 1.0, 1e-10);
  AttitudeDegrees angles;
  ASSERT_TRUE(QuaternionToAttitudeDegrees(x, y, z, w, angles));
  EXPECT_NEAR(angles.roll, roll, tolerance);
  EXPECT_NEAR(angles.pitch, pitch, tolerance);
  EXPECT_NEAR(std::remainder(static_cast<double>(angles.yaw) - yaw, 360.0), 0.0, tolerance);
}
} // namespace

TEST(TestImuOrientation, RequiresGravityThenLevelsWithZeroYaw)
{
  CImuOrientation tracker;
  EXPECT_FALSE(tracker.Update(ZERO, ZERO, 0.0));
  EXPECT_FALSE(tracker.Update({0, 0, GRAVITY * 2}, ZERO, 0.01));
  // World up in a body rolled 45° and pitched 30°
  ExpectAttitude(
      tracker.Update({-GRAVITY / 2, GRAVITY * std::sqrt(3.0 / 8), GRAVITY * std::sqrt(3.0 / 8)},
                     ZERO, 0.02),
      45, 30, 0);
}

TEST(TestImuOrientation, IntegratesBodyAxesAndRejectsDynamicAcceleration)
{
  CImuOrientation tracker;
  ASSERT_TRUE(tracker.Update(LEVEL, ZERO, 0.0));
  // A 90° yaw followed by body pitch and roll yields Z-Y-X Euler angles
  constexpr double RATE = std::numbers::pi;
  for (int i = 1; i <= 50; ++i)
    tracker.Update({2 * GRAVITY, 0, 0}, {0, 0, RATE}, i / 100.0);
  for (int i = 51; i <= 75; ++i)
    tracker.Update(ZERO, {0, RATE, 0}, i / 100.0);
  for (int i = 76; i <= 100; ++i)
    tracker.Update(ZERO, {RATE, 0, 0}, i / 100.0);
  ExpectAttitude(tracker.Update(ZERO, ZERO, 1.0), 45, 45, 90);
}

TEST(TestImuOrientation, GravityGraduallyCorrectsTiltWithoutErasingHeading)
{
  CImuOrientation tracker;
  ASSERT_TRUE(tracker.Update(LEVEL, ZERO, 0));
  for (int i = 1; i <= 50; ++i)
    tracker.Update(ZERO, {0, 0, std::numbers::pi}, i / 100.0);
  for (int i = 51; i <= 100; ++i)
    tracker.Update(ZERO, {std::numbers::pi / 3, 0, 0}, i / 100.0);
  // One correction leaves most of the 30° tilt intact
  ExpectAttitude(tracker.Update(LEVEL, ZERO, 1.01), 29.7, 0, 90, 0.1);
  for (int i = 102; i <= 1000; ++i)
    tracker.Update(LEVEL, ZERO, i / 100.0);
  ExpectAttitude(tracker.Update(LEVEL, ZERO, 10.0), 0, 0, 90, 0.1);
}

TEST(TestImuOrientation, GapBackwardClockAndReconnectRestartHeading)
{
  CImuOrientation tracker;
  ASSERT_TRUE(tracker.Update(LEVEL, ZERO, 10.0));
  ExpectAttitude(tracker.Update(ZERO, {0, 0, std::numbers::pi}, 10.25), 0, 0, 45);
  EXPECT_FALSE(tracker.Update(ZERO, ZERO, 11.0));
  ExpectAttitude(tracker.Update(LEVEL, ZERO, 11.01), 0, 0, 0);
  ExpectAttitude(tracker.Update(ZERO, {0, 0, std::numbers::pi}, 11.26), 0, 0, 45);
  ExpectAttitude(tracker.Update(LEVEL, ZERO, 1.0), 0, 0, 0);
  tracker.Reset();
  EXPECT_FALSE(tracker.Update(ZERO, ZERO, 1.01));
}

TEST(TestImuOrientation, BadSamplesCannotPoisonFutureUpdates)
{
  CImuOrientation tracker;
  constexpr double NAN_VALUE = std::numeric_limits<double>::quiet_NaN();
  EXPECT_FALSE(tracker.Update(LEVEL, ZERO, NAN_VALUE));
  ASSERT_TRUE(tracker.Update(LEVEL, ZERO, 0.0));
  ExpectAttitude(tracker.Update({NAN_VALUE, 0, 0}, {0, 0, std::numbers::pi}, 0.25), 0, 0, 45);
  EXPECT_FALSE(tracker.Update(LEVEL, {NAN_VALUE, 0, 0}, 0.26));
  ExpectAttitude(tracker.Update(LEVEL, ZERO, 0.27), 0, 0, 0);
}

TEST(TestImuOrientation, StationaryBiasStopsDriftAndCarriesThroughDeliberateTurns)
{
  CImuOrientation tracker;
  constexpr double RAD = std::numbers::pi / 180.0;
  constexpr double BIAS = 0.12 * RAD;
  std::optional<CImuOrientation::Quaternion> q;
  for (int i = 0; i <= 3600; ++i)
  {
    const double noise = i % 2 == 0 ? 0.06 * RAD : -0.06 * RAD;
    q = tracker.Update(LEVEL, {0.0, 0.0, BIAS + noise}, i / 60.0);
  }
  // After a minute the uncorrected drift would be 7.2 degrees. Only bias
  // integrated during the initial stillness dwell should remain.
  ExpectAttitude(q, 0, 0, 0, 0.5);
  ASSERT_TRUE(q);
  AttitudeDegrees atRest;
  ASSERT_TRUE(QuaternionToAttitudeDegrees((*q)[0], (*q)[1], (*q)[2], (*q)[3], atRest));

  for (int i = 1; i <= 120; ++i)
    q = tracker.Update(LEVEL, {0.0, 0.0, BIAS + 45 * RAD}, 60.0 + i / 60.0);
  ExpectAttitude(q, 0, 0, static_cast<double>(atRest.yaw) + 90.0, 0.03);

  // A very slow deliberate pan must keep accumulating after calibration
  for (int i = 1; i <= 3600; ++i)
    q = tracker.Update(LEVEL, {0.0, 0.0, BIAS + 0.12 * RAD}, 62.0 + i / 60.0);
  ExpectAttitude(q, 0, 0, static_cast<double>(atRest.yaw) + 97.2, 0.05);
}

TEST(TestImuOrientation, SlowInitialTurnAndChangingAccelerationCannotCalibrate)
{
  constexpr double RAD = std::numbers::pi / 180.0;
  CImuOrientation turn;
  CImuOrientation sliding;
  CImuOrientation shaking;
  std::optional<CImuOrientation::Quaternion> turning, changingForce, changingRate;
  for (int i = 0; i <= 1200; ++i)
  {
    const double t = i / 60.0;
    // Keep the mean gyro small but alternate either acceleration or angular
    // velocity. Neither signal qualifies as a motionless calibration window.
    const double sign = i % 2 == 0 ? 1.0 : -1.0;
    turning = turn.Update(LEVEL, {0.0, 0.0, 0.3 * RAD}, t);
    changingForce = sliding.Update({0.0, 0.0, GRAVITY + sign * 0.24}, {0.0, 0.0, 0.12 * RAD}, t);
    changingRate = shaking.Update(LEVEL, {0.0, 0.0, (0.12 + sign * 0.28) * RAD}, t);
  }
  ExpectAttitude(turning, 0, 0, 6.0, 0.02);
  ExpectAttitude(changingForce, 0, 0, 2.4, 0.02);
  ExpectAttitude(changingRate, 0, 0, 2.4, 0.02);
}

TEST(TestImuOrientation, NewAttachmentAndInvalidGyroscopeDiscardCalibration)
{
  CImuOrientation tracker;
  constexpr double BIAS = 0.12 * std::numbers::pi / 180.0;
  const std::array<double, 3> raw{0, 0, BIAS};
  for (int i = 0; i <= 600; ++i)
    tracker.Update(LEVEL, raw, i / 60.0);

  // A gap starts a new reference and an uncalibrated attachment
  std::optional<CImuOrientation::Quaternion> q;
  for (int i = 0; i <= 60; ++i)
    q = tracker.Update(LEVEL, raw, 12.0 + i / 60.0);
  ExpectAttitude(q, 0, 0, 0.12, 0.002);

  for (int i = 61; i <= 600; ++i)
    tracker.Update(LEVEL, raw, 12.0 + i / 60.0);
  EXPECT_FALSE(tracker.Update(LEVEL, {0, std::numeric_limits<double>::quiet_NaN(), 0}, 22.01));
  for (int i = 0; i <= 60; ++i)
    q = tracker.Update(LEVEL, raw, 23.0 + i / 60.0);
  ExpectAttitude(q, 0, 0, 0.12, 0.002);
}
