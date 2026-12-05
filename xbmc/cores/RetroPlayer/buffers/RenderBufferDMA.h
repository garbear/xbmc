/*
 *  Copyright (C) 2017-2018 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#pragma once

#include "cores/RetroPlayer/buffers/video/RenderBufferSysMem.h"

#include <atomic>
#include <memory>
#include <mutex>

#include "system_egl.h"
#include "system_gl.h"

class CEGLImage;
class CGBMBufferObject;
class IBufferObject;

namespace KODI
{
namespace UTILS::EGL
{
class CEGLFence;
}

namespace RETRO
{
/**
 * @brief Common DMA-buffer allocation, CPU access and EGL import behavior.
 *
 * API-specific subclasses provide the upload fallback used for backends that
 * currently require the coherency workaround.
 *
 */
class CRenderBufferDMA : public CRenderBufferSysMem
{
public:
  explicit CRenderBufferDMA(int fourcc);
  ~CRenderBufferDMA() override;

  // Implementation of IRenderBuffer via CBaseRenderBuffer
  bool Allocate(AVPixelFormat format, unsigned int width, unsigned int height) override;
  DataAccess GetMemoryAccess() const override;
  size_t GetFrameSize() const override;
  uint8_t* GetMemory() override;
  uint8_t* GetMemoryForWrite() override;
  void ReleaseMemory() override;
  bool ReadFrame(RENDERING::CAPTURE::ReadbackBuffer& pixels) override;
  bool UploadTexture() override;

  void Update() override;

  GLuint TextureID() const { return m_importedTexture ? m_importedTexture : m_textureId; }

  /*!
   * \brief Called after drawing from the texture, which the GPU may be
   * sampling in place
   */
  void MarkRendered();

  /*!
   * \brief True if the buffer was drawn in place since its last fence
   */
  bool IsRenderPending() const { return m_renderPending; }

  /*!
   * \brief Fence the draws so far, so the next write to the buffer waits for them
   *
   * Must be called on the rendering thread.
   */
  void FenceRendered();

protected:
  CRenderBufferDMA(int fourcc, EGLDisplay display, std::unique_ptr<IBufferObject> renderNodeBuffer);
  virtual bool UploadFromMemory() = 0;
  virtual void ConfigureTexture() = 0;

  uint32_t GetStride() const;

  // Construction parameters
  const int m_fourcc = 0;

  const GLenum m_textureTarget = GL_TEXTURE_2D;
  GLuint m_textureId = 0;
  const EGLDisplay m_display;
  std::shared_ptr<CEGLImage> m_reusableImage;
  GLuint m_importedTexture{0};
  bool m_imported{false};
  std::atomic_bool m_retire{false};

private:
  void CreateTexture();
  void DeleteTexture();
  bool CreateImage(IBufferObject& bo, CGBMBufferObject* gbm);
  bool AllocateSystemMemory();
  void HandleFenceFailure();
  bool RequiresCoherencyWorkaround() const;

  std::unique_ptr<CEGLImage> m_egl;
  const bool m_renderNode;
  EGLContext m_drawContext{EGL_NO_CONTEXT};
  uint64_t m_drawGeneration{0};
  std::unique_ptr<IBufferObject> m_bo;
  std::unique_ptr<UTILS::EGL::CEGLFence> m_renderFence;
  std::atomic<bool> m_renderPending{false};
  bool m_fenceFailed{false};
  CGBMBufferObject* m_gbm{nullptr};
  bool m_writeOnly{false}; //!< Producer mapping on the promoted GBM allocation
  bool m_useUpload{false};
  std::atomic_bool m_writable{true};
  std::atomic_bool m_invalid{false};

  // CPU access to the buffer
  std::mutex m_memoryMutex;
  unsigned int m_memoryUsers{0};
  uint8_t* m_memory{nullptr};
};
} // namespace RETRO
} // namespace KODI
