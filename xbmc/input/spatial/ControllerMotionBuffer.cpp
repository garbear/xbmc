/*
 *  Copyright (C) 2026 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#include "ControllerMotionBuffer.h"

#include <chrono>
#include <utility>

using namespace KODI::JOYSTICK;
using KODI::JOYSTICK::MotionSample;

void CControllerMotionBuffer::Push(MotionSample sample)
{
  if (!m_samples.empty())
  {
    if (sample.time <= m_samples.back().time)
      return;

    // A suspended poll can miss the path between endpoints. Start a new
    // integration interval at the first sample retained after overflow.
    if (m_samples.size() == 256 || sample.time - m_samples.front().time > std::chrono::seconds(1))
    {
      m_samples.erase(m_samples.begin(), m_samples.begin() + m_samples.size() / 2 + 1);
      if (m_samples.empty())
        sample.discontinuity = true;
      else
        m_samples.front().discontinuity = true;
    }
  }

  m_samples.push_back(sample);
}

std::vector<MotionSample> CControllerMotionBuffer::Take()
{
  return std::exchange(m_samples, {});
}
