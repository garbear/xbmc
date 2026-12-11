/*
 *  Copyright (C) 2022-2026 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#include "SmartHomeGuiInfo.h"

#include "GUIInfoManager.h"
#include "ServiceBroker.h"
#include "guilib/guiinfo/GUIInfo.h"
#include "guilib/guiinfo/GUIInfoLabels.h"
#include "language/LangInfo.h"
#include "peripherals/PeripheralTypes.h"
#include "smarthome/SmartHomeServices.h"
#include "smarthome/guiinfo/IPowerMeterHUD.h"
#include "smarthome/guiinfo/IPropertyHUD.h"
#include "smarthome/guiinfo/ISystemHealthHUD.h"
#include "smarthome/guiinfo/IVehicleHUD.h"
#include "smarthome/guiinfo/SmartHomeProperty.h"
#include "smarthome/guiinfo/VehicleLabel.h"
#include "smarthome/ros2/IRos2.h"
#include "utils/StringUtils.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <optional>
using namespace KODI;
using namespace SMART_HOME;

namespace
{
std::string FormatPercent(std::optional<float> percent)
{
  return percent ? StringUtils::Format("{:.0f} %", std::round(*percent)) : "";
}

std::string FormatFrequency(double frequencyHz)
{
  if (frequencyHz < 0.0)
    return "";

  constexpr double kHz = 1'000.0;
  constexpr double MHz = 1'000'000.0;
  constexpr double GHz = 1'000'000'000.0;

  if (frequencyHz >= GHz)
    return StringUtils::Format("{:.2f} GHz", frequencyHz / GHz);

  if (frequencyHz >= MHz)
    return StringUtils::Format("{:.1f} MHz", frequencyHz / MHz);

  if (frequencyHz >= kHz)
    return StringUtils::Format("{:.0f} KHz", frequencyHz / kHz);

  return StringUtils::Format("{:.0f} Hz", frequencyHz);
}
} // namespace

CSmartHomeGuiInfo::CSmartHomeGuiInfo(CGUIInfoManager& infoManager,
                                     IPropertyHUD& propertyHud,
                                     IVehicleHUD& vehicleHud,
                                     ISystemHealthHUD& systemHealthHud,
                                     IPowerMeterHUD& powerMeterHud)
  : m_infoManager(infoManager),
    m_propertyHud(propertyHud),
    m_vehicleHud(vehicleHud),
    m_systemHealthHud(systemHealthHud),
    m_powerMeterHud(powerMeterHud)
{
}

CSmartHomeGuiInfo::~CSmartHomeGuiInfo() = default;

void CSmartHomeGuiInfo::Initialize()
{
  m_infoManager.RegisterInfoProvider(this);
}

void CSmartHomeGuiInfo::Deinitialize()
{
  m_infoManager.UnregisterInfoProvider(this);
}

bool CSmartHomeGuiInfo::GetLabel(std::string& value,
                                 const CFileItem* item,
                                 int contextWindow,
                                 const GUILIB::GUIINFO::CGUIInfo& info,
                                 std::string* fallback) const
{
  switch (info.GetInfo())
  {
    ///////////////////////////////////////////////////////////////////////////////////////////////
    // SMARTHOME_*
    ///////////////////////////////////////////////////////////////////////////////////////////////
    case SMARTHOME_PROPERTY:
    {
      const auto type = SmartHomePropertyTypeFromString(info.GetData6());
      if (!type)
        break;

      const auto property = m_propertyHud.Property(info.GetData3(), info.GetData5(), *type,
                                                   std::chrono::seconds(info.GetData4()));
      if (!property)
      {
        value.clear();
        return true;
      }

      FormatSmartHomeProperty(*property, info.GetData7(), value);
      return true;
    }
    case SMARTHOME_POWER_METER_VOLTAGE:
    case SMARTHOME_POWER_METER_CURRENT:
    case SMARTHOME_POWER_METER_POWER:
    {
      const auto reading = m_powerMeterHud.PowerMeter(info.GetData3(), info.GetData5());
      if (!reading)
      {
        value.clear();
        return true;
      }

      double number;
      switch (info.GetInfo())
      {
        case SMARTHOME_POWER_METER_VOLTAGE:
          number = reading->voltage;
          break;
        case SMARTHOME_POWER_METER_CURRENT:
          number = reading->current;
          break;
        default:
          number = reading->power;
          break;
      }

      FormatSmartHomeNumber(number, info.GetData7(), value);
      return true;
    }
    case SMARTHOME_POWER_METER_CURRENT_SHARE:
    {
      const auto share =
          m_powerMeterHud.CurrentShare(info.GetData3(), info.GetData5(), info.GetData6());
      if (!share)
      {
        value.clear();
        return true;
      }

      FormatSmartHomeNumber(*share, info.GetData7(), value);
      return true;
    }
    case SMARTHOME_CPU_TEMPERATURE:
    {
      const std::string systemName = info.GetData3();
      if (!systemName.empty())
      {
        const CTemperature cpuTemperature = m_systemHealthHud.CPUTemperature(systemName);
        value = cpuTemperature.IsValid() ? g_langInfo.GetTemperatureAsString(cpuTemperature) : "";
        return true;
      }
      break;
    }
    case SMARTHOME_CPU_THERMAL_STATE:
      value = m_systemHealthHud.CPUThermalState(info.GetData3(), info.GetData2() != 0);
      return true;
    case SMARTHOME_CPU_UTILIZATION:
    {
      const std::string systemName = info.GetData3();
      if (!systemName.empty())
      {
        value = FormatPercent(m_systemHealthHud.CPUUtilization(systemName));
        return true;
      }
      break;
    }
    case SMARTHOME_CPU_FREQUENCY:
    {
      const std::string systemName = info.GetData3();
      if (!systemName.empty())
      {
        const auto cpuFrequencyHz = m_systemHealthHud.CPUFrequencyHz(systemName);
        value = cpuFrequencyHz ? FormatFrequency(*cpuFrequencyHz) : "";
        return true;
      }
      break;
    }
    case SMARTHOME_RAM_UTILIZATION:
    {
      const std::string systemName = info.GetData3();
      if (!systemName.empty())
      {
        value = FormatPercent(m_systemHealthHud.MemoryUtilization(systemName));
        return true;
      }
      break;
    }
    case SMARTHOME_RAM_USED:
    case SMARTHOME_RAM_FREE:
    case SMARTHOME_RAM_TOTAL:
    {
      const auto memory = m_systemHealthHud.GetMemoryUsage(info.GetData3());
      if (memory.totalBytes == 0)
      {
        value.clear();
        return true;
      }

      if (info.GetInfo() == SMARTHOME_RAM_USED)
        value = StringUtils::FormatFileSize(memory.usedBytes);
      else if (info.GetInfo() == SMARTHOME_RAM_FREE)
        value = StringUtils::FormatFileSize(memory.freeBytes);
      else
        value = StringUtils::FormatFileSize(memory.totalBytes);

      value.insert(value.find_last_of("0123456789") + 1, 1, ' ');
      return true;
    }
    case SMARTHOME_SYSTEM_POWER:
    {
      const auto power = m_systemHealthHud.SystemPower(info.GetData3());
      value = power ? StringUtils::Format("{:.1f} W", *power) : "";
      return true;
    }
    case SMARTHOME_INPUT_VOLTAGE:
    {
      const auto voltage = m_systemHealthHud.InputVoltage(info.GetData3());
      if (voltage)
        FormatSmartHomeNumber(static_cast<double>(*voltage),
                              info.GetData7().empty() ? "{:.2f} V" : info.GetData7(), value);
      else
        value.clear();
      return true;
    }
    case SMARTHOME_UPS_STATUS:
      value = m_systemHealthHud.GetUPSDetails(info.GetData3()).status;
      return true;
    case SMARTHOME_UPS_RUNTIME:
    {
      const auto runtime = m_systemHealthHud.GetUPSDetails(info.GetData3()).runtime;
      const auto minutes = std::chrono::duration_cast<std::chrono::minutes>(runtime).count();
      if (minutes > 0)
        value = StringUtils::Format("{} min", minutes);
      else
        value = runtime.count() > 0 ? "<1 min" : "";
      return true;
    }
    case SMARTHOME_BATTERY_CHARGE:
    {
      const std::string systemName = info.GetData3();
      if (!systemName.empty())
      {
        value = FormatPercent(m_systemHealthHud.BatteryCharge(systemName));
        return true;
      }
      break;
    }
    case SMARTHOME_CONTROLLER_BATTERY:
    case SMARTHOME_CONTROLLER_BATTERY_STATE:
    {
      const auto* ros2 = CServiceBroker::GetSmartHomeServices().Ros2();
      const auto battery = ros2->GetControllerBattery(info.GetData3());
      if (info.GetInfo() == SMARTHOME_CONTROLLER_BATTERY_STATE)
      {
        using enum PERIPHERALS::PeripheralBatteryState;
        switch (battery.state)
        {
          case CHARGING:
            value = "charging";
            break;
          case DISCHARGING:
            value = "discharging";
            break;
          case FULL:
            value = "full";
            break;
          default:
            value.clear();
            break;
        }
      }
      else
        value = battery.level >= 0 ? FormatPercent(battery.level) : "";
      return true;
    }
    case SMARTHOME_BATTERY_LOAD:
    {
      const std::string systemName = info.GetData3();
      if (!systemName.empty())
      {
        const auto batteryLoadWatts = m_systemHealthHud.BatteryLoad(systemName);
        value =
            batteryLoadWatts ? StringUtils::Format("{:.0f} W", std::round(*batteryLoadWatts)) : "";
        return true;
      }
      break;
    }
    case SMARTHOME_FORWARD_SPEED:
    case SMARTHOME_FORWARD_SPEED_STD_DEV:
    {
      const auto vehicle = m_vehicleHud.GetVehicle(info.GetData3());
      value = FormatVehicleSpeed(info.GetInfo(), vehicle.velocity, std::chrono::steady_clock::now(),
                                 g_langInfo.GetSpeedUnit(), g_langInfo.GetSpeedUnitString());
      return true;
    }
    case SMARTHOME_ROLL:
    case SMARTHOME_ROLL_STD_DEV:
    case SMARTHOME_PITCH:
    case SMARTHOME_PITCH_STD_DEV:
    case SMARTHOME_YAW:
    case SMARTHOME_YAW_STD_DEV:
    case SMARTHOME_TILT:
    case SMARTHOME_TILT_STD_DEV:
    {
      const auto vehicle = m_vehicleHud.GetVehicle(info.GetData3());
      value =
          FormatVehicleAttitude(info.GetInfo(), vehicle.attitude, std::chrono::steady_clock::now());
      return true;
    }
    default:
      break;
  }

  return false;
}

bool CSmartHomeGuiInfo::GetInt(int& value,
                               const CGUIListItem* item,
                               int contextWindow,
                               const GUILIB::GUIINFO::CGUIInfo& info) const
{
  if (info.GetInfo() != SMARTHOME_POWER_METER_CURRENT_SHARE)
    return false;

  const auto share =
      m_powerMeterHud.CurrentShare(info.GetData3(), info.GetData5(), info.GetData6());
  if (!share)
    return false;

  value = std::clamp(static_cast<int>(std::lround(*share)), 0, 100);
  return true;
}

bool CSmartHomeGuiInfo::GetBool(bool& value,
                                const CGUIListItem* item,
                                int contextWindow,
                                const GUILIB::GUIINFO::CGUIInfo& info) const
{
  switch (info.GetInfo())
  {
    ///////////////////////////////////////////////////////////////////////////////////////////////
    // SMARTHOME_*
    ///////////////////////////////////////////////////////////////////////////////////////////////
    case SMARTHOME_IS_ACTIVE:
    {
      const std::string systemName = info.GetData3();
      if (!systemName.empty())
      {
        const int timeoutMs = info.GetData4();
        const auto timeout = timeoutMs > 0 ? std::chrono::milliseconds(timeoutMs)
                                           : ISystemHealthHUD::DefaultActiveTimeout();
        value = m_systemHealthHud.IsActive(systemName, timeout,
                                           static_cast<SystemActivitySource>(info.GetData2()));
        return true;
      }
      break;
    }
    default:
      break;
  }

  return false;
}
