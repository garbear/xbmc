/*
 *  Copyright (C) 2026 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#pragma once

#include "input/spatial/MotionCalibration.h"
#include "input/spatial/MotionSample.h"
#include "spatial/imu/ImuAttitudeTracker.h"
#include "spatial/imu/StationaryImuCalibration.h"

#include <chrono>
#include <cstdint>
#include <optional>

namespace KODI::JOYSTICK
{
/*!
 * \brief Estimate body attitude in a local gravity-aligned reference with arbitrary initial yaw
 *
 * With identity mounting, body axes follow the driver: right, up and toward the player.
 * The quaternion retains relative yaw. Position and world registration are unavailable.
 */
class CControllerPose
{
public:
  using Clock = std::chrono::steady_clock;

  explicit CControllerPose(uint64_t source, const UTILS::Quaternion& sensorToBody = {});
  CControllerPose(const CControllerPose&) = delete;
  CControllerPose& operator=(const CControllerPose&) = delete;

  void Reset();

  void BeginCalibration(Clock::time_point start);
  void CancelCalibration() { m_capture.reset(); }
  std::optional<INPUT::MotionCalibration> MeasuredCalibration() const;
  struct CalibrationProgress
  {
    double fraction;
    bool stable;
    bool ready;
  };
  std::optional<CalibrationProgress> GetCalibrationProgress() const;
  void SetCalibration(const std::optional<INPUT::MotionCalibration>& calibration,
                      bool measuredOnConnection = false);

  /*!
   * \brief Update the controller pose estimate with a new motion sample
   *
   * \param sample The motion sample containing sensor measurements
   */
  std::optional<SPATIAL::ImuSample> Update(const INPUT::MotionSample& sample);

  /*! \brief Attitude of the reporting sensor, for consumers pairing it with the raw reading. */
  std::optional<SPATIAL::PoseSample> GetSensorPose() const;

  std::optional<SPATIAL::WorldRestTilt> GetWorldRestTilt() const
  {
    return m_tracker.GetWorldRestTilt();
  }

  /*!
   * \brief Get the current pose estimate
   *
   * \return The current pose estimate, or std::nullopt if unavailable
   */
  std::optional<SPATIAL::AttitudeObservation> GetPose() const { return m_tracker.GetPose(); }

private:
  const uint64_t m_source;
  uint64_t m_sequence{0};
  uint64_t m_continuity{0};
  SPATIAL::CImuAttitudeTracker m_tracker;
  std::optional<SPATIAL::CStationaryImuCalibration> m_capture;
  Clock::time_point m_captureStart{};
};
} // namespace KODI::JOYSTICK
