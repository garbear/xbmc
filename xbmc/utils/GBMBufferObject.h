/*
 *  Copyright (C) 2005-2018 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#pragma once

#include "utils/BufferObject.h"

#include <memory>
#include <mutex>
#include <stdint.h>

#include "system_egl.h"

struct gbm_bo;
struct gbm_device;

class CGBMBufferObject : public CBufferObject
{
public:
  struct RenderDevice
  {
    std::shared_ptr<gbm_device> gbm;
    std::mutex transferMutex;
  };
  using Device = std::shared_ptr<RenderDevice>;

#if defined(HAVE_GBM)
  CGBMBufferObject();
#endif
  explicit CGBMBufferObject(Device device);
  static Device OpenRenderDevice(EGLDisplay display);
  uint8_t* Map(uint32_t transfer);
  void AllowReadback() { m_allowReadback = true; }
  bool IsSinglePlane() const;
  uint32_t GetExportPitch() const;
  uint32_t GetOffset() const;
  ~CGBMBufferObject() override;

  // Registration
  static std::unique_ptr<CBufferObject> Create();
  static void Register();

  // IBufferObject overrides via CBufferObject
  bool CreateBufferObject(uint32_t format, uint32_t width, uint32_t height) override;
  void DestroyBufferObject() override;
  uint8_t* GetMemory() override;
  void ReleaseMemory() override;
  std::string GetName() const override { return "CGBMBufferObject"; }

  // CBufferObject overrides
  uint64_t GetModifier() override;

private:
  bool m_allowReadback{false};
  Device m_ownedDevice;
  gbm_device* m_device{nullptr};
  gbm_bo* m_bo{nullptr};

  uint32_t m_width{0};
  uint32_t m_height{0};

  uint8_t* m_map{nullptr};
  void* m_map_data{nullptr};
};
