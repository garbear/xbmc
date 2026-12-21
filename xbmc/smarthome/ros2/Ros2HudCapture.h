/*
 *  Copyright (C) 2026 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#pragma once

#include <memory>

namespace KODI::SMART_HOME
{
class IRos2HudCapture
{
public:
  static std::unique_ptr<IRos2HudCapture> Create();
  virtual ~IRos2HudCapture() = default;
  virtual void Present(int width, int height) = 0;
};
} // namespace KODI::SMART_HOME
