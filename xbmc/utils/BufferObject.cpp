/*
 *  Copyright (C) 2005-2020 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#include "BufferObject.h"

#include "BufferObjectFactory.h"
#include "utils/log.h"

#if defined(HAVE_LINUX_DMA_BUF)
#include <linux/dma-buf.h>
#include <sys/ioctl.h>
#endif

std::unique_ptr<CBufferObject> CBufferObject::GetBufferObject(bool needsCreateBySize)
{
  return CBufferObjectFactory::CreateBufferObject(needsCreateBySize);
}

int CBufferObject::GetFd()
{
  return m_fd;
}

uint32_t CBufferObject::GetStride()
{
  return m_stride;
}

uint64_t CBufferObject::GetModifier()
{
  return 0; // linear
}

namespace
{
bool Sync(int fd, bool start, bool readOnly)
{
#if defined(HAVE_LINUX_DMA_BUF)
  dma_buf_sync sync{};
  sync.flags = (start ? DMA_BUF_SYNC_START : DMA_BUF_SYNC_END) |
               (readOnly ? DMA_BUF_SYNC_READ : DMA_BUF_SYNC_RW);
  int result;
  do
    result = ioctl(fd, DMA_BUF_IOCTL_SYNC, &sync);
  while (result < 0 && (errno == EINTR || errno == EAGAIN));
  if (result < 0)
  {
    CLog::LogF(LOGERROR, "DMA_BUF_IOCTL_SYNC failed: {}", strerror(errno));
    return false;
  }
#endif
  return true;
}
} // namespace

bool CBufferObject::SyncStart(bool readOnly)
{
  return Sync(m_fd, true, readOnly);
}

bool CBufferObject::SyncEnd(bool readOnly)
{
  return Sync(m_fd, false, readOnly);
}
