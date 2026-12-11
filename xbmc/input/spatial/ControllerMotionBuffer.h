/*
 *  Copyright (C) 2026 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#pragma once

#include "spatial/MotionSample.h"

#include <vector>

namespace KODI::JOYSTICK
{
/*!
 * \brief Callback samples awaiting an input poll
 *
 * The connection owner serializes access.
 */
class CControllerMotionBuffer
{
public:
  /*!
   * \brief Push a new motion sample into the buffer
   *
   * \param sample The motion sample to be added to the buffer
   */
  void Push(SPATIAL::MotionSample sample);

  /*!
   * \brief Take all motion samples from the buffer
   *
   * \return A vector containing all motion samples that were in the buffer
   */
  std::vector<SPATIAL::MotionSample> Take();

private:
  std::vector<SPATIAL::MotionSample> m_samples;
};
} // namespace KODI::JOYSTICK
