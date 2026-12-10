/*
 *  Copyright (C) 2026 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#pragma once

#include "spatial/imu/ImuAttitudeEstimator.h"

namespace KODI::SPATIAL
{
/*!
 * \brief Unit world-up direction in body axes. Absolute yaw is unobserved over the full 360°
 */
struct WorldRestTilt
{
  /// @brief Direction of the reference frame's +Y axis expressed in body coordinates
  PoseVector up;

  /// @brief Frame in which up is expressed
  FrameId body;

  /// @brief Source and timing of the most recent sample used for this tilt
  SampleStamp stamp;
};

/*!
 * \brief Body attitude in a gravity-aligned session with arbitrary initial heading
 */
struct AttitudeObservation
{
  /// @brief Stamped rotation from body axes into the session reference frame
  PoseSample pose;

  /// @brief True when the estimator classifies the current sample as quiet
  bool lowMotion;

  /// @brief Residual heading rate at the inferred quiet reference, in rad/s
  double quietHeadingRate{0.0};
};

/*!
 * \brief A physical body observed through a rigidly mounted IMU
 *
 * Gravity defines world-rest tilt. Gyro integration adds relative heading in a
 * gravity-aligned session. Restarting integration starts a new reference generation.
 */
class CRigidBody
{
public:
  /*!
   * \brief Track a body using one IMU with a fixed mount
   *
   * \param sensor Frame in which the IMU reports angular rate and specific force
   * \param body Frame of the body whose attitude is estimated
   * \param reference Gravity-aligned frame for session-relative orientation
   * \param parameters Thresholds for detecting quiet motion and estimating gyro bias
   * \param sensorToBody Unit rotation from sensor axes to body axes, identity for aligned axes
   * \param calibration Supplied sensor-axis biases and RMS noise magnitudes
   */
  CRigidBody(FrameId sensor,
             FrameId body,
             FrameId reference,
             ImuBiasParameters parameters,
             Quaternion sensorToBody = {},
             ImuCalibration calibration = {});

  /*!
   * \brief Get the frame identifier required on incoming IMU samples
   */
  const FrameId& SensorFrame() const { return m_sensor; }
  const Quaternion& SensorToBody() const { return m_sensorToBody; }

  void SetCalibrationSeed(const ImuCalibration& seed, bool measuredOnConnection = false)
  {
    m_attitude.SetCalibrationSeed(seed, measuredOnConnection);
  }

  /*!
   * \brief Discard the session and learned calibration, retaining the fixed mount and supplied values
   */
  void Reset() { m_attitude.Reset(); }

  /*!
   * \brief Advance the estimate using an ordered measurement from the mounted IMU
   *
   * Duplicate or out-of-order samples within a stream are ignored. A stream change or
   * an interval longer than 250 ms starts a new estimate.
   *
   * \param sample Sensor measurements and their acquisition or local receipt time
   */
  void Update(const ImuSample& sample);

  /*!
   * \brief Tilt from gravity alone or from the gravity-corrected session attitude
   *
   * \return Stamped world-up direction in body axes, or std::nullopt if tilt is unavailable
   */
  std::optional<WorldRestTilt> GetWorldRestTilt() const;

  /*!
   * \brief Get the body orientation relative to the session's initial heading
   *
   * \return Stamped orientation and quiet-motion state, or std::nullopt until
   *         near-gravity specific force and a valid gyro sample establish attitude
   */
  std::optional<AttitudeObservation> GetPose() const;

  /*!
   * \brief Get the sensor calibration supplied at construction
   */
  const ImuCalibration& Calibration() const { return m_attitude.Calibration(); }

  /*!
   * \brief Get sensor-axis gyro bias and RMS noise estimates from accepted quiet intervals
   *
   * Fields remain empty until an estimate is available. Reset() clears the estimates.
   */
  const ImuCalibration& EstimatedCalibration() const { return m_attitude.EstimatedCalibration(); }

private:
  /// @brief Sensor frame accepted by Update()
  FrameId m_sensor;

  /// @brief Body frame attached to each observation
  FrameId m_body;

  /// @brief Gravity-aligned reference with a distinct generation for each integration session
  FrameId m_reference;

  /// @brief Fixed mounting rotation applied to both sensor vectors
  Quaternion m_sensorToBody;

  /// @brief Attitude and learned calibration for the current session
  CImuAttitudeEstimator m_attitude;

  /// @brief Last accepted stamp, retained across Reset() to reject replayed samples
  std::optional<SampleStamp> m_lastSample;
};
} // namespace KODI::SPATIAL
