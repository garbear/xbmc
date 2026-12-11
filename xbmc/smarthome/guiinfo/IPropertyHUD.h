/*
 *  Copyright (C) 2024-2026 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#pragma once

#include "smarthome/guiinfo/SmartHomeProperty.h"

#include <chrono>
#include <optional>
#include <string>

namespace KODI
{
namespace SMART_HOME
{
/*!
 * \brief Interface exposing information to be used in a HUD (heads up display)
 * for generic properties
 */
class IPropertyHUD
{
public:
  virtual ~IPropertyHUD() = default;

  // A positive maximum age only accepts samples received within that interval
  virtual std::optional<SmartHomePropertyValue> Property(const std::string& systemName,
                                                         const std::string& propertyName,
                                                         SmartHomePropertyType type,
                                                         std::chrono::milliseconds maxAge = {}) = 0;
};
} // namespace SMART_HOME
} // namespace KODI
