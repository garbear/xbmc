/*
 *  Copyright (C) 2017-2026 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#include "RenderBufferPoolDMAOpenGL.h"

#include "RenderBufferDMAOpenGL.h"

#if defined(HAS_RETROPLAYER_GBM)
#include "utils/GBMBufferObject.h"
#endif

using namespace KODI;
using namespace RETRO;

IRenderBuffer* CRenderBufferPoolDMAOpenGL::CreateRenderBuffer(void* header /* = nullptr */)
{
#if defined(HAS_RETROPLAYER_GBM)
  if (m_device)
    return new CRenderBufferDMAOpenGL(GetFourcc(), m_display,
                                      std::make_unique<CGBMBufferObject>(m_device));
#endif
  return new CRenderBufferDMAOpenGL(GetFourcc());
}

#if defined(HAS_RETROPLAYER_GBM)
bool CRenderBufferPoolDMAOpenGL::ConfigureInternal()
{
  if (m_device && m_format != AV_PIX_FMT_BGR0)
    return false;
  return CRenderBufferPoolDMA::ConfigureInternal();
}
#endif
