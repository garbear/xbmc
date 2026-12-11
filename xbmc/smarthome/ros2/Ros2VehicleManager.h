/*
 *  Copyright (C) 2024-2026 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#pragma once

#include "smarthome/guiinfo/IVehicleHUD.h"

#include <map>
#include <memory>
#include <mutex>
#include <string>

namespace rclcpp
{
class Node;
}

namespace KODI::SMART_HOME
{
class CRos2VehicleSubscriber;

class CRos2VehicleManager : public IVehicleHUD
{
public:
  explicit CRos2VehicleManager(std::string rosNamespace);
  ~CRos2VehicleManager() override;

  void Initialize(std::shared_ptr<rclcpp::Node> node);
  void Deinitialize();

  VehicleSnapshot GetVehicle(const std::string& vehicleName) override;

private:
  const std::string m_rosNamespace;
  std::shared_ptr<rclcpp::Node> m_node;
  std::map<std::string, std::unique_ptr<CRos2VehicleSubscriber>> m_vehicles;
  std::mutex m_mutex;
};
} // namespace KODI::SMART_HOME
