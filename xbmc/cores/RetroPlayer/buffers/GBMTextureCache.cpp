/*
 *  Copyright (C) 2026 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#include "GBMTextureCache.h"

#include "ServiceBroker.h"
#include "messaging/ApplicationMessenger.h"
#include "utils/EGLUtils.h"

using namespace KODI::RETRO;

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
