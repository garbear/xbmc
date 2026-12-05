/*
 *  Copyright (C) 2026 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#pragma once

#include "utils/EGLImage.h"

#include <map>
#include <memory>

namespace KODI::RETRO
{
class CGBMTextureCache
{
public:
  ~CGBMTextureCache();
  GLuint Get(const std::shared_ptr<CEGLImage>& image);
  void Clear();

private:
  EGLContext m_context{EGL_NO_CONTEXT};
  uint64_t m_generation{0};
  std::map<std::weak_ptr<CEGLImage>, GLuint, std::owner_less<>> m_textures;
};

} // namespace KODI::RETRO
