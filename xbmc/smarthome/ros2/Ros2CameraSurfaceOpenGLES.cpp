/*
 *  Copyright (C) 2026 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#include "Ros2CameraSurface.h"
#include "utils/EGLImage.h"
#include "utils/log.h"

extern "C"
{
#include <libavutil/error.h>
#include <libavutil/frame.h>
#include <libavutil/hwcontext_drm.h>
}

#include <limits>
#include <stdexcept>

using namespace KODI;
using namespace SMART_HOME;

namespace
{
constexpr const char* RAW_FRAGMENT_SHADER = R"(
precision highp float;
precision highp int;
uniform highp sampler2D camera;
uniform bool bgr;
uniform vec2 grayWeights;
out vec4 color;
void main()
{
  vec3 pixel = texelFetch(camera, ivec2(gl_FragCoord.xy), 0).rgb;
  if (grayWeights.x != 0.0)
    color = vec4(vec3(min(dot(pixel.rg, grayWeights), 1.0)), 1.0);
  else
    color = vec4(bgr ? pixel.bgr : pixel, 1.0);
})";
constexpr const char* FRAGMENT_SHADER = R"(
#extension GL_OES_EGL_image_external_essl3 : require
precision mediump float;
uniform samplerExternalOES camera;
in vec2 uv;
out vec4 color;
void main()
{
  color = vec4(texture(camera, uv).rgb, 1.0);
})";
class CRos2CameraSurfaceOpenGLES final : public CRos2CameraSurface
{
public:
  explicit CRos2CameraSurfaceOpenGLES(RETRO::CRPRenderManager& manager)
    : CRos2CameraSurface(manager, true, "#version 300 es\n", RAW_FRAGMENT_SHADER, FRAGMENT_SHADER)
  {
  }
  ~CRos2CameraSurfaceOpenGLES() override { Close(); }

private:
  void BindRaw(const AVFrame& frame, unsigned int whitePoint) override;
  int BindSurface(const AVFrame& frame) override;
  void ReleaseImage() override { m_image->DestroyImage(); }
  void DeleteTextures() override { glDeleteTextures(1, &m_texture); }
  std::unique_ptr<CEGLImage> m_image;
  unsigned int m_texture{};
};
} // namespace

std::unique_ptr<CRos2CameraSurface> CRos2CameraSurface::Create(RETRO::CRPRenderManager& manager)
{
  return std::make_unique<CRos2CameraSurfaceOpenGLES>(manager);
}

bool CRos2CameraSurface::Supports(const AVFrame& frame)
{
  return frame.format == AV_PIX_FMT_DRM_PRIME;
}

void CRos2CameraSurfaceOpenGLES::BindRaw(const AVFrame& frame, unsigned int whitePoint)
{
  const bool color = frame.format == AV_PIX_FMT_RGB24 || frame.format == AV_PIX_FMT_BGR24;
  const bool gray16 = frame.format == AV_PIX_FMT_GRAY16LE || frame.format == AV_PIX_FMT_GRAY16BE;
  float redWeight = 0.0f, greenWeight = 0.0f;
  if (color)
    UploadRaw(frame, frame.width, GL_RGB8, GL_RGB, GL_UNSIGNED_BYTE, 3);
  else if (gray16)
  {
    // GLES 3.0 supports RG8 on every device. Keep the source bytes in wire order.
    UploadRaw(frame, frame.width, GL_RG8, GL_RG, GL_UNSIGNED_BYTE, 2);
    const float scale = 255.0f / whitePoint;
    const bool bigEndian = frame.format == AV_PIX_FMT_GRAY16BE;
    redWeight = scale * (bigEndian ? 256.0f : 1.0f);
    greenWeight = scale * (bigEndian ? 1.0f : 256.0f);
  }
  else
  {
    UploadRaw(frame, frame.width, GL_R8, GL_RED, GL_UNSIGNED_BYTE, 1);
    redWeight = 1.0f;
  }
  glUniform2f(glGetUniformLocation(m_program, "grayWeights"), redWeight, greenWeight);
  glUniform1i(glGetUniformLocation(m_program, "bgr"), frame.format == AV_PIX_FMT_BGR24);
}

int CRos2CameraSurfaceOpenGLES::BindSurface(const AVFrame& frame)
{
  const auto* drm = reinterpret_cast<const AVDRMFrameDescriptor*>(frame.data[0]);
  if (!drm || drm->nb_layers != 1 || drm->layers[0].nb_planes <= 0 ||
      drm->layers[0].nb_planes > CEGLImage::MAX_NUM_PLANES)
    return AVERROR(ENOSYS);

  CEGLImage::EglAttrs attrs;
  attrs.width = frame.width;
  attrs.height = frame.height;
  attrs.format = drm->layers[0].format;
  attrs.colorRange =
      frame.color_range == AVCOL_RANGE_JPEG ? EGL_YUV_FULL_RANGE_EXT : EGL_YUV_NARROW_RANGE_EXT;
  switch (frame.colorspace)
  {
    case AVCOL_SPC_BT709:
      attrs.colorSpace = EGL_ITU_REC709_EXT;
      break;
    case AVCOL_SPC_BT2020_NCL:
    case AVCOL_SPC_BT2020_CL:
      attrs.colorSpace = EGL_ITU_REC2020_EXT;
      break;
    case AVCOL_SPC_UNSPECIFIED:
      attrs.colorSpace =
          frame.width > 1024 || frame.height >= 600 ? EGL_ITU_REC709_EXT : EGL_ITU_REC601_EXT;
      break;
    default:
      attrs.colorSpace = EGL_ITU_REC601_EXT;
      break;
  }
  for (int p = 0; p < drm->layers[0].nb_planes; ++p)
  {
    const auto& plane = drm->layers[0].planes[p];
    if (plane.object_index < 0 || plane.object_index >= drm->nb_objects || plane.pitch <= 0 ||
        plane.offset < 0 || plane.pitch > std::numeric_limits<EGLint>::max() ||
        plane.offset > std::numeric_limits<EGLint>::max())
      return AVERROR_INVALIDDATA;
    const auto& object = drm->objects[plane.object_index];
    attrs.planes[p] = {object.fd, static_cast<int>(plane.offset), static_cast<int>(plane.pitch),
                       object.format_modifier};
  }

  if (!m_image)
  {
    try
    {
      m_image = std::make_unique<CEGLImage>(eglGetCurrentDisplay());
    }
    catch (const std::runtime_error& e)
    {
      CLog::Log(LOGWARNING, "ROS2 Video: EGL DMA-BUF import unavailable: {}", e.what());
      return AVERROR(ENOSYS);
    }
    glGenTextures(1, &m_texture);
  }

  if (!m_image->CreateImage(attrs))
    return AVERROR(EIO);
  glActiveTexture(GL_TEXTURE0);
  glBindTexture(GL_TEXTURE_EXTERNAL_OES, m_texture);
  glTexParameteri(GL_TEXTURE_EXTERNAL_OES, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_EXTERNAL_OES, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_EXTERNAL_OES, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_EXTERNAL_OES, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  m_image->UploadImage(GL_TEXTURE_EXTERNAL_OES);
  return 0;
}
