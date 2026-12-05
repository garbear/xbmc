/*
 *  Copyright (C) 2005-2018 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#include "GBMBufferObject.h"

#include "BufferObjectFactory.h"
#if defined(HAVE_GBM)
#include "ServiceBroker.h"
#include "windowing/gbm/WinSystemGbmEGLContext.h"
#endif

#include <mutex>

#include <fcntl.h>
#include <gbm.h>
#include <unistd.h>

#include <EGL/eglext.h>

namespace
{
// GBM may use a shared driver transfer context to map different BOs.
std::mutex transferMutex;
} // namespace

#if defined(HAVE_GBM)
using namespace KODI::WINDOWING::GBM;

std::unique_ptr<CBufferObject> CGBMBufferObject::Create()
{
  return std::make_unique<CGBMBufferObject>();
}

void CGBMBufferObject::Register()
{
  CBufferObjectFactory::RegisterBufferObject(CGBMBufferObject::Create);
}

CGBMBufferObject::CGBMBufferObject()
{
  m_device =
      static_cast<CWinSystemGbmEGLContext*>(CServiceBroker::GetWinSystem())->GetGBMDevice().Get();
}

#endif

CGBMBufferObject::CGBMBufferObject(Device device)
  : m_ownedDevice(std::move(device)),
    m_device(m_ownedDevice.get())
{
}

CGBMBufferObject::Device CGBMBufferObject::OpenRenderDevice(EGLDisplay display)
{
#if defined(EGL_EXT_device_drm_render_node)
  const auto queryDisplay = reinterpret_cast<PFNEGLQUERYDISPLAYATTRIBEXTPROC>(
      eglGetProcAddress("eglQueryDisplayAttribEXT"));
  const auto queryDevice = reinterpret_cast<PFNEGLQUERYDEVICESTRINGEXTPROC>(
      eglGetProcAddress("eglQueryDeviceStringEXT"));
  EGLAttrib device{};
  if (!queryDisplay || !queryDevice || !queryDisplay(display, EGL_DEVICE_EXT, &device))
    return {};
  const char* path =
      queryDevice(reinterpret_cast<EGLDeviceEXT>(device), EGL_DRM_RENDER_NODE_FILE_EXT);
  const int fd = path ? open(path, O_RDWR | O_CLOEXEC) : -1;
  if (fd >= 0)
  {
    if (auto* gbm = gbm_create_device(fd))
    {
      return Device(gbm,
                    [fd](gbm_device* device)
                    {
                      gbm_device_destroy(device);
                      close(fd);
                    });
    }
    close(fd);
  }
#endif
  return {};
}

CGBMBufferObject::~CGBMBufferObject()
{
  ReleaseMemory();
  DestroyBufferObject();
}

bool CGBMBufferObject::CreateBufferObject(uint32_t format, uint32_t width, uint32_t height)
{
  if (m_fd >= 0)
    return true;

  m_width = width;
  m_height = height;

  if (!m_device)
    return false;

  m_bo = gbm_bo_create(m_device, m_width, m_height, format,
                       GBM_BO_USE_LINEAR | (m_ownedDevice ? GBM_BO_USE_RENDERING : 0));

  if (!m_bo)
    return false;

  m_fd = gbm_bo_get_fd(m_bo);
  if (m_fd < 0)
    DestroyBufferObject();
  return m_fd >= 0;
}

void CGBMBufferObject::DestroyBufferObject()
{
  if (m_fd >= 0)
    close(m_fd);

  if (m_bo)
    gbm_bo_destroy(m_bo);

  m_bo = nullptr;
  m_fd = -1;
}

uint8_t* CGBMBufferObject::GetMemory()
{
  return Map(GBM_BO_TRANSFER_WRITE);
}

uint8_t* CGBMBufferObject::Map(uint32_t transfer)
{
  std::unique_lock lock(transferMutex);
  if (m_bo)
    m_map = static_cast<uint8_t*>(
        gbm_bo_map(m_bo, 0, 0, m_width, m_height, transfer, &m_stride, &m_map_data));
  return m_map;
}

bool CGBMBufferObject::IsSinglePlane() const
{
#ifdef HAS_GBM_MODIFIERS
  return gbm_bo_get_plane_count(m_bo) == 1;
#else
  // The legacy GBM allocation API exposes one packed RGB plane.
  return true;
#endif
}

uint32_t CGBMBufferObject::GetExportPitch() const
{
  return gbm_bo_get_stride(m_bo);
}

uint32_t CGBMBufferObject::GetOffset() const
{
#ifdef HAS_GBM_MODIFIERS
  return gbm_bo_get_offset(m_bo, 0);
#else
  return 0;
#endif
}

void CGBMBufferObject::ReleaseMemory()
{
  if (m_bo && m_map)
  {
    std::unique_lock lock(transferMutex);
    gbm_bo_unmap(m_bo, m_map_data);
    m_map_data = nullptr;
    m_map = nullptr;
  }
}

uint64_t CGBMBufferObject::GetModifier()
{
#if defined(HAS_GBM_MODIFIERS)
  return gbm_bo_get_modifier(m_bo);
#else
  return 0;
#endif
}
