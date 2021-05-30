/*
 *  Copyright (C) 2024-2026 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#include "Ros2SystemHealthManager.h"

#include "Ros2PropertyManager.h"
#include "Ros2SystemHealthSubscriber.h"

using namespace KODI;
using namespace SMART_HOME;

CRos2SystemHealthManager::CRos2SystemHealthManager(std::string rosNamespace)
  : m_rosNamespace(std::move(rosNamespace)),
    m_propertyManager(std::make_unique<CRos2PropertyManager>(
        m_rosNamespace, [this](const std::string& systemName) { MarkActive(systemName); }))
{
}

CRos2SystemHealthManager::~CRos2SystemHealthManager()
{
  Deinitialize();
}

void CRos2SystemHealthManager::Initialize(std::shared_ptr<rclcpp::Node> node)
{
  {
    std::lock_guard lock(m_mutex);
    m_node = node;
  }
  m_propertyManager->Initialize(std::move(node));
}

void CRos2SystemHealthManager::Deinitialize()
{
  m_propertyManager->Deinitialize();
  std::lock_guard lock(m_mutex);
  for (auto& systemHealth : m_systemHealths)
    systemHealth.second.Deinitialize();

  m_systemHealths.clear();
}

bool CRos2SystemHealthManager::IsActive(const std::string& systemName,
                                        std::chrono::milliseconds timeout,
                                        SystemActivitySource source)
{
  std::lock_guard lock(m_mutex);
  const auto* subscriber =
      source == SystemActivitySource::UPS ? AddUPSSystem(systemName) : AddSystem(systemName);
  if (timeout <= std::chrono::milliseconds::zero())
    timeout = ISystemHealthHUD::DefaultActiveTimeout();

  return subscriber && subscriber->IsActive(timeout, source);
}

CTemperature CRos2SystemHealthManager::CPUTemperature(const std::string& systemName)
{
  std::lock_guard lock(m_mutex);
  auto it = m_systemHealths.find(systemName);
  if (it == m_systemHealths.end())
  {
    AddSystem(systemName);
    it = m_systemHealths.find(systemName);
  }

  return it->second.CPUTemperature();
}

std::string CRos2SystemHealthManager::CPUThermalState(const std::string& systemName, bool advisory)
{
  std::lock_guard lock(m_mutex);
  const auto* subscriber = AddSystem(systemName);
  return subscriber ? subscriber->CPUThermalState(advisory) : std::string{};
}

std::optional<float> CRos2SystemHealthManager::CPUUtilization(const std::string& systemName)
{
  std::lock_guard lock(m_mutex);
  const auto* subscriber = AddSystem(systemName);
  return subscriber ? subscriber->CPUUtilization() : std::nullopt;
}

std::optional<double> CRos2SystemHealthManager::CPUFrequencyHz(const std::string& systemName)
{
  std::lock_guard lock(m_mutex);
  const auto* subscriber = AddSystem(systemName);
  return subscriber ? subscriber->CPUFrequencyHz() : std::nullopt;
}

std::optional<float> CRos2SystemHealthManager::MemoryUtilization(const std::string& systemName)
{
  std::lock_guard lock(m_mutex);
  const auto* subscriber = AddSystem(systemName);
  return subscriber ? subscriber->MemoryUtilization() : std::nullopt;
}

MemoryUsage CRos2SystemHealthManager::GetMemoryUsage(const std::string& systemName)
{
  std::lock_guard lock(m_mutex);
  const auto* subscriber = AddSystem(systemName);
  return subscriber ? subscriber->GetMemoryUsage() : MemoryUsage{};
}

std::optional<float> CRos2SystemHealthManager::SystemPower(const std::string& systemName)
{
  std::lock_guard lock(m_mutex);
  const auto* subscriber = AddSystem(systemName);
  return subscriber ? subscriber->SystemPower() : std::nullopt;
}

std::optional<float> CRos2SystemHealthManager::InputVoltage(const std::string& systemName)
{
  std::lock_guard lock(m_mutex);
  const auto* subscriber = AddSystem(systemName);
  return subscriber ? subscriber->InputVoltage() : std::nullopt;
}

std::optional<float> CRos2SystemHealthManager::BatteryCharge(const std::string& systemName)
{
  std::lock_guard lock(m_mutex);
  const auto* subscriber = AddUPSSystem(systemName);
  return subscriber ? subscriber->BatteryCharge() : std::nullopt;
}

std::optional<float> CRos2SystemHealthManager::BatteryLoad(const std::string& systemName)
{
  std::lock_guard lock(m_mutex);
  const auto* subscriber = AddUPSSystem(systemName);
  return subscriber ? subscriber->BatteryLoad() : std::nullopt;
}

UPSDetails CRos2SystemHealthManager::GetUPSDetails(const std::string& systemName)
{
  std::lock_guard lock(m_mutex);
  const auto* subscriber = AddUPSSystem(systemName);
  return subscriber ? subscriber->GetUPSDetails() : UPSDetails{};
}

std::optional<SmartHomePropertyValue> CRos2SystemHealthManager::Property(
    const std::string& systemName,
    const std::string& propertyName,
    SmartHomePropertyType type,
    std::chrono::milliseconds maxAge)
{
  {
    std::lock_guard lock(m_mutex);
    AddSystem(systemName);
  }
  return m_propertyManager->Property(systemName, propertyName, type, maxAge);
}

void CRos2SystemHealthManager::MarkActive(const std::string& systemName)
{
  std::lock_guard lock(m_mutex);
  AddSystem(systemName);
  const auto it = m_systemHealths.find(systemName);
  if (it != m_systemHealths.end())
    it->second.MarkActive();
}

CRos2SystemHealthSubscriber* CRos2SystemHealthManager::AddUPSSystem(const std::string& systemName)
{
  auto* subscriber = AddSystem(systemName);
  if (subscriber)
    subscriber->SubscribeUPS(m_node, systemName);
  return subscriber;
}

CRos2SystemHealthSubscriber* CRos2SystemHealthManager::AddSystem(const std::string& systemName)
{
  if (!m_node)
    return nullptr;

  auto it = m_systemHealths.find(systemName);
  if (it == m_systemHealths.end())
  {
    // Add a new subscriber to the map
    it = m_systemHealths.try_emplace(systemName, m_rosNamespace).first;

    // Initialize subscriber
    it->second.Initialize(m_node, systemName);
  }

  return &it->second;
}
