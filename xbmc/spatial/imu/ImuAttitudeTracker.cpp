/*
 *  Copyright (C) 2026 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#include "ImuAttitudeTracker.h"

#include <utility>

using namespace KODI::SPATIAL;

namespace
{
/// @brief Maximum allowed integration gap for IMU samples
constexpr auto MAX_INTEGRATION_GAP = std::chrono::milliseconds(250);
} // namespace

CImuAttitudeTracker::CImuAttitudeTracker(FrameId sensor,
                                         FrameId body,
                                         FrameId reference,
                                         ImuBiasParameters parameters,
                                         Quaternion sensorToBody,
                                         ImuCalibration calibration,
                                         Quaternion sessionToReference)
  : m_sensor(std::move(sensor)),
    m_body(std::move(body)),
    m_reference(std::move(reference)),
    m_sensorToBody(sensorToBody.Normalized().value_or(Quaternion{})),
    m_sessionToReference(sessionToReference.Normalized().value_or(Quaternion{})),
    m_validMount(sensorToBody.Normalized().has_value() &&
                 sessionToReference.Normalized().has_value()),
    m_attitude(parameters, std::move(calibration))
{
}

bool CImuAttitudeTracker::Update(const ImuSample& sample)
{
  if (!m_validMount || sample.sensor != m_sensor ||
      (sample.stamp.acquired && sample.stamp.acquired->clock.empty()))
    return false;

  if (m_lastSample && sample.stamp.source == m_lastSample->source &&
      (sample.stamp.continuity < m_lastSample->continuity ||
       (sample.stamp.continuity == m_lastSample->continuity &&
        sample.stamp.sequence <= m_lastSample->sequence)))
  {
    return false;
  }

  const bool same = m_lastSample && sample.stamp.SameStream(*m_lastSample);
  const auto elapsed = same ? sample.stamp.ElapsedSince(*m_lastSample) : std::nullopt;
  if (same && !elapsed)
    return false;

  if (!elapsed || *elapsed > MAX_INTEGRATION_GAP)
    Reset();

  const bool hadOrientation = m_attitude.Orientation().has_value();
  const double dt = elapsed ? std::chrono::duration<double>(*elapsed).count() : 0.0;

  m_attitude.Update(sample, m_sensorToBody, dt);
  m_lastSample = sample.stamp;

  if (!hadOrientation && m_attitude.Orientation())
    ++m_reference.generation;

  return true;
}

std::optional<WorldRestTilt> CImuAttitudeTracker::GetWorldRestTilt() const
{
  if (const auto up = m_attitude.WorldUp())
    return WorldRestTilt{*up, m_body, *m_lastSample};

  return std::nullopt;
}

std::optional<AttitudeObservation> CImuAttitudeTracker::GetPose() const
{
  if (const auto& rotation = m_attitude.Orientation())
  {
    return AttitudeObservation{{*PoseEstimate::Create({}, m_sessionToReference * *rotation),
                                {*m_lastSample, m_reference, m_body, m_reference.generation}},
                               m_attitude.IsLowMotion(),
                               m_attitude.QuietHeadingRate(m_sensorToBody)};
  }

  return std::nullopt;
}
