/*
 *  Copyright (C) 2022-2026 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#include "SmartHomeGuiInfo.h"

#include "GUIInfoManager.h"
#include "guilib/guiinfo/GUIInfo.h"
#include "guilib/guiinfo/GUIInfoLabels.h"
#include "language/LangInfo.h"
#include "smarthome/guiinfo/IPropertyHUD.h"
#include "smarthome/guiinfo/IVehicleHUD.h"
#include "smarthome/guiinfo/SmartHomeProperty.h"
#include "smarthome/guiinfo/VehicleLabel.h"

#include <chrono>

using namespace KODI;
using namespace SMART_HOME;

CSmartHomeGuiInfo::CSmartHomeGuiInfo(CGUIInfoManager& infoManager,
                                     IPropertyHUD& propertyHud,
                                     IVehicleHUD& vehicleHud)
  : m_infoManager(infoManager), m_propertyHud(propertyHud), m_vehicleHud(vehicleHud)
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
  return false;
}

bool CSmartHomeGuiInfo::GetBool(bool& value,
                                const CGUIListItem* item,
                                int contextWindow,
                                const GUILIB::GUIINFO::CGUIInfo& info) const
{
  return false;
}
