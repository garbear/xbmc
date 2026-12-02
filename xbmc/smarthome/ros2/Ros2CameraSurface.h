/*
 *  Copyright (C) 2026 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#pragma once

#include <memory>

struct AVFrame;
class CEGLImage;
namespace KODI::RETRO
{
class CRPRenderManager;
}

namespace KODI::SMART_HOME
{
class CRos2CameraSurface
{
public:
  explicit CRos2CameraSurface(RETRO::CRPRenderManager& manager);
  ~CRos2CameraSurface();
  // A positive result means RetroPlayer captured the frame, zero means it skipped it.
  int Draw(const AVFrame& frame);

private:
  RETRO::CRPRenderManager& m_manager;
  std::unique_ptr<CEGLImage> m_image;
  unsigned int m_program{};
  unsigned int m_texture{};
  bool m_context{false};
};
} // namespace KODI::SMART_HOME
