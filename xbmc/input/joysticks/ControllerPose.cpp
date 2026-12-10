/*
 *  Copyright (C) 2026 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#include "ControllerPose.h"

#include <atomic>
#include <numbers>

using namespace KODI;
using namespace JOYSTICK;

namespace
{
constexpr double RAD_PER_DEG = std::numbers::pi / 180.0;
// A resting DualSense varied by up to 0.24 m/s², with gyro noise of 0.14 °/s RMS.
constexpr SPATIAL::ImuBiasParameters CONTROLLER_BIAS{
    .forceVariation = 0.03 * 9.80665,
    .rateSigma = 0.22 * RAD_PER_DEG,
    .initialBiasLimit = 0.20 * RAD_PER_DEG,
    .refinementLimit = 0.05 * RAD_PER_DEG,
    .quietPeakRate = 0.65 * RAD_PER_DEG,
    .calibrationPeakRate = 3.0 * RAD_PER_DEG,
};
std::atomic<uint64_t> nextSource{1};
} // namespace

CControllerPose::CControllerPose()
  : m_source(nextSource.fetch_add(1, std::memory_order_relaxed)),
    m_sensor{"controller-imu", m_source},
    m_estimator(
        m_sensor, {"controller-body", m_source}, {"controller-gravity", m_source}, CONTROLLER_BIAS)
{
}

void CControllerPose::Update(const MotionSample& sample, const UTILS::Quaternion& sensorToBody)
{
  if (sample.discontinuity)
    ++m_continuity;
  const auto& [ax, ay, az] = sample.state.accelerometer;
  SPATIAL::ImuSample observation{m_sensor,
                                 {m_source, ++m_sequence, {}, sample.time, m_continuity},
                                 {},
                                 SPATIAL::PoseVector{ax, ay, az}};
  if (sample.hasRotationRate)
  {
    const auto& [gx, gy, gz] = sample.state.gyroscope;
    observation.angularRate = SPATIAL::PoseVector{gx, gy, gz};
  }
  m_estimator.Update(observation, sensorToBody);
}
