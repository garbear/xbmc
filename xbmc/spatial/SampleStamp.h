/*
 *  Copyright (C) 2026 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#pragma once

#include <chrono>
#include <cstdint>
#include <optional>
#include <string>

namespace KODI::SPATIAL
{
/*! \brief Opaque frame identity. A revised origin or basis starts a new generation. */
struct FrameId
{
  std::string name;
  uint64_t owner{};
  uint64_t generation{};
  bool operator==(const FrameId&) const = default;
};

/*!
 * \brief Acquisition time in the named clock and epoch.
 * Comparing this time to local receipt requires an explicit clock mapping.
 */
struct AcquisitionTime
{
  std::string clock;
  uint64_t epoch{};
  std::chrono::nanoseconds ticks{};
};

/*!
 * \brief Observation identity and timing. Source IDs are stable for a connection within this process.
 * When acquisition time is unavailable, received is the local callback or poll time.
 */
struct SampleStamp
{
  uint64_t source{};
  uint64_t sequence{}; // Increasing within a source segment, independent of clock or pose resets
  std::optional<AcquisitionTime> acquired;
  std::chrono::steady_clock::time_point received;
  uint64_t continuity{}; // Source segment, advanced when observations are lost

  /*! \brief Check identity and acquisition clock before reusing a consumer's history. */
  bool SameStream(const SampleStamp& other) const;
  /*! \brief Positive interval for ordered observations in the same stream and clock epoch. */
  std::optional<std::chrono::nanoseconds> ElapsedSince(const SampleStamp& previous) const;
};

} // namespace KODI::SPATIAL
