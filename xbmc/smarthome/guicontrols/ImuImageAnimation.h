/*
 *  Copyright (C) 2026 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#pragma once

#include <array>
#include <optional>

namespace KODI::SMART_HOME
{
class CImuImageAnimation
{
public:
  using Quaternion = std::array<double, 4>;
  static constexpr Quaternion LEVEL{0.0, 0.0, 0.0, 1.0};

  // Advance the display using Kodi frame time in milliseconds and a live unit
  // body-to-world quaternion (x, y, z, w). Return true when the image moves.
  bool Update(unsigned int now, const std::optional<Quaternion>& reading,
              unsigned int idleSpinPeriod = 0);
  const Quaternion& Orientation() const { return m_displayed; }

private:
  enum class Phase
  {
    RESTING,
    REJOINING,
    TRACKING,
    RETURNING,
    CENTERING,
  };

  void Observe(unsigned int now, const Quaternion& reading, bool spinWhenIdle);
  void SetNeutral(const Quaternion& reading);

  Phase m_phase{Phase::RESTING};
  Quaternion m_displayed{LEVEL};
  Quaternion m_from{LEVEL};
  // World-to-display heading rotates only about gravity. The separate trim
  // removes the resting hand tilt in controller coordinates.
  Quaternion m_worldToHeading{LEVEL};
  Quaternion m_gripTrim{LEVEL};
  Quaternion m_centerTarget{LEVEL};
  bool m_faceUp{false};
  std::optional<Quaternion> m_motionReference;
  std::optional<unsigned int> m_spinStart;
  unsigned int m_referenceTime{0};
  unsigned int m_lastMotion{0};
  unsigned int m_transitionStart{0};
};
} // namespace KODI::SMART_HOME
