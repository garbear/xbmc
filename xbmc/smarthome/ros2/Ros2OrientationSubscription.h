/*
 *  Copyright (C) 2026 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#pragma once

#include "smarthome/guicontrols/IImuOrientation.h"

#include <memory>
#include <string>

namespace rclcpp
{
class Node;
}

namespace KODI::SMART_HOME
{
// The returned owner keeps the sensor-data QoS subscription alive
std::shared_ptr<IImuOrientation> SubscribeImuOrientation(rclcpp::Node& node,
                                                         const std::string& topic);
} // namespace KODI::SMART_HOME
