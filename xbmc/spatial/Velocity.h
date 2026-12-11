/*
 *  Copyright (C) 2026 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#pragma once

#include "spatial/SampleStamp.h"

namespace KODI::SPATIAL
{
// Velocity of the body origin relative to reference, projected onto +X of expressedIn.
// A different point generally has a different velocity (omega cross lever arm).
struct LongitudinalVelocity
{
  FrameId body;
  FrameId reference;
  FrameId expressedIn;
  SampleStamp stamp;
  double metresPerSecond;
  std::optional<double> variance; // (m/s)²
};
} // namespace KODI::SPATIAL
