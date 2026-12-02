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
namespace VAAPI
{
class CVaapiTexturePool;
}
class CConvertMatrix;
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
  static bool Supports(const AVFrame& frame);
  int Draw(const AVFrame& frame);

private:
  int BindSurface(const AVFrame& frame);
  RETRO::CRPRenderManager& m_manager;
#if defined(HAS_GL)
  std::unique_ptr<VAAPI::CVaapiTexturePool> m_textures;
  std::unique_ptr<CConvertMatrix> m_matrix;
  unsigned int m_vao{};
#else
  std::unique_ptr<CEGLImage> m_image;
  unsigned int m_texture{};
#endif
  unsigned int m_program{};
  bool m_context{false};
};
} // namespace KODI::SMART_HOME
