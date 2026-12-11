/*
 *  Copyright (C) 2026 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#pragma once

#include <memory>

struct AVFrame;
namespace KODI::RETRO
{
class CRPRenderManager;
}

namespace KODI::SMART_HOME
{
class CRos2CameraSurface
{
public:
  static std::unique_ptr<CRos2CameraSurface> Create(RETRO::CRPRenderManager& manager);
  virtual ~CRos2CameraSurface() = default;
  static bool Supports(const AVFrame& frame);
  static bool SupportsRaw(const AVFrame& frame);
  // A positive result means RetroPlayer captured the frame, zero means it skipped it.
  int Draw(const AVFrame& frame, unsigned int whitePoint = 0);

protected:
  CRos2CameraSurface(RETRO::CRPRenderManager& manager,
                     bool embedded,
                     const char* shaderVersion,
                     const char* rawShader,
                     const char* importedShader);

  // Call from the derived destructor while its imported textures are still available.
  void Close();
  void UploadRaw(const AVFrame& frame,
                 int width,
                 unsigned int storage,
                 unsigned int format,
                 unsigned int type,
                 int bytesPerTexel);
  unsigned int m_program{};

private:
  virtual void BindRaw(const AVFrame& frame, unsigned int whitePoint) = 0;
  virtual int BindSurface(const AVFrame& frame) = 0;
  virtual void ReleaseImage() {}
  virtual void DeleteTextures() = 0;

  RETRO::CRPRenderManager& m_manager;
  const bool m_embedded;
  const char* const m_shaderVersion;
  const char* const m_rawShader;
  const char* const m_importedShader;
  unsigned int m_rawTexture{};
  int m_rawWidth{};
  int m_rawHeight{};
  unsigned int m_rawStorage{};
  unsigned int m_vao{};
  bool m_context{false};
};
} // namespace KODI::SMART_HOME
