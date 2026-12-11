/*
 *  Copyright (C) 2026 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#pragma once

#include "games/controllers/ControllerTypes.h"

#include <string>

namespace KODI::GAME
{
/*! \brief Calibrate the selected controller on a level surface. */
void CalibrateControllerMotion(const ControllerPtr& profile, const std::string& mapping);
} // namespace KODI::GAME
