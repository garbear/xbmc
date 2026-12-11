/*
 *  Copyright (C) 2026 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#pragma once

#include "spatial/imu/ImuCalibration.h"
#include "spatial/imu/ImuSample.h"

namespace KODI::SPATIAL
{
/*! \brief Measure one three-second window. Discard the object to cancel or retry. */
class CStationaryImuCalibration
{
public:
  void Update(const ImuSample& sample, const Quaternion& sensorToBody = {});

  double Progress() const;
  bool IsStable() const { return m_stable; }
  const std::optional<StationaryImuMeasurement>& Result() const { return m_result; }

private:
  struct Measurements
  {
    void Add(const PoseVector& value, unsigned int count);
    PoseVector mean{};
    double squaredDeviation{};
  };

  bool m_stable{true};
  std::chrono::nanoseconds m_elapsed{};
  std::optional<SampleStamp> m_previous;
  unsigned int m_count{};
  Measurements m_force;
  Measurements m_rate;
  PoseVector m_initialForce{};
  PoseVector m_initialRate{};
  std::optional<StationaryImuMeasurement> m_result;
};
} // namespace KODI::SPATIAL
