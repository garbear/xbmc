/*
 *  Copyright (C) 2017-2018 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#include "RenderBufferDMA.h"

#include "ServiceBroker.h"
#include "cores/RetroPlayer/rendering/RenderTranslator.h"
#include "rendering/capture/CaptureReadback.h"
#include "utils/BufferObject.h"
#include "utils/BufferObjectFactory.h"
#if defined(HAVE_LINUX_DMA_HEAP)
#include "utils/DMAHeapBufferObject.h"
#endif
#include "utils/EGLFence.h"
#include "utils/EGLImage.h"
#include "utils/EGLUtils.h"
#if (defined(HAVE_GBM) && defined(HAS_GBM_BO_MAP)) || defined(HAS_RETROPLAYER_GBM)
#include "utils/GBMBufferObject.h"

#include <gbm.h>
#endif
#if defined(HAVE_LINUX_MEMFD) && defined(HAVE_LINUX_UDMABUF)
#include "utils/UDMABufferObject.h"
#endif
#include "utils/log.h"
#include "windowing/WinSystem.h"
#include "windowing/linux/WinSystemEGL.h"

#include <cstring>
#include <limits>

using namespace KODI;
using namespace RETRO;

namespace
{
// From this size up, uploading a frame costs more than it is worth when a buffer
// type is available that the GPU can sample in place
constexpr unsigned int DIRECT_IMPORT_MIN_PIXELS = 1280 * 720;
constexpr EGLTimeKHR FENCE_TIMEOUT_NS = 100'000'000; // 100 ms

EGLDisplay GetDisplay()
{
  auto winSystemEGL =
      dynamic_cast<KODI::WINDOWING::LINUX::CWinSystemEGL*>(CServiceBroker::GetWinSystem());

  if (winSystemEGL == nullptr)
    throw std::runtime_error("dynamic_cast failed to cast to CWinSystemEGL. This is likely due to "
                             "a build misconfiguration as DMA can only be used with EGL and "
                             "specifically platforms that implement CWinSystemEGL");

  return winSystemEGL->GetEGLDisplay();
}
} // namespace

CRenderBufferDMA::CRenderBufferDMA(int fourcc) : CRenderBufferDMA(fourcc, GetDisplay(), {})
{
}

CRenderBufferDMA::CRenderBufferDMA(int fourcc,
                                   EGLDisplay display,
                                   std::unique_ptr<IBufferObject> renderNodeBuffer)
  : m_fourcc(fourcc),
    m_display(display),
    m_renderNode(renderNodeBuffer != nullptr),
    m_bo(renderNodeBuffer ? std::move(renderNodeBuffer) : CBufferObject::GetBufferObject(false))
{
  if (CEGLUtils::HasExtension(display, "EGL_KHR_fence_sync"))
  {
    try
    {
      m_renderFence = std::make_unique<UTILS::EGL::CEGLFence>(display);
      m_egl = std::make_unique<CEGLImage>(display);
    }
    catch (const std::runtime_error& e)
    {
      CLog::LogF(LOGDEBUG, "Using texture uploads: {}", e.what());
    }
  }
}

CRenderBufferDMA::~CRenderBufferDMA()
{
  if (m_renderFence)
    m_renderFence->DestroyFence();

  DeleteTexture();
}

bool CRenderBufferDMA::Allocate(AVPixelFormat format, unsigned int width, unsigned int height)
{
  // Initialize IRenderBuffer
  m_format = format;
  m_width = width;
  m_height = height;

  const uint64_t rowBytes =
      static_cast<uint64_t>(width) * CRenderTranslator::TranslateWidthToBytes(1, format);
  if (!height || !rowBytes || rowBytes > std::numeric_limits<int>::max() ||
      height > std::numeric_limits<int>::max() ||
      rowBytes > std::numeric_limits<size_t>::max() / height)
    return false;

  m_useUpload = !m_egl || RequiresCoherencyWorkaround();
#if (defined(HAVE_GBM) && defined(HAS_GBM_BO_MAP)) || defined(HAS_RETROPLAYER_GBM)
  if (m_egl && (m_renderNode ||
                (m_useUpload && static_cast<uint64_t>(width) * height >= DIRECT_IMPORT_MIN_PIXELS)))
  {
    std::unique_ptr<IBufferObject> bo =
        m_renderNode ? std::move(m_bo)
                     : CBufferObjectFactory::CreateBufferObjectByName("CGBMBufferObject");
    auto* gbm = dynamic_cast<CGBMBufferObject*>(bo.get());
    if (gbm && gbm->CreateBufferObject(m_fourcc, width, height) &&
        (!m_renderNode || gbm->GetModifier() == DRM_FORMAT_MOD_LINEAR) && CreateImage(*gbm, gbm))
    {
      if (m_renderNode)
        m_reusableImage = std::shared_ptr<CEGLImage>(m_egl.release(),
                                                     [](CEGLImage* image)
                                                     {
                                                       image->DestroyImage();
                                                       delete image;
                                                     });
      else
        m_egl->DestroyImage();
      m_bo = std::move(bo);
      m_gbm = gbm;
      m_writeOnly = !m_renderNode;
      m_useUpload = false;
      return true;
    }
  }
  m_gbm = dynamic_cast<CGBMBufferObject*>(m_bo.get());
#endif
  if (!m_renderNode && m_bo && m_bo->CreateBufferObject(m_fourcc, width, height) &&
      m_bo->GetFd() >= 0)
    return true;
  return AllocateSystemMemory();
}

bool CRenderBufferDMA::AllocateSystemMemory()
{
  // The driver retains outstanding GPU references to the old storage. Never
  // hand that allocation back to the producer after an unsuccessful fence.
  m_reusableImage.reset();
  m_importedTexture = 0;
  m_bo.reset();
  m_gbm = nullptr;
  m_writeOnly = false;
  m_useUpload = true;
  m_retire = false;
  m_invalid = false;
  return CRenderBufferSysMem::Allocate(m_format, m_width, m_height);
}

void CRenderBufferDMA::Update()
{
  m_writable = true;
  if (m_renderNode)
    m_writeOnly = false;
}

DataAccess CRenderBufferDMA::GetMemoryAccess() const
{
  if (!m_writable)
    return DataAccess::READ_ONLY;
  return m_writeOnly ? DataAccess::WRITE_ONLY : CBaseRenderBuffer::GetMemoryAccess();
}

size_t CRenderBufferDMA::GetFrameSize() const
{
  return static_cast<size_t>(GetStride()) * m_height;
}

uint32_t CRenderBufferDMA::GetStride() const
{
  return m_bo ? m_bo->GetStride() : CRenderBufferSysMem::GetFrameSize() / m_height;
}

uint8_t* CRenderBufferDMA::GetMemoryForWrite()
{
  if (m_renderNode && m_writable)
    m_writeOnly = m_reusableImage != nullptr;
  return GetMemory();
}

uint8_t* CRenderBufferDMA::GetMemory()
{
  std::unique_lock lock(m_memoryMutex);
  if (!m_bo)
    return CRenderBufferSysMem::GetMemory();

  if (m_memoryUsers == 0)
  {
    if (m_writable)
    {
      if (m_renderFence)
      {
        if (!m_renderFence->WaitFence(FENCE_TIMEOUT_NS))
          HandleFenceFailure();
        m_renderFence->DestroyFence();
      }
      if (m_retire)
        return AllocateSystemMemory() ? CRenderBufferSysMem::GetMemory() : nullptr;

      // The GPU may still be sampling the old allocation. Give the writer a fresh one.
      if (m_fenceFailed)
      {
        auto bo = CBufferObjectFactory::CreateBufferObjectByName(m_bo->GetName());
        if (!bo || !bo->CreateBufferObject(m_fourcc, m_width, m_height) || bo->GetFd() < 0)
          return nullptr;

        m_bo = std::move(bo);
#if (defined(HAVE_GBM) && defined(HAS_GBM_BO_MAP)) || defined(HAS_RETROPLAYER_GBM)
        m_gbm = dynamic_cast<CGBMBufferObject*>(m_bo.get());
#endif
        m_fenceFailed = false;
      }
    }
    if (m_invalid)
      return nullptr;

#if (defined(HAVE_GBM) && defined(HAS_GBM_BO_MAP)) || defined(HAS_RETROPLAYER_GBM)
    if (m_gbm)
    {
      const uint32_t transfer = !m_writable   ? GBM_BO_TRANSFER_READ
                                : m_writeOnly ? GBM_BO_TRANSFER_WRITE
                                              : GBM_BO_TRANSFER_READ_WRITE;
      m_memory = m_gbm->Map(transfer);
    }
    else
#endif
      m_memory = m_bo->GetMemory();

    if (!m_memory || GetStride() < CRenderTranslator::TranslateWidthToBytes(m_width, m_format) ||
        !m_bo->SyncStart(!m_writable))
    {
      if (m_memory)
        m_bo->ReleaseMemory();
      m_memory = nullptr;
      if (m_writable && AllocateSystemMemory())
        return CRenderBufferSysMem::GetMemory();
      return nullptr;
    }
  }

  ++m_memoryUsers;
  return m_memory;
}

void CRenderBufferDMA::ReleaseMemory()
{
  std::unique_lock lock(m_memoryMutex);
  if (!m_bo)
  {
    m_writable = false;
    return;
  }
  if (m_memoryUsers == 0 || --m_memoryUsers > 0)
    return;
  if (!m_bo->SyncEnd(!m_writable))
  {
    m_retire = true;
    m_invalid = true;
  }
  m_bo->ReleaseMemory();
  m_memory = nullptr;
  m_writable = false;
}

bool CRenderBufferDMA::ReadFrame(RENDERING::CAPTURE::ReadbackBuffer& pixels)
{
  if (m_writable || !m_height)
    return false;

  const size_t widthBytes = CRenderTranslator::TranslateWidthToBytes(m_width, m_format);
  if (!widthBytes || !m_height || widthBytes > std::numeric_limits<int>::max() ||
      widthBytes > std::numeric_limits<size_t>::max() / m_height)
    return false;

  auto copy = std::make_unique<uint8_t[]>(widthBytes * m_height);
  const uint8_t* source = GetMemory();
  if (!source)
    return false;

  const size_t stride = GetStride();
  if (stride < widthBytes || stride > std::numeric_limits<size_t>::max() / m_height)
  {
    ReleaseMemory();
    return false;
  }

  for (unsigned int row = 0; row < m_height; ++row)
    std::memcpy(copy.get() + widthBytes * row, source + stride * row, widthBytes);
  ReleaseMemory();

  if (m_invalid)
    return false;

  pixels.pixels = std::move(copy);
  pixels.width = m_width;
  pixels.height = m_height;
  pixels.stride = static_cast<int>(widthBytes);
  pixels.format = m_format;
  return true;
}

void CRenderBufferDMA::CreateTexture()
{
  glGenTextures(1, &m_textureId);

  glBindTexture(m_textureTarget, m_textureId);
  glTexParameteri(m_textureTarget, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
  glTexParameteri(m_textureTarget, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
  glTexParameteri(m_textureTarget, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
  glTexParameteri(m_textureTarget, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

  ConfigureTexture();

  glBindTexture(m_textureTarget, 0);
}

bool CRenderBufferDMA::RequiresCoherencyWorkaround() const
{
#if defined(HAVE_LINUX_DMA_HEAP)
  if (dynamic_cast<const CDMAHeapBufferObject*>(m_bo.get()) != nullptr)
    return true;
#endif
#if defined(HAVE_LINUX_MEMFD) && defined(HAVE_LINUX_UDMABUF)
  if (dynamic_cast<const CUDMABufferObject*>(m_bo.get()) != nullptr)
    return true;
#endif

  return false;
}

bool CRenderBufferDMA::UploadTexture()
{
  if (m_invalid)
    return false;
  if (m_reusableImage && !m_retire)
    return true; // The GUI binds its context-owned texture immediately before drawing.
  if (!glIsTexture(m_textureId))
    CreateTexture();

  glBindTexture(m_textureTarget, m_textureId);
  m_imported = false;
  if (!m_useUpload && !m_retire && CreateImage(*m_bo, m_gbm))
  {
    m_egl->UploadImage(m_textureTarget);
    m_imported = glGetError() == GL_NO_ERROR;
    m_egl->DestroyImage();
  }

  if (!m_imported && !m_useUpload)
    m_retire = true;
  // glTexImage2D replaces the texture storage. A failed import can still
  // present the submitted frame from a readable mapping of the same BO.
  const bool uploaded = m_imported || (UploadFromMemory() && glGetError() == GL_NO_ERROR);
  glBindTexture(m_textureTarget, 0);
  return uploaded && !m_invalid;
}

void CRenderBufferDMA::MarkRendered()
{
  if (!m_imported)
    return;

  if (!m_renderNode)
  {
    m_renderPending = true;
    return;
  }

  // The Wayland texture can be drawn from a replacement GUI context before
  // the buffer returns to the pool. Fence each draw in its owning context.
  const EGLContext context = eglGetCurrentContext();
  const uint64_t generation = CEGLContextUtils::GetContextGeneration();
  if ((context != m_drawContext || generation != m_drawGeneration) &&
      !m_renderFence->WaitFence(FENCE_TIMEOUT_NS))
    m_retire = true;
  m_drawContext = context;
  m_drawGeneration = generation;
  FenceRendered();
}

void CRenderBufferDMA::FenceRendered()
{
  m_renderFence->DestroyFence();
  if (!m_renderFence->TryCreateFence())
    HandleFenceFailure();
  m_renderPending = false;

  // The wait can come from a thread without this context, which can't flush it
  glFlush();
}

void CRenderBufferDMA::HandleFenceFailure()
{
  // A Wayland texture stays bound to the EGLImage for its original allocation.
  if (m_renderNode)
    m_retire = true;
  else
    m_fenceFailed = true;
}

bool CRenderBufferDMA::CreateImage(IBufferObject& bo, CGBMBufferObject* gbm)
{
  uint32_t pitch = 0;
  uint32_t offset = 0;
#if (defined(HAVE_GBM) && defined(HAS_GBM_BO_MAP)) || defined(HAS_RETROPLAYER_GBM)
  if (gbm)
  {
    if (!gbm->IsSinglePlane())
      return false;
    pitch = gbm->GetExportPitch();
    offset = gbm->GetOffset();
  }
  else
#endif
    pitch = bo.GetStride();

  if (pitch < CRenderTranslator::TranslateWidthToBytes(m_width, m_format) ||
      pitch > std::numeric_limits<EGLint>::max() || offset > std::numeric_limits<EGLint>::max())
    return false;
  std::array<CEGLImage::EglPlane, CEGLImage::MAX_NUM_PLANES> planes{};
  planes[0] = {bo.GetFd(), static_cast<int>(offset), static_cast<int>(pitch), bo.GetModifier()};

  CEGLImage::EglAttrs attribs;

  attribs.width = m_width;
  attribs.height = m_height;
  attribs.format = m_fourcc;
  attribs.planes = planes;

  return m_egl->CreateImage(attribs, m_renderNode);
}

void CRenderBufferDMA::DeleteTexture()
{
  if (glIsTexture(m_textureId))
    glDeleteTextures(1, &m_textureId);

  m_textureId = 0;
}
