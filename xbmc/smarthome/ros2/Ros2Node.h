/*
 *  Copyright (C) 2021-2026 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#pragma once

#include "threads/IRunnable.h"

#include <memory>
#include <string>

class CThread;

namespace rclcpp
{
class Node;
namespace executors
{
class SingleThreadedExecutor;
} // namespace executors
} // namespace rclcpp

namespace KODI
{
namespace SMART_HOME
{
class CRos2PropertyManager;
class CRos2VehicleManager;
class IPropertyHUD;
class IVehicleHUD;

class CRos2Node : public IRunnable
{
public:
  CRos2Node();
  virtual ~CRos2Node();

  // Lifecycle functions
  void Initialize();
  void Deinitialize();

  // GUI interface
  IPropertyHUD* GetPropertyHUD() const;
  IVehicleHUD* GetVehicleHUD() const;

private:
  // Implementation of IRunnable
  void Run() override;

  // Construction parameters
  const std::string m_rosNamespace;

  // ROS parameters
  std::shared_ptr<rclcpp::executors::SingleThreadedExecutor> m_telemetryExecutor;
  std::shared_ptr<rclcpp::Node> m_node;

  std::unique_ptr<CRos2PropertyManager> m_propertyManager;
  std::unique_ptr<CRos2VehicleManager> m_vehicleManager;

  // Threading parameters
  std::unique_ptr<CThread> m_thread;
};
} // namespace SMART_HOME
} // namespace KODI
