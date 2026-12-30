/*
 *  Copyright (C) 2026 Team Kodi
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "Ros2PowerMeterManager.h"

#include "Ros2PowerMeterSubscriber.h"
#include "smarthome/utils/RosNameUtils.h"
#include "utils/log.h"

#include <rclcpp/rclcpp.hpp>

using namespace KODI::SMART_HOME;

CRos2PowerMeterManager::CRos2PowerMeterManager(std::string rosNamespace,
                                               ActivityCallback activityCallback)
  : m_rosNamespace(std::move(rosNamespace)),
    m_activityCallback(std::move(activityCallback))
{
}

CRos2PowerMeterManager::~CRos2PowerMeterManager()
{
  Deinitialize();
}

void CRos2PowerMeterManager::Initialize(std::shared_ptr<rclcpp::Node> node)
{
  std::lock_guard lock(m_mutex);
  m_node = std::move(node);
}

void CRos2PowerMeterManager::Deinitialize()
{
  std::map<PowerMeterKey, std::unique_ptr<CRos2PowerMeterSubscriber>> subscribers;
  {
    std::lock_guard lock(m_mutex);
    subscribers.swap(m_subscribers);
    m_failedRegistrations.clear();
    m_node.reset();
  }

  for (auto& subscriberEntry : subscribers)
    subscriberEntry.second->Deinitialize();
}

std::optional<PowerMeterReading> CRos2PowerMeterManager::PowerMeter(
    const std::string& systemName, const std::string& powerMeterName)
{
  std::lock_guard lock(m_mutex);
  return PowerMeterLocked(systemName, powerMeterName).latest;
}

PowerMeterReadings CRos2PowerMeterManager::PowerMeterLocked(const std::string& systemName,
                                                            const std::string& powerMeterName)
{
  const PowerMeterKey key{systemName, powerMeterName};
  if (m_failedRegistrations.contains(key))
    return {};

  const auto subscriberIt = m_subscribers.find(key);
  if (subscriberIt != m_subscribers.end())
    return subscriberIt->second->Readings();

  if (!m_node)
    return {};

  const std::string topic =
      BuildRosName(m_rosNamespace, {systemName, "power", powerMeterName, "v3"});
  auto subscriber =
      std::make_unique<CRos2PowerMeterSubscriber>(topic,
                                                  [callback = m_activityCallback, systemName]
                                                  {
                                                    if (callback)
                                                      callback(systemName);
                                                  });
  try
  {
    CLog::Log(LOGDEBUG, "ROS2: Subscribing to {} as oasis_msgs/msg/PowerMeterV3", topic);
    subscriber->Initialize(m_node);
  }
  catch (const std::exception& error)
  {
    m_failedRegistrations.emplace(key);
    CLog::Log(LOGERROR, "ROS2: Failed to subscribe to power meter '{}/{}' on '{}': {}", systemName,
              powerMeterName, topic, error.what());
    return {};
  }

  const auto reading = subscriber->Readings();
  m_subscribers.emplace(key, std::move(subscriber));
  return reading;
}

std::optional<double> CRos2PowerMeterManager::CurrentShare(const std::string& systemName,
                                                           const std::string& powerMeterName,
                                                           const std::string& otherPowerMeterName)
{
  std::lock_guard lock(m_mutex);
  const auto readings = PowerMeterLocked(systemName, powerMeterName);
  if (powerMeterName == otherPowerMeterName)
    return readings.CurrentShare(readings);

  return readings.CurrentShare(PowerMeterLocked(systemName, otherPowerMeterName));
}

size_t CRos2PowerMeterManager::SubscriptionCount() const
{
  std::lock_guard lock(m_mutex);
  return m_subscribers.size();
}
