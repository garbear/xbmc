/*
 *  Copyright (C) 2026 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#pragma once

#include <atomic>
#include <chrono>
#include <optional>

namespace KODI::INPUT
{
// Pollers need the start of the current active interval to discard queued
// input across a focus or enable transition, even if both edges fell between polls.
class CInputActivity
{
public:
  using Clock = std::chrono::steady_clock;

  void SetActive(bool active)
  {
    if (!active)
      m_since.store(Clock::time_point::max());
    else
    {
      auto inactive = Clock::time_point::max();
      m_since.compare_exchange_strong(inactive, Clock::now());
    }
  }

  std::optional<Clock::time_point> ActiveSince() const
  {
    const auto since = m_since.load();
    if (since == Clock::time_point::max())
      return std::nullopt;
    return since;
  }

private:
  std::atomic<Clock::time_point> m_since{Clock::time_point::min()};
};
} // namespace KODI::INPUT
