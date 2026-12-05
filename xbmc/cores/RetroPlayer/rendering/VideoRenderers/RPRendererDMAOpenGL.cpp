/*
 *  Copyright (C) 2017-2025 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#include "RPRendererDMAOpenGL.h"

#include "cores/RetroPlayer/buffers/RenderBufferDMAOpenGL.h"
#include "cores/RetroPlayer/buffers/RenderBufferPoolDMAOpenGL.h"
#include "cores/RetroPlayer/rendering/RenderContext.h"
#include "cores/RetroPlayer/shaders/gl/ShaderPresetGL.h"
#include "cores/RetroPlayer/shaders/gl/ShaderTextureGL.h"
#include "cores/RetroPlayer/shaders/gl/ShaderTextureGLRef.h"
#include "utils/BufferObjectFactory.h"

#if defined(HAS_RETROPLAYER_GBM)
#include "platform/Environment.h"
#include "utils/EGLUtils.h"
#include "windowing/WinSystem.h"
#include "windowing/linux/WinSystemEGL.h"
#endif

using namespace KODI;
using namespace RETRO;

// --- CRendererFactoryDMAOpenGL --------------------------------------------------

std::string CRendererFactoryDMAOpenGL::RenderSystemName() const
{
  return "DMAOpenGL";
}

CRPBaseRenderer* CRendererFactoryDMAOpenGL::CreateRenderer(
    const CRenderSettings& settings,
    CRenderContext& context,
    std::shared_ptr<IRenderBufferPool> bufferPool)
{
  return new CRPRendererDMAOpenGL(settings, context, std::move(bufferPool));
}

RenderBufferPoolVector CRendererFactoryDMAOpenGL::CreateBufferPools(CRenderContext& context)
{
#if defined(HAS_RETROPLAYER_GBM) && defined(EGL_EXT_image_dma_buf_import_modifiers)
  if (CEnvironment::getenv("KODI_RETROPLAYER_GBM") == "1" && context.Windowing() &&
      context.Windowing()->GetName() == "wayland")
  {
    auto* window = dynamic_cast<WINDOWING::LINUX::CWinSystemEGL*>(context.Windowing());
    EGLDisplay display = window ? window->GetEGLDisplay() : EGL_NO_DISPLAY;
    const char* version =
        display != EGL_NO_DISPLAY ? eglQueryString(display, EGL_VERSION) : nullptr;
    if (version && CEGLUtils::HasExtension(display, "EGL_EXT_image_dma_buf_import") &&
        CEGLUtils::HasExtension(display, "EGL_EXT_image_dma_buf_import_modifiers") &&
        std::string_view(version).starts_with("1.5") &&
        CEGLUtils::HasExtension(display, "EGL_KHR_fence_sync") &&
        eglGetProcAddress("glEGLImageTargetTexture2DOES") &&
        CEGLImage(display).SupportsFormatAndModifier(DRM_FORMAT_ARGB8888, DRM_FORMAT_MOD_LINEAR,
                                                     true))
    {
      if (auto device = CGBMBufferObject::OpenRenderDevice(display))
        return {std::make_shared<CRenderBufferPoolDMAOpenGL>(display, std::move(device))};
    }
  }
#endif
  if (!CBufferObjectFactory::CreateBufferObject(false))
    return {};

  return {std::make_shared<CRenderBufferPoolDMAOpenGL>()};
}

CRPRendererDMAOpenGL::CRPRendererDMAOpenGL(const CRenderSettings& renderSettings,
                                           CRenderContext& context,
                                           std::shared_ptr<IRenderBufferPool> bufferPool)
  : CRPRendererOpenGL(renderSettings, context, std::move(bufferPool))
{
}

void CRPRendererDMAOpenGL::FlushInternal()
{
#if defined(HAS_RETROPLAYER_GBM)
  m_gbmTextures.Clear();
#endif
  m_RBTexturesMap.clear();
  CRPRendererOpenGL::FlushInternal();
}

void CRPRendererDMAOpenGL::Render(uint8_t alpha)
{
  auto* renderBuffer = static_cast<CRenderBufferDMAOpenGL*>(m_renderBuffer);
  if (!renderBuffer)
    return;
#if defined(HAS_RETROPLAYER_GBM)
  if (static_cast<CRenderBufferPoolDMAOpenGL*>(GetBufferPool())->UsesGBM() &&
      !renderBuffer->PrepareDraw(m_gbmTextures))
    return;
#endif

  UpdateShaders();

  // Use video shader preset
  if (m_bUseShaderPreset)
  {
    RenderBufferTextures* rbTextures;

    // Drop cached textures if target size is changed
    if (m_fullDestWidth != m_lastTargetWidth || m_fullDestHeight != m_lastTargetHeight)
    {
      m_RBTexturesMap.clear();
      m_lastTargetWidth = m_fullDestWidth;
      m_lastTargetHeight = m_fullDestHeight;
    }

    const auto it = m_RBTexturesMap.find(renderBuffer);
    if (it != m_RBTexturesMap.end() &&
        it->second->sourceTexture->GetTextureID() == renderBuffer->TextureID() &&
        it->second->sourceTexture->GetWidth() == renderBuffer->GetWidth() &&
        it->second->sourceTexture->GetHeight() == renderBuffer->GetHeight())
    {
      rbTextures = it->second.get();
    }
    else
    {
      if (it != m_RBTexturesMap.end())
        m_RBTexturesMap.erase(it);

      rbTextures = new RenderBufferTextures{
          // Source texture
          std::make_shared<SHADER::CShaderTextureGLRef>(
              static_cast<unsigned int>(renderBuffer->GetWidth()),
              static_cast<unsigned int>(renderBuffer->GetHeight()), renderBuffer->TextureID()),
          // Target texture
          std::make_shared<SHADER::CShaderTextureGL>(static_cast<unsigned int>(m_fullDestWidth),
                                                     static_cast<unsigned int>(m_fullDestHeight),
                                                     GL_UNSIGNED_BYTE, GL_RGBA8, GL_BGRA, false)};
      rbTextures->targetTexture->CreateTexture(); // Create new internal texture
      m_RBTexturesMap.emplace(renderBuffer, rbTextures);
    }

    std::shared_ptr<SHADER::CShaderTextureGLRef> sourceTexture = rbTextures->sourceTexture;
    std::shared_ptr<SHADER::CShaderTextureGL> targetTexture = rbTextures->targetTexture;

    GLint filter = GL_NEAREST;
    if (m_shaderPreset->GetPasses().front().filterType == SHADER::FilterType::LINEAR)
      filter = GL_LINEAR;

    glBindTexture(m_textureTarget, sourceTexture->GetTextureID());
    glTexParameteri(m_textureTarget, GL_TEXTURE_MAG_FILTER, filter);
    glTexParameteri(m_textureTarget, GL_TEXTURE_MIN_FILTER, filter);
    glTexParameteri(m_textureTarget, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(m_textureTarget, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

    if (m_shaderPreset->RenderUpdate(*sourceTexture, *targetTexture))
    {
      glActiveTexture(GL_TEXTURE0); // GUI shader samples from texture unit 0
      glBindTexture(m_textureTarget, targetTexture->GetTextureID());
    }
    else
    {
      m_bShadersNeedUpdate = false;
      m_bUseShaderPreset = false;
    }
  }

  if (!m_bUseShaderPreset)
  {
    GLint filter = GL_NEAREST;
    if (GetRenderSettings().VideoSettings().GetScalingMethod() == SCALINGMETHOD::LINEAR)
      filter = GL_LINEAR;

    glActiveTexture(GL_TEXTURE0); // GUI shader samples from texture unit 0
    glBindTexture(m_textureTarget, renderBuffer->TextureID());
    glTexParameteri(m_textureTarget, GL_TEXTURE_MAG_FILTER, filter);
    glTexParameteri(m_textureTarget, GL_TEXTURE_MIN_FILTER, filter);
    glTexParameteri(m_textureTarget, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(m_textureTarget, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  }

  DrawFrame(alpha, renderBuffer->GetWidth(), renderBuffer->GetHeight());

  renderBuffer->MarkRendered();
}
