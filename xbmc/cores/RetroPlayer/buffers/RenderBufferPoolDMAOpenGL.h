/*
 *  Copyright (C) 2017-2026 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#pragma once

#include "RenderBufferPoolDMA.h"

#if defined(HAS_RETROPLAYER_GBM)
#include "utils/GBMBufferObject.h"
#endif

namespace KODI
{
namespace RETRO
{
class CRenderBufferPoolDMAOpenGL : public CRenderBufferPoolDMA
{
public:
  CRenderBufferPoolDMAOpenGL() = default;
#if defined(HAS_RETROPLAYER_GBM)
  CRenderBufferPoolDMAOpenGL(EGLDisplay display, CGBMBufferObject::Device device)
    : m_display(display),
      m_device(std::move(device))
  {
  }
  bool UsesGBM() const { return m_device != nullptr; }
#endif
  ~CRenderBufferPoolDMAOpenGL() override = default;

protected:
  // Implementation of CBaseRenderBufferPool
  IRenderBuffer* CreateRenderBuffer(void* header = nullptr) override;
#if defined(HAS_RETROPLAYER_GBM)
  bool ConfigureInternal() override;

private:
  EGLDisplay m_display{EGL_NO_DISPLAY};
  CGBMBufferObject::Device m_device;
#endif
};
} // namespace RETRO
} // namespace KODI
