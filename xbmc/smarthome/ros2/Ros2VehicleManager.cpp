/*
 *  Copyright (C) 2024-2026 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#include "Ros2VehicleManager.h"

#include "Ros2VehicleSubscriber.h"
#include "smarthome/utils/RosNameUtils.h"
#include "utils/log.h"

using namespace KODI::SMART_HOME;

CRos2VehicleManager::CRos2VehicleManager(std::string rosNamespace)
  : m_rosNamespace(std::move(rosNamespace))
{
}

CRos2VehicleManager::~CRos2VehicleManager() = default;

void CRos2VehicleManager::Initialize(std::shared_ptr<rclcpp::Node> node)
{
  std::lock_guard lock(m_mutex);
  m_node = std::move(node);
}

void CRos2VehicleManager::Deinitialize()
{
  std::lock_guard lock(m_mutex);
  m_vehicles.clear();
  m_node.reset();
}

VehicleSnapshot CRos2VehicleManager::GetVehicle(const std::string& vehicleName)
{
  std::lock_guard lock(m_mutex);
  if (!m_node || vehicleName.empty())
    return {};

  auto [it, inserted] = m_vehicles.try_emplace(vehicleName);
  if (inserted)
  {
    try
    {
      it->second = std::make_unique<CRos2VehicleSubscriber>(
          m_node, BuildRosName(m_rosNamespace, {vehicleName}));
    }
    catch (const std::exception& error)
    {
      CLog::Log(LOGERROR, "ROS2: Failed to subscribe to vehicle '{}': {}", vehicleName,
                error.what());
    }
  }
  return it->second ? it->second->Snapshot() : VehicleSnapshot{};
}
