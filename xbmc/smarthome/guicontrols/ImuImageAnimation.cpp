/*
 *  Copyright (C) 2026 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#include "ImuImageAnimation.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <numeric>

using namespace KODI::SMART_HOME;

namespace
{
using Quaternion = CImuImageAnimation::Quaternion;

// Kodi GUI frame timestamps are unsigned milliseconds
constexpr unsigned int STILL_TIME_MS = 2000;
constexpr unsigned int RETURN_TIME_MS = 4000;
constexpr unsigned int REJOIN_TIME_MS = 250;
constexpr unsigned int FLAT_HOLD_MS = 650;
constexpr unsigned int FLAT_RETURN_MS = 900;

// Dot product of controller up with world up. Enter within 15 degrees of
// face-up and stay in that region until tilt exceeds 20 degrees.
const double ENTER_FLAT = std::cos(15.0 * std::numbers::pi / 180.0);
const double LEAVE_FLAT = std::cos(20.0 * std::numbers::pi / 180.0);

// Compare against a recent pose so sub-degree sensor noise and slow gyro
// drift do not wake the resting image. Either quaternion sign is equivalent.
constexpr unsigned int MOTION_WINDOW_MS = 500;
// Unit quaternion dot products measure the cosine of half the rotation angle
const double MOTION_DOT_THRESHOLD = std::cos(0.75 * std::numbers::pi / 360.0);

double Dot(const Quaternion& a, const Quaternion& b)
{
  return std::inner_product(a.begin(), a.end(), b.begin(), 0.0);
}

Quaternion Inverse(const Quaternion& q)
{
  return {-q[0], -q[1], -q[2], q[3]};
}

Quaternion Compose(const Quaternion& a, const Quaternion& b)
{
  const auto& [x, y, z, w] = a;
  const auto& [bx, by, bz, bw] = b;
  return {w * bx + x * bw + y * bz - z * by, w * by - x * bz + y * bw + z * bx,
          w * bz + x * by - y * bx + z * bw, w * bw - x * bx - y * by - z * bz};
}

Quaternion Heading(const Quaternion& faceUp)
{
  const auto& [x, y, z, w] = faceUp;
  // Project the controller's forward axis onto the horizontal XY plane.
  // The face-up condition guarantees that this projection has a direction.
  const double yaw = std::atan2(2.0 * (x * y + w * z), 1.0 - 2.0 * (y * y + z * z));
  return {0.0, 0.0, std::sin(yaw * 0.5), std::cos(yaw * 0.5)};
}

double Ease(unsigned int elapsed, unsigned int duration)
{
  const double t = std::min(static_cast<double>(elapsed) / duration, 1.0);
  // Cubic smoothstep starts and ends with zero angular speed
  return t * t * (3.0 - 2.0 * t);
}

Quaternion Blend(const Quaternion& from, const Quaternion& to, double progress)
{
  // Normalized interpolation on the shorter arc avoids a turn at the q/-q seam
  const double sign = Dot(from, to) < 0.0 ? -1.0 : 1.0;
  Quaternion result{};
  for (size_t i = 0; i < result.size(); ++i)
    result[i] = std::lerp(from[i], sign * to[i], progress);
  const double norm = std::sqrt(Dot(result, result));
  for (double& component : result)
    component /= norm;
  return result;
}

Quaternion ReturnToLevel(const Quaternion& from, double progress)
{
  const Quaternion level = Blend(from, CImuImageAnimation::LEVEL, progress);
  if (std::abs(from[3]) >= MOTION_DOT_THRESHOLD)
    return level;

  // Roll once around the image's long edge (controller Y). A quaternion for
  // one full turn uses a half-angle of pi. Multiplying on the right keeps the
  // roll attached to the lettering as the rest of its orientation levels out.
  const double halfAngle = std::numbers::pi * progress;
  const double c = std::cos(halfAngle);
  const double s = std::sin(halfAngle);
  const auto& [x, y, z, w] = level;
  return {x * c - z * s, y * c + w * s, z * c + x * s, w * c - y * s};
}
} // namespace

void CImuImageAnimation::Observe(unsigned int now, const Quaternion& reading, bool spinWhenIdle)
{
  const bool wasFaceUp = m_faceUp;
  // Z component of the rotated unit up vector, independent of compass heading
  const double up = 1.0 - 2.0 * (reading[0] * reading[0] + reading[1] * reading[1]);
  m_faceUp = up >= (wasFaceUp ? LEAVE_FLAT : ENTER_FLAT);

  const bool reacquired = !m_motionReference;
  const bool moved =
      reacquired || std::abs(Dot(reading, *m_motionReference)) < MOTION_DOT_THRESHOLD;
  if (spinWhenIdle && (m_phase == Phase::RESTING || m_phase == Phase::CENTERING) &&
      m_motionReference && moved)
    SetNeutral(*m_motionReference);
  if (moved || now - m_referenceTime >= MOTION_WINDOW_MS)
  {
    m_motionReference = reading;
    m_referenceTime = now;
  }
  if ((spinWhenIdle && reacquired) || (!moved && (spinWhenIdle || m_faceUp == wasFaceUp)))
    return;

  m_lastMotion = now;
  if (reacquired || m_phase == Phase::RESTING || m_phase == Phase::CENTERING ||
      m_phase == Phase::RETURNING)
  {
    m_spinStart.reset();
    m_phase = Phase::REJOINING;
    m_from = m_displayed;
    m_transitionStart = now;
  }
}

void CImuImageAnimation::SetNeutral(const Quaternion& reading)
{
  const Quaternion heading = Heading(reading);
  m_worldToHeading = Inverse(heading);
  m_gripTrim = Compose(Inverse(reading), heading);
}

bool CImuImageAnimation::Update(unsigned int now,
                                const std::optional<Quaternion>& reading,
                                unsigned int idleSpinPeriod)
{
  const Quaternion previous = m_displayed;
  if (reading)
    Observe(now, *reading, idleSpinPeriod != 0);
  else
  {
    if (idleSpinPeriod && m_motionReference &&
        (m_phase == Phase::TRACKING || m_phase == Phase::REJOINING))
    {
      m_phase = Phase::CENTERING;
      m_transitionStart = now;
      m_from = previous;
    }
    m_motionReference.reset();
    m_faceUp = false;
  }

  const unsigned int hold = m_faceUp && !idleSpinPeriod ? FLAT_HOLD_MS : STILL_TIME_MS;
  if ((m_phase == Phase::TRACKING || m_phase == Phase::REJOINING) && now - m_lastMotion >= hold)
  {
    m_from = previous;
    m_transitionStart = m_lastMotion + hold;
    if (idleSpinPeriod)
      m_phase = Phase::CENTERING;
    else if (m_faceUp && reading)
    {
      m_phase = Phase::CENTERING;
      m_centerTarget = *reading;
      m_worldToHeading = Inverse(Heading(*reading));
    }
    else
      m_phase = Phase::RETURNING;
  }

  const unsigned int elapsed = now - m_transitionStart;
  if (m_phase == Phase::REJOINING && elapsed >= REJOIN_TIME_MS)
    m_phase = Phase::TRACKING;

  switch (m_phase)
  {
    case Phase::REJOINING:
    case Phase::TRACKING:
      if (reading)
      {
        const Quaternion relative = Compose(m_worldToHeading, Compose(*reading, m_gripTrim));
        m_displayed = m_phase == Phase::TRACKING
                          ? relative
                          : Blend(m_from, relative, Ease(elapsed, REJOIN_TIME_MS));
      }
      break;
    case Phase::CENTERING:
      if (elapsed < FLAT_RETURN_MS)
      {
        m_displayed = Blend(m_from, LEVEL, Ease(elapsed, FLAT_RETURN_MS));
        // Solve for the grip trim that reproduces the displayed pose. An
        // interrupted return then resumes from the correction already shown.
        if (!idleSpinPeriod)
          m_gripTrim = Compose(Inverse(Compose(m_worldToHeading, m_centerTarget)), m_displayed);
        break;
      }
      if (!idleSpinPeriod)
        SetNeutral(m_centerTarget);
      m_phase = Phase::RESTING;
      m_displayed = LEVEL;
      break;
    case Phase::RETURNING:
      if (elapsed < RETURN_TIME_MS)
      {
        m_displayed = ReturnToLevel(m_from, Ease(elapsed, RETURN_TIME_MS));
        break;
      }
      m_phase = Phase::RESTING;
      [[fallthrough]];
    case Phase::RESTING:
      m_displayed = LEVEL;
      if (idleSpinPeriod)
      {
        if (!m_spinStart)
          m_spinStart = now;
        const double halfAngle =
            std::numbers::pi * ((now - *m_spinStart) % idleSpinPeriod) / idleSpinPeriod;
        m_displayed = {0.0, 0.0, -std::sin(halfAngle), std::cos(halfAngle)};
      }
      else if (m_faceUp && reading)
        SetNeutral(*reading);
      break;
  }
  return previous != m_displayed;
}
