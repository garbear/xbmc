/*
 *  Copyright (C) 2026 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#include "smarthome/guicontrols/ImuImageTransform.h"

#include <cmath>

#include <gtest/gtest.h>

using namespace KODI::SMART_HOME;

namespace
{
constexpr float CENTER_X = 1670.0f;
constexpr float CENTER_Y = 562.5f;

std::array<float, 3> MapPoint(const std::array<double, 4>& q,
                              float dx,
                              float dy,
                              float pixelRatio = 1.0f)
{
  std::array<float, 3> point{CENTER_X + dx, CENTER_Y + dy, 0};
  const auto transform = ImuImageTransform(q, CENTER_X, CENTER_Y, pixelRatio);
  transform.TransformPosition(point[0], point[1], point[2]);
  return point;
}
} // namespace

TEST(TestImuImageTransform, LevelAndPivot)
{
  EXPECT_EQ(MapPoint({0, 0, 0, 1}, 45, -15),
            (std::array<float, 3>{CENTER_X + 45, CENTER_Y - 15, 0}));
  EXPECT_EQ(MapPoint({0.5, 0.5, 0.5, 0.5}, 0, 0), (std::array<float, 3>{CENTER_X, CENTER_Y, 0}));
}

TEST(TestImuImageTransform, TabletopTurnPivotsSignAboutItsVerticalCenterline)
{
  const double half = std::sqrt(0.5);
  for (const int direction : {-1, 1})
  {
    const std::array<double, 4> yaw{0, 0, direction * half, half};
    const auto top = MapPoint(yaw, 0, -80);
    EXPECT_EQ(top, (std::array<float, 3>{CENTER_X, CENTER_Y - 80, 0}));

    // Turning left sends the right edge away, with the top still upright
    const auto right = MapPoint(yaw, 40, 0, 1.5f);
    EXPECT_NEAR(right[0], CENTER_X, 0.001f);
    EXPECT_NEAR(right[1], CENTER_Y, 0.001f);
    EXPECT_NEAR(right[2], direction * 60, 0.001f);
  }
}

TEST(TestImuImageTransform, BankingRaisesOrLowersRightEdgeInTheScreenPlane)
{
  const double half = std::sqrt(0.5);
  for (const int direction : {-1, 1})
  {
    const auto right = MapPoint({direction * half, 0, 0, half}, 40, 0, 1.5f);
    EXPECT_NEAR(right[0], CENTER_X, 0.001f);
    EXPECT_NEAR(right[1], CENTER_Y + direction * 60, 0.001f);
    EXPECT_NEAR(right[2], 0, 0.001f);
  }
}

TEST(TestImuImageTransform, NoseDownMovesTopOfLogoAway)
{
  const double half = std::sqrt(0.5);
  const auto point = MapPoint({0, half, 0, half}, 0, -40);
  EXPECT_NEAR(point[0], CENTER_X, 0.001f);
  EXPECT_NEAR(point[1], CENTER_Y, 0.001f);
  EXPECT_NEAR(point[2], 40, 0.001f);
}
