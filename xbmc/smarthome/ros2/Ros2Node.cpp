/*
 *  Copyright (C) 2021-2026 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#include "Ros2Node.h"

#include "Ros2VehicleManager.h"
#include "ServiceBroker.h"
#include "network/Network.h"
#include "platform/Environment.h"
#include "smarthome/ros2/Ros2OrientationSubscription.h"
#include "smarthome/utils/RosNameUtils.h"
#include "threads/Thread.h"
#include "utils/log.h"

#include <rclcpp/executors/single_threaded_executor.hpp>
#include <rclcpp/rclcpp.hpp>

using namespace KODI;
using namespace SMART_HOME;

namespace
{
// Name of the ROS node (hostname is concatenated at the end)
constexpr const char* NODE_NAME_PREFIX = "kodi_"; //! @todo Get from version.txt

// Name of the OS thread
constexpr const char* THREAD_NAME = "ROS2"; // TODO

// Hostname to use when the system hostname can't be retrieved
constexpr const char* HOSTNAME_UNKNOWN = "unknown";
} // namespace

CRos2Node::CRos2Node()
  : m_rosNamespace(NormalizeRosNamespace(CEnvironment::getenv("ROS_NAMESPACE"))),
    m_vehicleManager(std::make_unique<CRos2VehicleManager>(m_rosNamespace))
{
}

CRos2Node::~CRos2Node() = default;

void CRos2Node::Initialize()
{
  std::string hostname;
  if (!CServiceBroker::GetNetwork().GetHostName(hostname) || hostname.empty())
    hostname = HOSTNAME_UNKNOWN;

  const std::string localHostname = NormalizeRosHostname(std::move(hostname));

  // Can't make virtual calls from constructor
  m_node = std::make_shared<rclcpp::Node>(NODE_NAME_PREFIX + localHostname, m_rosNamespace);
  m_telemetryExecutor = std::make_shared<rclcpp::executors::SingleThreadedExecutor>();
  m_telemetryExecutor->add_node(m_node);
  m_thread = std::make_unique<CThread>(this, THREAD_NAME);

  // Managers
  m_vehicleManager->Initialize(m_node);

  m_thread->Create(false);
}

void CRos2Node::Deinitialize()
{
  if (m_thread)
    m_thread->StopThread(true);

  m_thread.reset();
  m_telemetryExecutor.reset();
  m_node.reset();
}

std::shared_ptr<IImuOrientation> CRos2Node::SubscribeOrientation(const std::string& topic)
{
  if (m_node)
  {
    try
    {
      return SubscribeImuOrientation(*m_node, topic);
    }
    catch (const rclcpp::exceptions::NameValidationError& error)
    {
      CLog::Log(LOGERROR, "Unable to subscribe to image orientation topic '{}': {}", topic,
                error.what());
    }
  }
  return nullptr;
}

IVehicleHUD* CRos2Node::GetVehicleHUD() const
{
  return m_vehicleManager.get();
}

void CRos2Node::Run()
{
  // Enter ROS main loop
  m_telemetryExecutor->spin();
}
