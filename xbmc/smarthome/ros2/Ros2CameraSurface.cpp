/*
 *  Copyright (C) 2026 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#include "Ros2CameraSurface.h"

#include "cores/RetroPlayer/rendering/RPRenderManager.h"
#include "utils/ScopeGuard.h"
#include "utils/log.h"

#include "system_gl.h"

extern "C"
{
#include <libavutil/error.h>
#include <libavutil/frame.h>
}

using namespace KODI;
using namespace SMART_HOME;

namespace
{
constexpr const char* VERTEX_SHADER = R"(
out vec2 uv;
void main()
{
  uv = vec2((gl_VertexID << 1) & 2, gl_VertexID & 2);
  gl_Position = vec4(uv * 2.0 - 1.0, 0.0, 1.0);
})";
GLuint CreateProgram(const char* version, const char* fragmentShader)
{
  const GLuint program = glCreateProgram();
  for (const auto& [type, source] :
       {std::pair{GL_VERTEX_SHADER, VERTEX_SHADER}, std::pair{GL_FRAGMENT_SHADER, fragmentShader}})
  {
    const GLuint shader = glCreateShader(type);
    const char* sources[] = {version, source};
    glShaderSource(shader, 2, sources, nullptr);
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

CRos2CameraSurface::CRos2CameraSurface(RETRO::CRPRenderManager& manager,
                                       bool embedded,
                                       const char* shaderVersion,
                                       const char* rawShader,
                                       const char* importedShader)
  : m_manager(manager),
    m_embedded(embedded),
    m_shaderVersion(shaderVersion),
    m_rawShader(rawShader),
    m_importedShader(importedShader)
{
}

void CRos2CameraSurface::Close()
{
  if (m_context)
  {
    if (m_manager.BeginClientFrame())
    {
      DeleteTextures();
      glDeleteProgram(m_program);
      glDeleteTextures(1, &m_rawTexture);
      glDeleteVertexArrays(1, &m_vao);
      m_manager.EndClientFrame();
    }
    m_manager.DestroyContext();
  }
}

bool CRos2CameraSurface::SupportsRaw(const AVFrame& frame)
{
  switch (frame.format)
  {
    case AV_PIX_FMT_RGB24:
    case AV_PIX_FMT_BGR24:
    case AV_PIX_FMT_GRAY8:
      return true;
    case AV_PIX_FMT_GRAY16LE:
    case AV_PIX_FMT_GRAY16BE:
      return frame.linesize[0] % 2 == 0;
    default:
      return false;
  }
}

void CRos2CameraSurface::UploadRaw(const AVFrame& frame,
                                   int width,
                                   unsigned int storage,
                                   unsigned int format,
                                   unsigned int type,
                                   int bytesPerTexel)
{
  glActiveTexture(GL_TEXTURE0);
  if (!m_rawTexture)
    glGenTextures(1, &m_rawTexture);
  glBindTexture(GL_TEXTURE_2D, m_rawTexture);
  if (width != m_rawWidth || frame.height != m_rawHeight || storage != m_rawStorage)
  {
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexImage2D(GL_TEXTURE_2D, 0, storage, width, frame.height, 0, format, type, nullptr);
    m_rawWidth = width;
    m_rawHeight = frame.height;
    m_rawStorage = storage;
  }
  const int stride = frame.linesize[0];
  const int alignment = stride % 4 == 0 ? 4 : (stride % 2 == 0 ? 2 : 1);
  glPixelStorei(GL_UNPACK_ALIGNMENT, alignment);
  if (stride % bytesPerTexel < alignment)
  {
    glPixelStorei(GL_UNPACK_ROW_LENGTH, stride / bytesPerTexel);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, width, frame.height, format, type, frame.data[0]);
    glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
  }
  else
  {
    // Upload rows separately when neither a whole texel nor alignment accounts for padding.
    for (int y = 0; y < frame.height; ++y)
      glTexSubImage2D(GL_TEXTURE_2D, 0, 0, y, width, 1, format, type,
                      frame.data[0] + static_cast<size_t>(y) * stride);
  }
}

int CRos2CameraSurface::Draw(const AVFrame& frame, unsigned int whitePoint)
{
  if (!m_context)
  {
    RETRO::HwContextProperties properties;
    properties.versionMajor = 3;
    properties.embedded = m_embedded;
    properties.coreProfile = !m_embedded;
    properties.versionMinor = m_embedded ? 0 : 2;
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
  const bool raw = SupportsRaw(frame);
  if (!m_program)
  {
    glGenVertexArrays(1, &m_vao);
    m_program = CreateProgram(m_shaderVersion, raw ? m_rawShader : m_importedShader);
    if (!m_program)
      return AVERROR(ENOSYS);
  }
  const GLuint fbo =
      static_cast<GLuint>(m_manager.GetCurrentFramebuffer(frame.width, frame.height));
  if (!fbo)
    return AVERROR(EIO);
  glBindFramebuffer(GL_FRAMEBUFFER, fbo);
  glViewport(0, 0, frame.width, frame.height);
  glUseProgram(m_program);
  glBindVertexArray(m_vao);
  if (raw)
    BindRaw(frame, whitePoint);
  else
  {
    const int result = BindSurface(frame);
    if (result < 0)
      return result;
  }
  glDrawArrays(GL_TRIANGLES, 0, 3);
  if (!raw)
  {
    // The decoder can reuse the source surface when the AVFrame reference is released.
    glFinish();
    ReleaseImage();
  }
  const GLenum error = glGetError();
  if (error != GL_NO_ERROR)
    return AVERROR(EIO);
  return m_manager.RenderFrame(frame.width, frame.height, 0.0f, 0) ? 1 : 0;
}
