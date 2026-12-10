/*
 *  Copyright (C) 2026 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#pragma once

#include "spatial/ImuSample.h"
#include "spatial/Pose.h"

namespace KODI::SPATIAL
{
struct ImuBiasParameters
{
  double forceVariation; // m/s² across a quiet window
  double rateSigma; // rad/s RMS about the window mean
  double initialBiasLimit; // rad/s
  double refinementLimit; // rad/s
  double quietPeakRate; // rad/s
  double calibrationPeakRate; // rad/s
};

struct AttitudeObservation
{
  PoseSample pose;
  bool lowMotion; // Sensor quietness in this observation
};

// A right-handed gravity-aligned session with +Y up and arbitrary initial
// heading. Near-gravity specific force corrects tilt; linear acceleration
// comparable to gravity can invalidate that assumption.
class CImuAttitudeEstimator
{
public:
  CImuAttitudeEstimator(FrameId sensor, FrameId body, FrameId reference, ImuBiasParameters bias);
  void Reset();

  // The fixed unit mounting q_BI rotates sensor axes into the observed body.
  void Update(const ImuSample& sample, const Quaternion& sensorToBody);
  std::optional<AttitudeObservation> GetPose() const;

private:
  using Vector = PoseVector;
  Vector CorrectBias(const Vector& accel, double magnitude, const Vector& gyro, double dt);

  struct BiasWindow
  {
    Vector acceleration{};
    Vector integratedRate{};
    double integratedSquaredSpeed{0};
    double duration{0};
  };

  FrameId m_sensor;
  FrameId m_body;
  FrameId m_reference;
  ImuBiasParameters m_parameters;
  std::optional<SampleStamp> m_lastSample;
  std::optional<Quaternion> m_rotation;
  bool m_lowMotion{false};
  BiasWindow m_window;
  Vector m_bias{};
  Vector m_smoothedRate{};
  unsigned int m_biasWindows{0};
};
} // namespace KODI::SPATIAL
