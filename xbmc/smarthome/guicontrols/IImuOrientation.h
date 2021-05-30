/*
 *  Copyright (C) 2026 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#pragma once

#include <array>
#include <optional>

namespace KODI::SMART_HOME
{
// A live orientation source for an image on the HUD
class IImuOrientation
{
public:
  virtual ~IImuOrientation() = default;

  // Unit body-to-world quaternion (x, y, z, w), or empty when input is stale
  virtual std::optional<std::array<double, 4>> GetOrientation() const = 0;
};
} // namespace KODI::SMART_HOME
