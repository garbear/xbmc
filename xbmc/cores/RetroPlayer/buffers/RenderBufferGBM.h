/*
 *  Copyright (C) 2026 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#pragma once

#include "RenderBufferOpenGL.h"
#include "utils/EGLImage.h"
#include "utils/GBMBufferObject.h"

#include <atomic>
#include <map>
#include <mutex>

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

class CRenderBufferGBM : public CRenderBufferOpenGL
{
public:
  CRenderBufferGBM(EGLDisplay display, CGBMBufferObject::Device device);
  ~CRenderBufferGBM() override;

  bool Allocate(AVPixelFormat format, unsigned int width, unsigned int height) override;
  void Update() override;
  uint8_t* GetMemory() override;
  uint8_t* GetMemoryForWrite() override;
  DataAccess GetMemoryAccess() const override;
  void ReleaseMemory() override;
  size_t GetFrameSize() const override;
  bool UploadTexture() override;
  GLuint TextureID() const override;
  bool PrepareDraw(CGBMTextureCache& textures);
  void FinishDraw();

private:
  bool WaitForDraw();
  bool AllocateSystemMemory();

  EGLDisplay m_display;
  CGBMBufferObject m_bo;
  std::shared_ptr<CEGLImage> m_image;
  EGLSync m_fence{EGL_NO_SYNC};
  EGLContext m_drawContext{EGL_NO_CONTEXT};
  uint64_t m_drawGeneration{0};
  GLuint m_drawTexture{0};
  std::atomic_uint32_t m_stride{0};
  DataAccess m_loanAccess{DataAccess::READ_WRITE};
  std::mutex m_mutex;
  uint8_t* m_mapping{nullptr};
  unsigned int m_users{0};
  std::atomic_bool m_writable{true};
  std::atomic_bool m_retired{false};
};
} // namespace KODI::RETRO
