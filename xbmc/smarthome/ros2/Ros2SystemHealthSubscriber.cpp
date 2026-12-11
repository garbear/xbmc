
/*
 *  Copyright (C) 2024-2026 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#include "Ros2SystemHealthSubscriber.h"

#include "smarthome/utils/RosNameUtils.h"
#include "utils/log.h"

#include <algorithm>
#include <cmath>

#include <rclcpp/rclcpp.hpp>

using namespace KODI;
using namespace SMART_HOME;
using namespace std::literals::chrono_literals;
using std::placeholders::_1;

namespace
{
constexpr const char* SUBSCRIBE_TELEMETRY_TOPIC = "system_telemetry";
constexpr const char* SUBSCRIBE_UPS_STATUS_TOPIC = "ups_status";

template<typename T>
std::optional<T> FiniteReading(T value)
{
  return std::isfinite(value) ? std::optional{value} : std::nullopt;
}

std::string AdvisoryThermalState(const std::string& raw, double temperature, double limit)
{
  using Telemetry = oasis_msgs::msg::SystemTelemetry;
  if (!std::isfinite(temperature))
    return raw;

  // Absolute CPU temperature in °C above which the HUD shows a critical alert
  constexpr double CRITICAL_C = 100.0;
  if (temperature > CRITICAL_C)
    return Telemetry::THERMAL_CRITICAL;

  if ((raw != Telemetry::THERMAL_NORMAL && raw != Telemetry::THERMAL_WARM) ||
      !std::isfinite(limit) || limit <= 0.0)
    return raw;

  // Degrees Celsius below the platform limit at which each advisory starts
  constexpr double WARM_MARGIN_C = 12.0;
  constexpr double HOT_MARGIN_C = 5.0;

  // Maximum advisory onset temperatures for platforms with high thermal limits
  constexpr double WARM_CEILING_C = 85.0;
  constexpr double HOT_CEILING_C = 90.0;
  if (temperature >= std::min(HOT_CEILING_C, limit - HOT_MARGIN_C))
    return Telemetry::THERMAL_HOT;
  if (temperature >= std::min(WARM_CEILING_C, limit - WARM_MARGIN_C))
    return Telemetry::THERMAL_WARM;
  return raw;
}
} // namespace

CRos2SystemHealthSubscriber::CRos2SystemHealthSubscriber(std::string rosNamespace)
  : m_rosNamespace(std::move(rosNamespace))
{
}

void CRos2SystemHealthSubscriber::Initialize(std::shared_ptr<rclcpp::Node> node,
                                             const std::string& systemName)
{
  const auto topic = BuildRosName(m_rosNamespace, {systemName, SUBSCRIBE_TELEMETRY_TOPIC});
  CLog::Log(LOGDEBUG, "ROS2: Subscribing to {}", topic);
  m_telemetrySubscriber = node->create_subscription<SystemTelemetry>(
      topic, 1, std::bind(&CRos2SystemHealthSubscriber::OnSystemTelemetry, this, _1));
}

void CRos2SystemHealthSubscriber::SubscribeUPS(const std::shared_ptr<rclcpp::Node>& node,
                                               const std::string& systemName)
{
  if (m_upsStatusSubscriber)
    return;

  const auto subscribeUPSStatusTopic =
      BuildRosName(m_rosNamespace, {systemName, SUBSCRIBE_UPS_STATUS_TOPIC});
  CLog::Log(LOGDEBUG, "ROS2: Subscribing to {}", subscribeUPSStatusTopic);
  m_upsStatusSubscriber = node->create_subscription<UPSStatus>(
      subscribeUPSStatusTopic, 1, std::bind(&CRos2SystemHealthSubscriber::OnUPSStatus, this, _1));
}

void CRos2SystemHealthSubscriber::Deinitialize()
{
  m_upsStatusSubscriber.reset();
  m_telemetrySubscriber.reset();
}

bool CRos2SystemHealthSubscriber::IsActive(std::chrono::milliseconds timeout,
                                           SystemActivitySource source) const
{
  std::lock_guard lock(m_mutex);
  std::chrono::steady_clock::time_point last;
  switch (source)
  {
    case SystemActivitySource::Any:
      last = std::max({m_lastTelemetry, m_lastUPS, m_lastProperty});
      break;
    case SystemActivitySource::Telemetry:
      last = m_lastTelemetry;
      break;
    case SystemActivitySource::UPS:
      last = m_lastUPS;
      break;
    case SystemActivitySource::Property:
      last = m_lastProperty;
      break;
  }
  return last != std::chrono::steady_clock::time_point{} &&
         std::chrono::steady_clock::now() - last < timeout;
}

CTemperature CRos2SystemHealthSubscriber::CPUTemperature() const
{
  std::lock_guard<std::mutex> lock(m_mutex);

  return m_cpuTemperature;
}

std::string CRos2SystemHealthSubscriber::CPUThermalState(bool advisory) const
{
  std::lock_guard lock(m_mutex);
  return advisory ? m_advisoryThermalState : m_cpuThermalState;
}

std::optional<float> CRos2SystemHealthSubscriber::CPUUtilization() const
{
  std::lock_guard<std::mutex> lock(m_mutex);

  return m_cpuUtilization;
}

std::optional<double> CRos2SystemHealthSubscriber::CPUFrequencyHz() const
{
  std::lock_guard<std::mutex> lock(m_mutex);

  return m_cpuFrequencyHz;
}

std::optional<float> CRos2SystemHealthSubscriber::MemoryUtilization() const
{
  std::lock_guard<std::mutex> lock(m_mutex);

  return m_memoryUtilization;
}

MemoryUsage CRos2SystemHealthSubscriber::GetMemoryUsage() const
{
  std::lock_guard lock(m_mutex);
  return m_memoryUsage;
}

std::optional<float> CRos2SystemHealthSubscriber::SystemPower() const
{
  std::lock_guard lock(m_mutex);
  return m_systemPower;
}

std::optional<float> CRos2SystemHealthSubscriber::InputVoltage() const
{
  std::lock_guard lock(m_mutex);
  return m_inputVoltage;
}

std::optional<float> CRos2SystemHealthSubscriber::BatteryCharge() const
{
  std::lock_guard<std::mutex> lock(m_mutex);

  return m_batteryCharge;
}

std::optional<float> CRos2SystemHealthSubscriber::BatteryLoad() const
{
  std::lock_guard<std::mutex> lock(m_mutex);

  return m_batteryLoadWatts;
}

UPSDetails CRos2SystemHealthSubscriber::GetUPSDetails() const
{
  std::lock_guard lock(m_mutex);
  return m_upsDetails;
}

void CRos2SystemHealthSubscriber::MarkActive()
{
  std::lock_guard<std::mutex> lock(m_mutex);
  m_lastProperty = std::chrono::steady_clock::now();
}

void CRos2SystemHealthSubscriber::OnSystemTelemetry(const SystemTelemetry::SharedPtr msg)
{
  std::lock_guard<std::mutex> lock(m_mutex);

  // Update the last active time
  m_lastTelemetry = std::chrono::steady_clock::now();

  // Update system health parameters
  m_cpuTemperature = std::isfinite(msg->cpu_temperature)
                         ? CTemperature::CreateFromCelsius(msg->cpu_temperature)
                         : CTemperature{};
  m_cpuThermalState = msg->cpu_thermal_state;
  m_advisoryThermalState =
      AdvisoryThermalState(m_cpuThermalState, msg->cpu_temperature, msg->cpu_thermal_limit);
  m_cpuUtilization = FiniteReading(msg->cpu_utilization);
  m_cpuFrequencyHz = FiniteReading(msg->cpu_frequency_ghz * 1'000'000'000.0);
  m_memoryUtilization = FiniteReading(msg->memory_utilization);
  m_memoryUsage = {msg->memory_used_bytes, msg->memory_free_bytes, msg->memory_total_bytes};
  m_systemPower = FiniteReading(msg->system_power);
  m_inputVoltage = FiniteReading(msg->input_voltage);

  if (!m_hasUpsStatus)
  {
    m_batteryCharge = msg->has_battery ? FiniteReading(msg->battery_percent) : std::nullopt;
    m_batteryLoadWatts = msg->has_battery && !msg->power_plugged ? m_systemPower : std::nullopt;
  }
}

void CRos2SystemHealthSubscriber::OnUPSStatus(const UPSStatus::SharedPtr msg)
{
  std::lock_guard<std::mutex> lock(m_mutex);

  m_lastUPS = std::chrono::steady_clock::now();

  m_hasUpsStatus = true;
  // The UPS publisher forwards NUT battery.runtime in seconds
  m_upsDetails = {msg->status, std::chrono::seconds{msg->battery_runtime}};
  m_batteryCharge = static_cast<float>(msg->battery_charge);
  m_batteryLoadWatts = FiniteReading(msg->load);
}
