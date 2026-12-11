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
/// @brief Allocate a process-local identity for one physical source connection.
uint64_t AllocateSourceId();

/*!
 * \brief Opaque frame identity. A revised origin or basis starts a new generation
 */
struct FrameId
{
  /// @brief Frame name within the owning context
  std::string name;

  /// @brief Owning context identifier
  uint64_t owner{};

  /// @brief Generation counter for the frame within the owning context
  uint64_t generation{};

  /// @brief Compare frame identities for equality, including generation
  bool operator==(const FrameId&) const = default;
};

/*!
 * \brief Acquisition time in the named clock and epoch.
 *
 * Comparing this time to local receipt requires an explicit clock mapping.
 */
struct AcquisitionTime
{
  /// @brief Clock name for the acquisition time
  std::string clock;

  /// @brief Epoch identifier within the clock
  uint64_t epoch{};

  /// @brief Ticks since the epoch
  std::chrono::nanoseconds ticks{};
};

/*!
 * \brief Observation identity and timing. Source IDs are stable for a connection within this process
 *
 * When acquisition time is unavailable, received is the local callback or poll time.
 */
struct SampleStamp
{
  /// @brief Source identifier for the observation
  uint64_t source{};

  /// @brief Sequence increases strictly within a source segment, even across clock or pose resets
  uint64_t sequence{};

  /// @brief Acquisition time of the observation, if available
  std::optional<AcquisitionTime> acquired;

  /// @brief Local receipt time of the observation
  std::chrono::steady_clock::time_point received;

  /// @brief Source segment, advanced when observations are lost
  uint64_t continuity{};

  /*!
   * \brief Check whether both stamps share a source, continuity segment, and time basis
   *
   * Both must either lack acquisition time or have the same nonempty clock name and epoch.
   *
   * \param other The other sample stamp to compare against
   *
   * \return True if both stamps share the same source, continuity segment, and time basis, false otherwise
   */
  bool SameStream(const SampleStamp& other) const;

  /*!
   * \brief Get the elapsed time since the previous observation in the same stream
   *
   * \param previous The previous sample stamp in the same stream
   *
   * \return The difference in acquisition times, or in receipt times if both stamps lack
   * acquisition time. Returns std::nullopt if SameStream() is false or either the sequence
   * or the chosen time fails to increase.
   */
  std::optional<std::chrono::nanoseconds> ElapsedSince(const SampleStamp& previous) const;
};

} // namespace KODI::SPATIAL
