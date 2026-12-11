/*
 *  Copyright (C) 2026 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#include "SampleStamp.h"

#include <atomic>

using namespace KODI::SPATIAL;

uint64_t KODI::SPATIAL::AllocateSourceId()
{
  static std::atomic_uint64_t next{1};
  return next.fetch_add(1, std::memory_order_relaxed);
}

bool SampleStamp::SameStream(const SampleStamp& other) const
{
  return source == other.source && continuity == other.continuity &&
         acquired.has_value() == other.acquired.has_value() &&
         (!acquired || (!acquired->clock.empty() && acquired->clock == other.acquired->clock &&
                        acquired->epoch == other.acquired->epoch));
}

std::optional<std::chrono::nanoseconds> SampleStamp::ElapsedSince(const SampleStamp& previous) const
{
  if (!SameStream(previous) || sequence <= previous.sequence)
    return std::nullopt;

  const auto dt =
      acquired ? acquired->ticks - previous.acquired->ticks
               : std::chrono::duration_cast<std::chrono::nanoseconds>(received - previous.received);

  if (dt <= dt.zero())
    return std::nullopt;

  return dt;
}
