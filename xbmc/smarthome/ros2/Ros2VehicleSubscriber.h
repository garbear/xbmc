/*
 *  Copyright (C) 2026 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#pragma once

#include "smarthome/guiinfo/IVehicleHUD.h"

#include <memory>

#include <geometry_msgs/msg/twist_with_covariance_stamped.hpp>
#include <rclcpp/subscription.hpp>
#include <sensor_msgs/msg/imu.hpp>

namespace rclcpp
{
class Node;
}

namespace KODI::SMART_HOME
{
class CRos2VehicleSubscriber
{
public:
  CRos2VehicleSubscriber(const std::shared_ptr<rclcpp::Node>& node,
                         const std::string& vehicleNamespace);
  VehicleSnapshot Snapshot() const;

private:
  struct State;
  std::shared_ptr<State> m_state;
  rclcpp::Subscription<geometry_msgs::msg::TwistWithCovarianceStamped>::SharedPtr m_twistSubscriber;
  rclcpp::Subscription<sensor_msgs::msg::Imu>::SharedPtr m_imuSubscriber;
};
} // namespace KODI::SMART_HOME
