/*
 *  Copyright (C) 2026 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#include "ControllerPose.h"

#include "spatial/Gravity.h"

#include <numbers>

using namespace KODI;
using namespace JOYSTICK;

namespace
{
/// @brief Conversion factor from degrees to radians
constexpr double RAD_PER_DEG = std::numbers::pi / 180.0;

/// @brief A resting DualSense varied by up to 0.24 m/s², with gyro noise of 0.14 °/s RMS
constexpr SPATIAL::ImuBiasParameters CONTROLLER_BIAS{
    .forceVariation = 0.03 * 9.80665,
    .rateSigma = 0.22 * RAD_PER_DEG,
    .quietMeanLimit = 0.20 * RAD_PER_DEG,
    .refinementLimit = 0.05 * RAD_PER_DEG,
    .quietPeakRate = 0.65 * RAD_PER_DEG,
    .quietPeakLimit = 3.0 * RAD_PER_DEG,
};
} // namespace

CControllerPose::CControllerPose(uint64_t source, const UTILS::Quaternion& sensorToBody)
  : m_source(source),
    m_tracker({"controller-imu", source},
              {"controller-body", source},
              {"controller-gravity", source},
              CONTROLLER_BIAS,
              sensorToBody)
{
}

void CControllerPose::Reset()
{
  CancelCalibration();
  m_tracker.Reset();
}

void CControllerPose::BeginCalibration(Clock::time_point start)
{
  m_capture.emplace();
  m_captureStart = start;
}

void CControllerPose::SetCalibration(const std::optional<INPUT::MotionCalibration>& calibration,
                                     bool measuredOnConnection)
{
  SPATIAL::ImuCalibration seed;
  if (calibration)
  {
    seed.rateBias = calibration->gyroBias;
    seed.forceNoise = calibration->accelerometerNoise;
    seed.rateNoise = calibration->gyroNoise;
  }
  m_tracker.SetCalibrationSeed(seed, measuredOnConnection);
}

std::optional<CControllerPose::CalibrationProgress> CControllerPose::GetCalibrationProgress() const
{
  if (!m_capture)
    return std::nullopt;

  return CalibrationProgress{m_capture->Progress(), m_capture->IsStable(),
                             m_capture->Result().has_value()};
}

std::optional<KODI::INPUT::MotionCalibration> CControllerPose::MeasuredCalibration() const
{
  if (!m_capture || !m_capture->Result())
    return std::nullopt;

  const auto& measurement = *m_capture->Result();
  return INPUT::MotionCalibration{SPATIAL::GravityAlignedOrientation(measurement.bodyUp, {0, 1, 0}),
                           measurement.gyroBias, measurement.accelerometerNoise,
                           measurement.gyroNoise};
}

std::optional<SPATIAL::ImuSample> CControllerPose::Update(const INPUT::MotionSample& sample)
{
  if (sample.discontinuity)
    ++m_continuity;

  SPATIAL::ImuSample observation{
      m_tracker.SensorFrame(), {m_source, ++m_sequence, {}, sample.time, m_continuity}, {}, {}};
  if (sample.hasSpecificForce)
  {
    const auto& [ax, ay, az] = sample.state.accelerometer;
    observation.specificForce = SPATIAL::PoseVector{
        static_cast<double>(ax), static_cast<double>(ay), static_cast<double>(az)};
  }

  if (sample.hasRotationRate)
  {
    const auto& [gx, gy, gz] = sample.state.gyroscope;
    observation.angularRate = SPATIAL::PoseVector{static_cast<double>(gx), static_cast<double>(gy),
                                                  static_cast<double>(gz)};
  }

  if (!m_tracker.Update(observation))
    return std::nullopt;

  if (m_capture && sample.time >= m_captureStart)
    m_capture->Update(observation, m_tracker.SensorToBody());

  return observation;
}

std::optional<SPATIAL::PoseSample> CControllerPose::GetSensorPose() const
{
  const auto attitude = m_tracker.GetPose();
  if (!attitude)
    return std::nullopt;

  auto pose = attitude->pose;
  const auto rotation = *pose.estimate.Orientation() * m_tracker.SensorToBody();
  pose.estimate = *SPATIAL::PoseEstimate::Create({}, rotation, pose.estimate.Covariance());
  pose.stamp.body = m_tracker.SensorFrame();
  return pose;
}
