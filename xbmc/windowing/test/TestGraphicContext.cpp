/*
 *  Copyright (C) 2026 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#include "windowing/GraphicContext.h"

#include <gtest/gtest.h>

TEST(TestGraphicContext, ImageCameraFollowsAnimatedControlInsideNestedListOrigin)
{
  CGraphicContext gfx;
  gfx.SetScalingResolution(RESOLUTION_INFO(1920, 1080), false);
  gfx.AddTransform(TransformMatrix::CreateTranslation(40, 60) *
                   TransformMatrix::CreateScaler(0.5f, 0.5f));
  gfx.SetOrigin(100, 200);
  gfx.SetOrigin(10, 20);
  const CPoint camera = gfx.GetCameraForPoint({30, 40}, TransformMatrix::CreateTranslation(8, 12));

  // SetCameraPosition adds the nested skin origins and scales to the full screen.
  EXPECT_NEAR((camera.x + 110) * gfx.GetWidth() / 1920, 40 + 0.5f * (110 + 30 + 8), 0.001f);
  EXPECT_NEAR((camera.y + 220) * gfx.GetHeight() / 1080, 60 + 0.5f * (220 + 40 + 12), 0.001f);
}
