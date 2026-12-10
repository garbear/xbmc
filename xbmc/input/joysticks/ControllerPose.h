/*
 *  Copyright (C) 2026 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#pragma once

#include "input/joysticks/JoystickTypes.h"
#include "spatial/ImuAttitudeEstimator.h"

#include <chrono>
#include <optional>

namespace KODI::JOYSTICK
{
/*!
 * \brief Estimate body attitude in a local gravity-aligned reference with arbitrary initial yaw.
 * With identity mounting, body axes follow the driver: right, up and toward the player.
 * The quaternion retains relative yaw. Position and world registration are unavailable.
 */
class CControllerPose
{
public:
  using Clock = std::chrono::steady_clock;

  CControllerPose();
  CControllerPose(const CControllerPose&) = delete;
  CControllerPose& operator=(const CControllerPose&) = delete;
  void Reset() { m_estimator.Reset(); }
  uint64_t SourceId() const { return m_source; }

  //! sensorToBody is the fixed unit mounting rotation q_BI, applied to both sensor vectors.
  void Update(const MotionSample& sample, const UTILS::Quaternion& sensorToBody);
  std::optional<SPATIAL::AttitudeObservation> GetPose() const { return m_estimator.GetPose(); }

private:
  const uint64_t m_source;
  const SPATIAL::FrameId m_sensor;
  uint64_t m_sequence{0};
  uint64_t m_continuity{0};
  SPATIAL::CImuAttitudeEstimator m_estimator;
};
} // namespace KODI::JOYSTICK
