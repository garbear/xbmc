/*
 *  Copyright (C) 2026 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#include "utils/math/Quaternion.h"

#include <cmath>
#include <limits>

#include <gtest/gtest.h>

using KODI::UTILS::Quaternion;

TEST(TestQuaternion, NormalizeAndComposeRotations)
{
  EXPECT_FALSE((Quaternion{0.0, 0.0, 0.0, 0.0}.Normalized()));
  EXPECT_FALSE((Quaternion{0.0, 0.0, 0.0, std::numeric_limits<double>::infinity()}.Normalized()));
  EXPECT_TRUE((Quaternion{0.0, 0.0, 0.0, -2.0}.Normalized()->SameRotation({})));

  const auto x = Quaternion{1.0, 0.0, 0.0, 1.0}.Normalized().value();
  for (const double scale :
       {std::numeric_limits<double>::denorm_min(), std::numeric_limits<double>::max()})
  {
    const auto unit = Quaternion{scale, 0.0, 0.0, scale}.Normalized();
    ASSERT_TRUE(unit);
    EXPECT_NEAR(unit->x, x.x, 1e-15);
    EXPECT_NEAR(unit->w, x.w, 1e-15);
  }
  const auto y = Quaternion{0.0, 1.0, 0.0, 1.0}.Normalized().value();
  const auto z = Quaternion{0.0, 0.0, 1.0, 1.0}.Normalized().value();
  EXPECT_NEAR(x.Rotate({0.0, 1.0, 0.0})[2], 1.0, 1e-12);
  EXPECT_NEAR(y.Rotate({0.0, 0.0, 1.0})[0], 1.0, 1e-12);
  EXPECT_NEAR(z.Rotate({1.0, 0.0, 0.0})[1], 1.0, 1e-12);
  EXPECT_NEAR((y * x).Rotate({0.0, 1.0, 0.0})[0], 1.0, 1e-12);
  EXPECT_NEAR((x * y).Rotate({0.0, 1.0, 0.0})[2], 1.0, 1e-12);
  EXPECT_TRUE(((x * y).Inverse() * x * y).SameRotation({}));
  EXPECT_TRUE(z.SameRotation({0.0, 0.0, -z.z, -z.w}));
}
