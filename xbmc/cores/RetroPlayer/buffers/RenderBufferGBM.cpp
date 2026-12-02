/*
 *  Copyright (C) 2026 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#include "RenderBufferGBM.h"

#include "ServiceBroker.h"
#include "messaging/ApplicationMessenger.h"
#include "utils/EGLUtils.h"

#include <cerrno>
#include <limits>

#include <gbm.h>
#include <linux/dma-buf.h>
#include <sys/ioctl.h>

using namespace KODI::RETRO;

namespace
{
constexpr EGLTime GPU_WAIT_NS = 100'000'000;

bool SyncCPU(int fd, uint64_t flags)
{
  dma_buf_sync sync{flags};
  int result;
  do
    result = ioctl(fd, DMA_BUF_IOCTL_SYNC, &sync);
  while (result < 0 && (errno == EINTR || errno == EAGAIN));
  return result == 0;
}
} // namespace

CGBMTextureCache::~CGBMTextureCache()
{
  Clear();
}

void CGBMTextureCache::Clear()
{
  if (!m_textures.empty() && m_generation == CEGLContextUtils::GetContextGeneration())
  {
    if (m_context == eglGetCurrentContext())
    {
      for (const auto& [image, texture] : m_textures)
        glDeleteTextures(1, &texture);
    }
    else if (auto messenger = CServiceBroker::GetAppMessenger())
    {
      struct Cleanup
      {
        KODI::MESSAGING::ThreadMessageCallback message;
        EGLContext context;
        uint64_t generation;
        decltype(m_textures) textures;
      };
      auto* cleanup = new Cleanup{{}, m_context, m_generation, std::move(m_textures)};
      cleanup->message.userptr = cleanup;
      cleanup->message.callback = [](void* data)
      {
        std::unique_ptr<Cleanup> cleanup{static_cast<Cleanup*>(data)};
        if (cleanup->context == eglGetCurrentContext() &&
            cleanup->generation == CEGLContextUtils::GetContextGeneration())
        {
          for (const auto& [image, texture] : cleanup->textures)
            glDeleteTextures(1, &texture);
        }
      };
      messenger->PostMsg(TMSG_CALLBACK, -1, -1, &cleanup->message);
    }
  }
  m_textures.clear();
  m_context = EGL_NO_CONTEXT;
}

GLuint CGBMTextureCache::Get(const std::shared_ptr<CEGLImage>& image)
{
  const EGLContext context = eglGetCurrentContext();
  if (context == EGL_NO_CONTEXT)
    return 0;
  const auto generation = CEGLContextUtils::GetContextGeneration();
  if (m_context != context || m_generation != generation)
  {
    Clear();
    m_context = context;
    m_generation = generation;
  }
  if (const auto it = m_textures.find(image); it != m_textures.end())
    return it->second;

  std::erase_if(m_textures,
                [](const auto& entry)
                {
                  if (!entry.first.expired())
                    return false;
                  glDeleteTextures(1, &entry.second);
                  return true;
                });

  GLuint texture = 0;
  glGenTextures(1, &texture);
  glBindTexture(GL_TEXTURE_2D, texture);
  image->UploadImage(GL_TEXTURE_2D);
  if (glGetError() != GL_NO_ERROR)
  {
    glDeleteTextures(1, &texture);
    return 0;
  }
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_SWIZZLE_A, GL_ONE);
  m_textures.emplace(image, texture);
  return texture;
}

CRenderBufferGBM::CRenderBufferGBM(EGLDisplay display, CGBMBufferObject::Device device)
  : CRenderBufferOpenGL(GL_UNSIGNED_BYTE, GL_RGBA8, GL_BGRA, 4),
    m_display(display),
    m_bo(std::move(device))
{
}

CRenderBufferGBM::~CRenderBufferGBM()
{
  if (m_fence)
    eglDestroySync(m_display, m_fence);
}

bool CRenderBufferGBM::AllocateSystemMemory()
{
  m_image.reset();
  m_bo.DestroyBufferObject();
  m_drawTexture = 0;
  m_retired = false;
  return CRenderBufferOpenGL::Allocate(m_format, m_width, m_height);
}

bool CRenderBufferGBM::Allocate(AVPixelFormat format, unsigned int width, unsigned int height)
{
  m_format = format;
  m_width = width;
  m_height = height;
  if (!m_bo.CreateBufferObject(DRM_FORMAT_ARGB8888, width, height) || m_bo.GetFd() < 0 ||
      !m_bo.IsSinglePlane() || m_bo.GetModifier() != DRM_FORMAT_MOD_LINEAR ||
      m_bo.GetExportPitch() > static_cast<uint32_t>(std::numeric_limits<EGLint>::max()))
    return AllocateSystemMemory();

  CEGLImage::EglAttrs attrs{};
  attrs.width = width;
  attrs.height = height;
  attrs.format = DRM_FORMAT_ARGB8888;
  attrs.planes[0] = {m_bo.GetFd(), static_cast<int>(m_bo.GetOffset()),
                     static_cast<int>(m_bo.GetExportPitch()), DRM_FORMAT_MOD_LINEAR};
  auto image = std::make_unique<CEGLImage>(m_display);
  if (!image->CreateImage(attrs, true))
    return AllocateSystemMemory();
  m_image = std::shared_ptr<CEGLImage>(image.release(),
                                       [](CEGLImage* ptr)
                                       {
                                         ptr->DestroyImage();
                                         delete ptr;
                                       });
  return true;
}

bool CRenderBufferGBM::WaitForDraw()
{
  if (!m_fence)
    return true;
  const bool ready =
      eglClientWaitSync(m_display, m_fence, 0, GPU_WAIT_NS) == EGL_CONDITION_SATISFIED;
  eglDestroySync(m_display, m_fence);
  m_fence = EGL_NO_SYNC;
  return ready;
}

void CRenderBufferGBM::Update()
{
  m_writable = true;
  m_loanAccess = DataAccess::READ_WRITE;
  if (m_retired)
    AllocateSystemMemory();
}

DataAccess CRenderBufferGBM::GetMemoryAccess() const
{
  if (!m_image)
    return CRenderBufferOpenGL::GetMemoryAccess();
  return m_writable ? m_loanAccess : DataAccess::READ_ONLY;
}

uint8_t* CRenderBufferGBM::GetMemoryForWrite()
{
  m_loanAccess = DataAccess::WRITE_ONLY;
  return GetMemory();
}

uint8_t* CRenderBufferGBM::GetMemory()
{
  std::unique_lock lock(m_mutex);
  if (!m_image)
    return CRenderBufferOpenGL::GetMemory();
  if (m_retired && !m_writable)
    return nullptr;
  if (m_users == 0)
  {
    // After submission, additional users can only read the immutable frame.
    if (!m_writable || WaitForDraw())
    {
      const auto transfer = !m_writable                              ? GBM_BO_TRANSFER_READ
                            : m_loanAccess == DataAccess::WRITE_ONLY ? GBM_BO_TRANSFER_WRITE
                                                                     : GBM_BO_TRANSFER_READ_WRITE;
      m_mapping = m_bo.Map(transfer);
      const uint32_t stride = m_bo.GetStride();
      if (m_mapping && stride >= static_cast<size_t>(m_width) * 4 &&
          SyncCPU(m_bo.GetFd(),
                  DMA_BUF_SYNC_START | (m_writable ? DMA_BUF_SYNC_RW : DMA_BUF_SYNC_READ)))
      {
        m_stride = stride;
      }
      else
      {
        m_bo.ReleaseMemory();
        m_mapping = nullptr;
      }
    }
    if (!m_mapping)
    {
      if (m_writable && AllocateSystemMemory())
        return CRenderBufferOpenGL::GetMemory();
      return nullptr;
    }
  }
  ++m_users;
  return m_mapping;
}

void CRenderBufferGBM::ReleaseMemory()
{
  std::unique_lock lock(m_mutex);
  if (!m_users || --m_users)
    return;
  if (!SyncCPU(m_bo.GetFd(), DMA_BUF_SYNC_END | (m_writable ? DMA_BUF_SYNC_RW : DMA_BUF_SYNC_READ)))
    m_retired = true;
  m_bo.ReleaseMemory();
  m_mapping = nullptr;
  m_writable = false;
}

size_t CRenderBufferGBM::GetFrameSize() const
{
  return m_image ? static_cast<size_t>(m_stride) * m_height : CRenderBufferOpenGL::GetFrameSize();
}

bool CRenderBufferGBM::UploadTexture()
{
  return m_image ? !m_retired : CRenderBufferOpenGL::UploadTexture();
}

GLuint CRenderBufferGBM::TextureID() const
{
  return m_image ? m_drawTexture : CRenderBufferOpenGL::TextureID();
}

bool CRenderBufferGBM::PrepareDraw(CGBMTextureCache& textures)
{
  if (!m_image)
    return true;
  const EGLContext context = eglGetCurrentContext();
  const auto generation = CEGLContextUtils::GetContextGeneration();
  if (m_retired || eglGetCurrentDisplay() != m_display ||
      ((m_drawContext != context || m_drawGeneration != generation) && !WaitForDraw()))
  {
    m_retired = true;
    return false;
  }
  m_drawContext = context;
  m_drawGeneration = generation;
  m_drawTexture = textures.Get(m_image);
  if (!m_drawTexture)
    m_retired = true;
  return m_drawTexture != 0;
}

void CRenderBufferGBM::FinishDraw()
{
  if (!m_image)
    return;
  // All earlier samples in this GUI context precede the newest fence.
  if (m_fence)
    eglDestroySync(m_display, m_fence);
  m_fence = eglCreateSync(m_display, EGL_SYNC_FENCE, nullptr);
  if (!m_fence)
    m_retired = true;
  glFlush();
}
