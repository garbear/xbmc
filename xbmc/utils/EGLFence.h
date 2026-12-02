/*
 *  Copyright (C) 2017-2018 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#pragma once

#include "system_egl.h"

#include <EGL/eglext.h>

namespace KODI
{
namespace UTILS
{
namespace EGL
{

class CEGLDrawFence
{
public:
  explicit CEGLDrawFence(EGLDisplay display);
  ~CEGLDrawFence();
  CEGLDrawFence(const CEGLDrawFence&) = delete;
  CEGLDrawFence& operator=(const CEGLDrawFence&) = delete;
  bool IsSupported() const { return m_create && m_wait && m_destroy; }
  bool Insert();
  bool Wait();

private:
  void Reset();
  EGLDisplay m_display;
  PFNEGLWAITSYNCKHRPROC m_serverWait{nullptr};
  EGLSyncKHR m_fence{EGL_NO_SYNC_KHR};
  PFNEGLCREATESYNCKHRPROC m_create{nullptr};
  PFNEGLCLIENTWAITSYNCKHRPROC m_wait{nullptr};
  PFNEGLDESTROYSYNCKHRPROC m_destroy{nullptr};
};

class CEGLFence
{
public:
  explicit CEGLFence(EGLDisplay display);
  CEGLFence(CEGLFence const& other) = delete;
  CEGLFence& operator=(CEGLFence const& other) = delete;

  void CreateFence();
  void DestroyFence();
  bool IsSignaled();

#if defined(EGL_ANDROID_native_fence_sync) && defined(EGL_KHR_fence_sync)
  void CreateKMSFence(int fd);
  void CreateGPUFence();
  EGLint FlushFence();
  void WaitSyncGPU();
  void WaitSyncCPU();
#endif

private:
  EGLDisplay m_display{nullptr};
  EGLSyncKHR m_fence{nullptr};

  PFNEGLCREATESYNCKHRPROC m_eglCreateSyncKHR{nullptr};
  PFNEGLDESTROYSYNCKHRPROC m_eglDestroySyncKHR{nullptr};
  PFNEGLGETSYNCATTRIBKHRPROC m_eglGetSyncAttribKHR{nullptr};

#if defined(EGL_ANDROID_native_fence_sync) && defined(EGL_KHR_fence_sync)
  EGLSyncKHR CreateFence(int fd);

  EGLSyncKHR m_gpuFence{EGL_NO_SYNC_KHR};
  EGLSyncKHR m_kmsFence{EGL_NO_SYNC_KHR};

  PFNEGLDUPNATIVEFENCEFDANDROIDPROC m_eglDupNativeFenceFDANDROID{nullptr};
  PFNEGLCLIENTWAITSYNCKHRPROC m_eglClientWaitSyncKHR{nullptr};
  PFNEGLWAITSYNCKHRPROC m_eglWaitSyncKHR{nullptr};
#endif
};

}
}
}
