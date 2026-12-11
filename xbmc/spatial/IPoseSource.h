/*
 *  Copyright (C) 2026 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#pragma once

#include "spatial/Pose.h"

namespace KODI::SPATIAL
{
class IPoseSource
{
public:
  virtual ~IPoseSource() = default;

  /// @brief Copy the latest observation with its original frames and timing.
  virtual std::optional<PoseSample> GetPoseSample() const = 0;
};
} // namespace KODI::SPATIAL
