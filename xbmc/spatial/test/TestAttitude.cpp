/*
 *  Copyright (C) 2026 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#include "spatial/Attitude.h"

#include <cmath>
#include <numbers>

#include <gtest/gtest.h>

using namespace KODI::SPATIAL;

namespace
{
Quaternion Rpy(double roll, double pitch, double yaw)
{
  const Quaternion x{std::sin(roll / 2), 0, 0, std::cos(roll / 2)};
  const Quaternion y{0, std::sin(pitch / 2), 0, std::cos(pitch / 2)};
  const Quaternion z{0, 0, std::sin(yaw / 2), std::cos(yaw / 2)};
  return z * y * x;
}
} // namespace

TEST(TestAttitude, FixedAxisAnglesAndGeometricTilt)
{
  constexpr double angle = std::numbers::pi / 3;
  const auto pose = PoseEstimate::Create({}, Rpy(angle, -angle, 2.5));
  ASSERT_TRUE(pose);
  const auto rpy = GetEulerAngles(*pose);
  ASSERT_TRUE(rpy.roll && rpy.pitch && rpy.yaw);
  EXPECT_NEAR(rpy.roll->radians, angle, 1e-12);
  EXPECT_NEAR(rpy.pitch->radians, -angle, 1e-12);
  EXPECT_NEAR(rpy.yaw->radians, 2.5, 1e-12);
  const auto tilt = GetTilt(*pose, {0, 0, 1}, {0, 0, 1});
  ASSERT_TRUE(tilt);
  EXPECT_NEAR(tilt->radians, std::acos(0.25), 1e-12);
  EXPECT_FALSE(tilt->variance);

  const auto level = PoseEstimate::Create({}, Quaternion{});
  ASSERT_TRUE(level);
  EXPECT_DOUBLE_EQ(GetTilt(*level, {0, 1, 0}, {1, 0, 0})->radians, std::numbers::pi / 2);
}

TEST(TestAttitude, ProjectsFullCovarianceAtNonzeroRollPitchAndYaw)
{
  const double roll = 0.7, pitch = -0.8;
  const auto orientation = Rpy(roll, pitch, 2.6);
  const PoseMatrix input{{{0.04, 0.01, 0.0}, {0.01, 0.09, 0.0}, {0.0, 0.0, 0.16}}};
  const auto angular = FromEulerCovariance(orientation, input);
  ASSERT_TRUE(angular);
  EXPECT_GT(std::abs((*angular)[1][0]), 0.001);
  PoseCovariance covariance;
  covariance.angle = angular;
  const auto pose = PoseEstimate::Create({}, orientation, covariance);
  ASSERT_TRUE(pose);
  const auto rpy = GetEulerAngles(*pose);
  ASSERT_TRUE(rpy.roll->variance && rpy.pitch->variance && rpy.yaw->variance);
  EXPECT_NEAR(*rpy.roll->variance, 0.04, 1e-12);
  EXPECT_NEAR(*rpy.pitch->variance, 0.09, 1e-12);
  EXPECT_NEAR(*rpy.yaw->variance, 0.16, 1e-12);

  const auto tilt = GetTilt(*pose, {0, 0, 1}, {0, 0, 1});
  ASSERT_TRUE(tilt && tilt->variance);
  const double dRoll = std::sin(roll) * std::cos(pitch) / std::sin(tilt->radians);
  const double dPitch = std::cos(roll) * std::sin(pitch) / std::sin(tilt->radians);
  EXPECT_NEAR(*tilt->variance,
              0.04 * dRoll * dRoll + 0.09 * dPitch * dPitch + 0.02 * dPitch * dRoll, 1e-12);
}

TEST(TestAttitude, RetainsZeroYawVarianceInMountedAhrsCovariance)
{
  const auto orientation = Rpy(-0.5, 0.4, 0.3);
  const PoseMatrix input{{{0.5, 0.1, 0.0}, {0.1, 0.2, 0.0}, {0, 0, 0}}};
  PoseCovariance covariance;
  covariance.angle = FromEulerCovariance(orientation, input);
  const auto pose = PoseEstimate::Create({}, orientation, covariance);
  ASSERT_TRUE(pose);
  const auto angles = GetEulerAngles(*pose);
  ASSERT_TRUE(angles.yaw && angles.yaw->variance);
  EXPECT_NEAR(*angles.yaw->variance, 0.0, 1e-12);
}

TEST(TestAttitude, MissingOrientationAndSingularUncertainty)
{
  const auto missing = PoseEstimate::Create({}, {});
  ASSERT_TRUE(missing);
  EXPECT_FALSE(GetEulerAngles(*missing).pitch);
  EXPECT_FALSE(GetTilt(*missing, {0, 0, 1}, {0, 0, 1}));

  PoseCovariance covariance;
  covariance.angle = PoseMatrix{{{1, 0, 0}, {0, 2, 0}, {0, 0, 3}}};
  const auto upright = PoseEstimate::Create({}, Quaternion{}, covariance);
  ASSERT_TRUE(upright);
  const auto tilt = GetTilt(*upright, {0, 0, 1}, {0, 0, 1});
  ASSERT_TRUE(tilt);
  EXPECT_EQ(tilt->radians, 0);
  EXPECT_FALSE(tilt->variance);

  const auto vertical = PoseEstimate::Create({}, Rpy(0, std::numbers::pi / 2, 0), covariance);
  ASSERT_TRUE(vertical);
  const auto rpy = GetEulerAngles(*vertical);
  EXPECT_FALSE(rpy.roll);
  EXPECT_FALSE(rpy.yaw);
  ASSERT_TRUE(rpy.pitch);
  EXPECT_NEAR(rpy.pitch->radians, std::numbers::pi / 2, 1e-12);
  EXPECT_FALSE(rpy.pitch->variance);
  EXPECT_FALSE(FromEulerCovariance(*vertical->Orientation(), *covariance.angle));
}
