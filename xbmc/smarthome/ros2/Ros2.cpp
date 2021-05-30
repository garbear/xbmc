/*
 *  Copyright (C) 2021-2026 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#include "Ros2.h"

#include "smarthome/ros2/Ros2Node.h"
#include "utils/StringUtils.h"
#include "utils/log.h"

#include <chrono>

#include <rclcpp/rclcpp.hpp>
#include <spdlog/spdlog.h>

using namespace KODI;
using namespace SMART_HOME;

CRos2::CRos2(std::vector<std::string> cmdLineArgs)
  : m_cmdLineArgs(std::move(cmdLineArgs)),
    m_node(std::make_unique<CRos2Node>())
{
}

CRos2::~CRos2() = default;

void CRos2::Initialize()
{
  CLog::Log(LOGDEBUG, "ROS2: Initializing ROS with args \"{}\"",
            StringUtils::Join(m_cmdLineArgs, "\", \""));

  // Convert arguments to flat array for rclcpp::init()
  std::vector<const char*> argv;
  argv.reserve(m_cmdLineArgs.size());
  for (const auto& arg : m_cmdLineArgs)
    argv.push_back(arg.c_str());

  // Initialize ROS
  rclcpp::init(static_cast<int>(argv.size()), argv.data());

  // Join the shared spdlog flush worker before ROS unloads the backend that
  // started it
  rclcpp::on_shutdown([] { spdlog::flush_every(std::chrono::seconds::zero()); });

  // Initialize node
  m_node->Initialize();
}

void CRos2::Deinitialize()
{
  if (rclcpp::ok())
  {
    CLog::Log(LOGDEBUG, "ROS2: Deinitializing ROS");
    rclcpp::shutdown();
  }

  if (m_node)
  {
    m_node->Deinitialize();
    m_node.reset();
  }
}

std::shared_ptr<IImuOrientation> CRos2::SubscribeOrientation(const std::string& topic)
{
  return m_node ? m_node->SubscribeOrientation(topic) : nullptr;
}

IVehicleHUD* CRos2::GetVehicleHUD() const
{
  return m_node->GetVehicleHUD();
}
