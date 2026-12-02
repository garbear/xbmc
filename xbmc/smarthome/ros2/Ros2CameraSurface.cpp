/*
 *  Copyright (C) 2026 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#include "Ros2CameraSurface.h"

#include "cores/RetroPlayer/rendering/RPRenderManager.h"
#include "utils/EGLImage.h"
#include "utils/ScopeGuard.h"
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
constexpr const char* VERTEX_SHADER = R"(#version 300 es
out vec2 uv;
void main()
{
  uv = vec2((gl_VertexID << 1) & 2, gl_VertexID & 2);
  gl_Position = vec4(uv * 2.0 - 1.0, 0.0, 1.0);
})";
constexpr const char* FRAGMENT_SHADER = R"(#version 300 es
#extension GL_OES_EGL_image_external_essl3 : require
precision mediump float;
uniform samplerExternalOES camera;
in vec2 uv;
out vec4 color;
void main()
{
  color = vec4(texture(camera, uv).rgb, 1.0);
})";

GLuint CreateProgram()
{
  const GLuint program = glCreateProgram();
  for (const auto& [type, source] :
       {std::pair{GL_VERTEX_SHADER, VERTEX_SHADER}, std::pair{GL_FRAGMENT_SHADER, FRAGMENT_SHADER}})
  {
    const GLuint shader = glCreateShader(type);
    glShaderSource(shader, 1, &source, nullptr);
    glCompileShader(shader);
    glAttachShader(program, shader);
    glDeleteShader(shader);
  }
  glLinkProgram(program);
  GLint linked{};
  glGetProgramiv(program, GL_LINK_STATUS, &linked);
  if (!linked)
  {
    char log[512]{};
    glGetProgramInfoLog(program, sizeof(log), nullptr, log);
    CLog::Log(LOGWARNING, "ROS2 Video: external texture shader failed: {}", log);
    glDeleteProgram(program);
    return 0;
  }
  return program;
}
} // namespace

CRos2CameraSurface::CRos2CameraSurface(RETRO::CRPRenderManager& manager) : m_manager(manager)
{
}

CRos2CameraSurface::~CRos2CameraSurface()
{
  if (m_context)
  {
    if (m_manager.BeginClientFrame())
    {
      glDeleteProgram(m_program);
      glDeleteTextures(1, &m_texture);
      m_manager.EndClientFrame();
    }
    m_manager.DestroyContext();
  }
}

int CRos2CameraSurface::Draw(const AVFrame& frame)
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

  if (!m_context)
  {
    RETRO::HwContextProperties properties;
    properties.versionMajor = 3;
    properties.embedded = true;
    properties.bottomLeftOrigin = false;
    if (!m_manager.CreateContext(properties))
      return AVERROR(ENOSYS);
    m_context = true;
    if (!m_manager.Create(frame.width, frame.height) ||
        !m_manager.Configure(AV_PIX_FMT_NONE, frame.width, frame.height, 0.0f, frame.width,
                             frame.height))
      return AVERROR(EIO);
  }
  if (!m_manager.BeginClientFrame())
    return AVERROR(EIO);
  const UTILS::CScopeGuard<RETRO::CRPRenderManager*, nullptr, void(RETRO::CRPRenderManager*)> end(
      [](auto* manager) { manager->EndClientFrame(); }, &m_manager);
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
    m_program = CreateProgram();
    if (!m_program)
      return AVERROR(ENOSYS);
    glGenTextures(1, &m_texture);
  }

  const GLuint fbo =
      static_cast<GLuint>(m_manager.GetCurrentFramebuffer(frame.width, frame.height));
  if (!fbo || !m_image->CreateImage(attrs))
    return AVERROR(EIO);
  glBindFramebuffer(GL_FRAMEBUFFER, fbo);
  glViewport(0, 0, frame.width, frame.height);
  glUseProgram(m_program);
  glActiveTexture(GL_TEXTURE0);
  glBindTexture(GL_TEXTURE_EXTERNAL_OES, m_texture);
  glTexParameteri(GL_TEXTURE_EXTERNAL_OES, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_EXTERNAL_OES, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_EXTERNAL_OES, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_EXTERNAL_OES, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  m_image->UploadImage(GL_TEXTURE_EXTERNAL_OES);
  glDrawArrays(GL_TRIANGLES, 0, 3);
  // The decoder can requeue this V4L2 buffer as soon as the callback returns.
  glFinish();
  const GLenum error = glGetError();
  m_image->DestroyImage();
  if (error != GL_NO_ERROR)
    return AVERROR(EIO);
  return m_manager.RenderFrame(frame.width, frame.height, 0.0f, 0) ? 1 : 0;
}
