/*
 *  Copyright (C) 2026 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#pragma once

#include "spatial/IPoseSource.h"

#include <memory>
#include <string>

namespace rclcpp
{
class Node;
}

namespace KODI::SMART_HOME
{
std::shared_ptr<SPATIAL::IPoseSource> SubscribeImuPose(rclcpp::Node& node,
                                                       const std::string& address);
} // namespace KODI::SMART_HOME
