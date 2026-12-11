/*
 *  Copyright (C) 2026 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#include "Ros2CameraSurface.h"
#include "cores/VideoPlayer/VideoRenderers/HwDecRender/VaapiEGL.h"
#include "cores/VideoPlayer/VideoRenderers/VideoShaders/ConversionMatrix.h"

extern "C"
{
#include <libavutil/error.h>
#include <libavutil/frame.h>
#include <libavutil/hwcontext.h>
#include <libavutil/hwcontext_vaapi.h>
}

#include <bit>

using namespace KODI;
using namespace SMART_HOME;

namespace
{
constexpr const char* RAW_FRAGMENT_SHADER = R"(
uniform sampler2D camera;
uniform int channels;
uniform float gain;
out vec4 color;
void main()
{
  ivec2 p = ivec2(gl_FragCoord.xy);
  if (channels == 1)
    color = vec4(vec3(min(texelFetch(camera, p, 0).r * gain, 1.0)), 1.0);
  else
  {
    p.x *= 3;
    vec3 rgb = vec3(texelFetch(camera, p, 0).r,
                    texelFetch(camera, p + ivec2(1, 0), 0).r,
                    texelFetch(camera, p + ivec2(2, 0), 0).r);
    color = vec4(channels == 3 ? rgb : rgb.bgr, 1.0);
  }
})";
constexpr const char* FRAGMENT_SHADER = R"(
uniform sampler2D luma;
uniform sampler2D chroma;
uniform mat4 yuvMatrix;
in vec2 uv;
out vec4 color;
void main()
{
  color = vec4((yuvMatrix * vec4(texture(luma, uv).r, texture(chroma, uv).rg, 1.0)).rgb, 1.0);
})";

class CRos2CameraSurfaceOpenGL final : public CRos2CameraSurface
{
public:
  explicit CRos2CameraSurfaceOpenGL(RETRO::CRPRenderManager& manager)
    : CRos2CameraSurface(manager, false, "#version 150\n", RAW_FRAGMENT_SHADER, FRAGMENT_SHADER)
  {
  }
  ~CRos2CameraSurfaceOpenGL() override { Close(); }

private:
  void BindRaw(const AVFrame& frame, unsigned int whitePoint) override;
  int BindSurface(const AVFrame& frame) override;
  void DeleteTextures() override
  {
    if (m_textures)
      m_textures->ReleaseAll();
  }
  std::unique_ptr<VAAPI::CVaapiTexturePool> m_textures;
  std::unique_ptr<CConvertMatrix> m_matrix;
};
} // namespace

std::unique_ptr<CRos2CameraSurface> CRos2CameraSurface::Create(RETRO::CRPRenderManager& manager)
{
  return std::make_unique<CRos2CameraSurfaceOpenGL>(manager);
}

bool CRos2CameraSurface::Supports(const AVFrame& frame)
{
  if (frame.format != AV_PIX_FMT_VAAPI || !frame.hw_frames_ctx)
    return false;
  const auto* frames = reinterpret_cast<const AVHWFramesContext*>(frame.hw_frames_ctx->data);
  return frames->sw_format == AV_PIX_FMT_NV12 || frames->sw_format == AV_PIX_FMT_P010;
}

void CRos2CameraSurfaceOpenGL::BindRaw(const AVFrame& frame, unsigned int whitePoint)
{
  const bool gray16 = frame.format == AV_PIX_FMT_GRAY16LE || frame.format == AV_PIX_FMT_GRAY16BE;
  const bool color = frame.format == AV_PIX_FMT_BGR24 || frame.format == AV_PIX_FMT_RGB24;
  // Upload packed RGB as bytes so the GL driver needn't expand each pixel to four channels.
  const int width = color ? frame.width * 3 : frame.width;
  const GLenum storage = gray16 ? GL_R16 : GL_R8;
  const GLenum type = gray16 ? GL_UNSIGNED_SHORT : GL_UNSIGNED_BYTE;
  const bool nativeBigEndian = std::endian::native == std::endian::big;
  glPixelStorei(GL_UNPACK_SWAP_BYTES,
                gray16 && ((frame.format == AV_PIX_FMT_GRAY16BE) != nativeBigEndian));
  UploadRaw(frame, width, storage, GL_RED, type, gray16 ? 2 : 1);
  glPixelStorei(GL_UNPACK_SWAP_BYTES, GL_FALSE);
  glUniform1i(glGetUniformLocation(m_program, "channels"),
              frame.format == AV_PIX_FMT_BGR24 ? -3 : (color ? 3 : 1));
  glUniform1f(glGetUniformLocation(m_program, "gain"), gray16 ? 65535.0f / whitePoint : 1.0f);
}

int CRos2CameraSurfaceOpenGL::BindSurface(const AVFrame& frame)
{
  if (!m_textures)
  {
    VAAPI::InteropInfo interop{};
    interop.eglDisplay = eglGetCurrentDisplay();
    interop.textureTarget = GL_TEXTURE_2D;
    interop.eglCreateImageKHR =
        reinterpret_cast<PFNEGLCREATEIMAGEKHRPROC>(eglGetProcAddress("eglCreateImageKHR"));
    interop.eglDestroyImageKHR =
        reinterpret_cast<PFNEGLDESTROYIMAGEKHRPROC>(eglGetProcAddress("eglDestroyImageKHR"));
    interop.glEGLImageTargetTexture2DOES = reinterpret_cast<PFNGLEGLIMAGETARGETTEXTURE2DOESPROC>(
        eglGetProcAddress("glEGLImageTargetTexture2DOES"));
    if (!interop.eglCreateImageKHR || !interop.eglDestroyImageKHR ||
        !interop.glEGLImageTargetTexture2DOES)
      return AVERROR(ENOSYS);
    m_textures = std::make_unique<VAAPI::CVaapiTexturePool>();
    m_textures->Init(interop);
    m_matrix = std::make_unique<CConvertMatrix>();
    glUniform1i(glGetUniformLocation(m_program, "chroma"), 1);
  }
  const auto* frames = reinterpret_cast<const AVHWFramesContext*>(frame.hw_frames_ctx->data);
  const auto* device = static_cast<const AVVAAPIDeviceContext*>(frames->device_ctx->hwctx);
  const auto id = static_cast<VASurfaceID>(reinterpret_cast<uintptr_t>(frame.data[3]));
  auto* textures = m_textures->Get(device->display, id, {frame.width, frame.height});
  if (!textures || !textures->GetTextureY() || !textures->GetTextureVU())
    return AVERROR(EIO);
  for (auto [unit, texture] : {std::pair{GL_TEXTURE0, textures->GetTextureY()},
                               std::pair{GL_TEXTURE1, textures->GetTextureVU()}})
  {
    glActiveTexture(unit);
    glBindTexture(GL_TEXTURE_2D, texture);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  }
  const auto space =
      frame.colorspace != AVCOL_SPC_UNSPECIFIED
          ? frame.colorspace
          : (frame.width > 1024 || frame.height >= 600 ? AVCOL_SPC_BT709 : AVCOL_SPC_SMPTE170M);
  auto matrix = m_matrix->SetSourceColorSpace(space)
                    .SetSourceBitDepth(frames->sw_format == AV_PIX_FMT_P010 ? 10 : 8)
                    .SetSourceLimitedRange(frame.color_range != AVCOL_RANGE_JPEG)
                    .GetYuvMat();
  glUniformMatrix4fv(glGetUniformLocation(m_program, "yuvMatrix"), 1, GL_FALSE, matrix.ToRaw());
  return 0;
}
