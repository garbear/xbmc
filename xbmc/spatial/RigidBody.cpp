/*
 *  Copyright (C) 2026 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#include "RigidBody.h"

#include <utility>

using namespace KODI::SPATIAL;

namespace
{
/// @brief Maximum allowed integration gap for IMU samples
constexpr auto MAX_INTEGRATION_GAP = std::chrono::milliseconds(250);
} // namespace

CRigidBody::CRigidBody(FrameId sensor,
                       FrameId body,
                       FrameId reference,
                       ImuBiasParameters parameters,
                       Quaternion sensorToBody,
                       ImuCalibration calibration)
  : m_sensor(std::move(sensor)),
    m_body(std::move(body)),
    m_reference(std::move(reference)),
    m_sensorToBody(sensorToBody),
    m_attitude(parameters, std::move(calibration))
{
}

void CRigidBody::Update(const ImuSample& sample)
{
  if (sample.sensor != m_sensor || (sample.stamp.acquired && sample.stamp.acquired->clock.empty()))
    return;

  if (m_lastSample && sample.stamp.source == m_lastSample->source &&
      (sample.stamp.continuity < m_lastSample->continuity ||
       (sample.stamp.continuity == m_lastSample->continuity &&
        sample.stamp.sequence <= m_lastSample->sequence)))
  {
    return;
  }

  const bool same = m_lastSample && sample.stamp.SameStream(*m_lastSample);
  const auto elapsed = same ? sample.stamp.ElapsedSince(*m_lastSample) : std::nullopt;
  if (same && !elapsed)
    return;

  if (!elapsed || *elapsed > MAX_INTEGRATION_GAP)
    Reset();

  const bool hadOrientation = m_attitude.Orientation().has_value();
  const double dt = elapsed ? std::chrono::duration<double>(*elapsed).count() : 0.0;

  m_attitude.Update(sample, m_sensorToBody, dt);
  m_lastSample = sample.stamp;

  if (!hadOrientation && m_attitude.Orientation())
    ++m_reference.generation;
}

std::optional<WorldRestTilt> CRigidBody::GetWorldRestTilt() const
{
  if (const auto up = m_attitude.WorldUp())
    return WorldRestTilt{*up, m_body, *m_lastSample};

  return std::nullopt;
}

std::optional<AttitudeObservation> CRigidBody::GetPose() const
{
  if (const auto& rotation = m_attitude.Orientation())
  {
    return AttitudeObservation{{*PoseEstimate::Create({}, rotation),
                                {*m_lastSample, m_reference, m_body, m_reference.generation}},
                               m_attitude.IsLowMotion(),
                               m_attitude.QuietHeadingRate(m_sensorToBody)};
  }

  return std::nullopt;
}
