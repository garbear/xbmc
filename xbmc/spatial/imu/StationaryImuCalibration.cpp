/*
 *  Copyright (C) 2026 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#include "StationaryImuCalibration.h"

#include "spatial/Gravity.h"

#include <algorithm>
#include <cmath>

using namespace KODI::SPATIAL;
using namespace std::chrono_literals;

namespace
{
constexpr auto COLLECTION_TIME = 3s;

// Limits apply only while the user confirms that the sensor is at rest.
constexpr double MAX_FORCE_DELTA = 0.6; // m/s²
constexpr double MAX_FORCE_RMS = 0.15; // m/s²
constexpr double MAX_RATE = 0.35; // rad/s
constexpr double MAX_RATE_DELTA = 0.08; // rad/s
constexpr double MAX_RATE_RMS = 0.025; // rad/s

double Distance(const PoseVector& a, const PoseVector& b)
{
  return std::hypot(a[0] - b[0], a[1] - b[1], a[2] - b[2]);
}
} // namespace

bool StationaryImuMeasurement::ValidSensorStatistics(const PoseVector& gyroBias,
                                                     double accelerometerNoise,
                                                     double gyroNoise)
{
  return std::ranges::all_of(gyroBias, [](double rate) { return std::isfinite(rate); }) &&
         Distance(gyroBias, {}) <= MAX_RATE && accelerometerNoise >= 0.0 &&
         accelerometerNoise <= MAX_FORCE_RMS && gyroNoise >= 0.0 && gyroNoise <= MAX_RATE_RMS;
}

void CStationaryImuCalibration::Measurements::Add(const PoseVector& value, unsigned int count)
{
  for (size_t i = 0; i < value.size(); ++i)
  {
    const double delta = value[i] - mean[i];
    mean[i] += delta / count;
    squaredDeviation += delta * (value[i] - mean[i]);
  }
}

double CStationaryImuCalibration::Progress() const
{
  return std::chrono::duration<double>(m_elapsed) / COLLECTION_TIME;
}

void CStationaryImuCalibration::Update(const ImuSample& sample, const Quaternion& sensorToBody)
{
  if (m_elapsed == COLLECTION_TIME)
    return;

  if (m_previous)
  {
    const auto dt = sample.stamp.ElapsedSince(*m_previous);
    if (!sample.stamp.SameStream(*m_previous) || (dt && *dt > 250ms))
    {
      m_elapsed = COLLECTION_TIME;
      m_stable = false;
      return;
    }
    if (!dt)
      return;

    m_elapsed = std::min<std::chrono::nanoseconds>(m_elapsed + *dt, COLLECTION_TIME);
  }
  m_previous = sample.stamp;

  if (!sample.specificForce || !sample.angularRate)
    m_stable = false;
  if (!m_stable)
    return;

  const auto& force = *sample.specificForce;
  const auto& rate = *sample.angularRate;
  if (m_count == 0)
  {
    m_initialForce = force;
    m_initialRate = rate;
  }

  ++m_count;
  m_force.Add(force, m_count);
  m_rate.Add(rate, m_count);
  m_stable = std::abs(Distance(force, {}) - GRAVITY) <= 0.04 * GRAVITY &&
             Distance(force, m_initialForce) <= MAX_FORCE_DELTA && Distance(rate, {}) <= MAX_RATE &&
             Distance(rate, m_initialRate) <= MAX_RATE_DELTA &&
             m_force.squaredDeviation <= m_count * MAX_FORCE_RMS * MAX_FORCE_RMS &&
             m_rate.squaredDeviation <= m_count * MAX_RATE_RMS * MAX_RATE_RMS;

  if (m_elapsed == COLLECTION_TIME && m_stable)
  {
    PoseVector up = sensorToBody.Rotate(m_force.mean);
    const double magnitude = Distance(up, {});
    for (double& component : up)
      component /= magnitude;

    m_result =
        StationaryImuMeasurement{up, m_rate.mean, std::sqrt(m_force.squaredDeviation / m_count),
                                 std::sqrt(m_rate.squaredDeviation / m_count)};
  }
}
