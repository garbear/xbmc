/*
 *  Copyright (C) 2026 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#pragma once

#include "spatial/imu/ImuSample.h"
#include "spatial/Pose.h"

namespace KODI::SPATIAL
{
struct ImuBiasParameters
{
  /// @brief Maximum change in specific force within a quiet window, in m/s²
  double forceVariation;

  /// @brief Nominal RMS angular rate variation in a quiet window, in rad/s
  double rateSigma;

  /// @brief Upper limit on the smoothed rate considered quiet, in rad/s
  double quietMeanLimit;

  /// @brief Refinement limit for the gyroscope bias, in rad/s
  double refinementLimit;

  /// @brief Peak rate considered as quiet motion, in rad/s
  double quietPeakRate;

  /// @brief Upper bound on the noise-adjusted quiet peak rate, in rad/s
  double quietPeakLimit;
};

/*! \brief Sensor-axis biases and RMS noise about the mean. Absent fields are unknown. */
struct ImuCalibration
{
  std::optional<PoseVector> forceBias; //!< Specific force offset in m/s²
  std::optional<PoseVector> rateBias; //!< Angular rate offset in rad/s
  std::optional<double> forceNoise; //!< RMS magnitude of force fluctuations in m/s²
  std::optional<double> rateNoise; //!< RMS magnitude of rate fluctuations in rad/s
};

/*!
 * \brief IMU-based attitude estimator for a body frame relative to a reference frame
 *
 * A right-handed gravity-aligned session with +Y up and arbitrary initial
 * heading. Near-gravity specific force corrects tilt; linear acceleration
 * comparable to gravity can invalidate that assumption.
 */
class CImuAttitudeEstimator
{
public:
  explicit CImuAttitudeEstimator(ImuBiasParameters parameters, ImuCalibration calibration = {});

  void Reset();

  /*!
   * \brief Apply a refinable seed. A measurement on this connection counts as one bias window.
   */
  void SetCalibrationSeed(const ImuCalibration& seed, bool measuredOnConnection = false);

  /*! \brief Advance one ordered sample by dt seconds using the fixed sensor-to-body mount. */
  void Update(const ImuSample& sample, const Quaternion& sensorToBody, double dt);

  const std::optional<Quaternion>& Orientation() const { return m_rotation; }
  std::optional<PoseVector> WorldUp() const;
  bool IsLowMotion() const { return m_lowMotion; }
  double QuietHeadingRate(const Quaternion& sensorToBody) const;
  const ImuCalibration& Calibration() const { return m_calibration; }
  const ImuCalibration& EstimatedCalibration() const { return m_estimated; }

private:
  using Vector = PoseVector;

  void ResetBias();

  /*!
   * \brief Correct the IMU bias for the given accelerometer and gyroscope measurements
   *
   * \param accel The accelerometer measurement
   * \param magnitude The magnitude of the accelerometer measurement
   * \param gyro The gyroscope measurement
   * \param dt The time step
   *
   * \return The bias-corrected measurement
   */
  Vector CorrectBias(const Vector& accel, double magnitude, const Vector& gyro, double dt);

  /*!
   * \brief Window of IMU bias observations
   */
  struct BiasWindow
  {
    /// @brief Specific force at the start of the window, in m/s²
    Vector acceleration{};

    Vector integratedForceDelta{};
    Vector firstHalfForceDelta{};
    double integratedSquaredForceDelta{0.0};

    /// @brief Integrated residual angular rate, in radians
    Vector integratedRate{};
    Vector weightedRate{};

    /// @brief Integrated squared residual angular rate, in rad²/s
    double integratedSquaredSpeed{0.0};

    /// @brief Duration of the bias window in seconds
    double duration{0.0};
  };

  Vector RefineBias(const BiasWindow& window, const Vector& bias);

  ImuBiasParameters m_parameters;
  ImuCalibration m_calibration;
  ImuCalibration m_seed;
  bool m_measuredOnConnection{false};
  ImuCalibration m_estimated;
  std::optional<Vector> m_gravityUp;
  std::optional<Quaternion> m_rotation;
  bool m_lowMotion{false};
  BiasWindow m_window;
  std::optional<Vector> m_quietRate;
  Vector m_smoothedRate{};
  unsigned int m_biasWindows{0};
};
} // namespace KODI::SPATIAL
