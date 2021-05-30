/*
 *  Copyright (C) 2022-2026 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#include "SmartHomeGuiInfo.h"

#include "GUIInfoManager.h"
#include "LangInfo.h"
#include "guilib/guiinfo/GUIInfo.h"
#include "guilib/guiinfo/GUIInfoLabels.h"
#include "smarthome/guiinfo/IVehicleHUD.h"
#include "utils/StringUtils.h"

#include <cmath>

using namespace KODI;
using namespace SMART_HOME;

namespace
{
std::string FormatSpeed(double speedMps)
{
  if (!std::isfinite(speedMps))
    return "";

  const CSpeed speed = CSpeed::CreateFromMetresPerSecond(speedMps);
  if (!speed.IsValid())
    return "";

  return g_langInfo.GetSpeedAsString(speed, 1);
}
} // namespace

CSmartHomeGuiInfo::CSmartHomeGuiInfo(CGUIInfoManager& infoManager,
                                     IVehicleHUD& vehicleHud)
  : m_infoManager(infoManager), m_vehicleHud(vehicleHud)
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
    case SMARTHOME_FORWARD_SPEED:
    {
      const std::string vehicleName = info.GetData3();
      if (!vehicleName.empty())
      {
        const float speedMps = m_vehicleHud.ForwardSpeed(vehicleName);
        value = FormatSpeed(static_cast<double>(speedMps));
        return true;
      }
      break;
    }
    case SMARTHOME_FORWARD_SPEED_STD_DEV:
    {
      const std::string vehicleName = info.GetData3();
      if (!vehicleName.empty())
      {
        const float speedStdDevMps = m_vehicleHud.ForwardSpeedStdDev(vehicleName);
        value = FormatSpeed(static_cast<double>(speedStdDevMps));
        return true;
      }
      break;
    }
    case SMARTHOME_ROLL:
    {
      const std::string vehicleName = info.GetData3();
      if (!vehicleName.empty())
      {
        const float rollDegrees = m_vehicleHud.Roll(vehicleName);
        value = StringUtils::Format("{:.1f} °", rollDegrees);
        return true;
      }
      break;
    }
    case SMARTHOME_ROLL_STD_DEV:
    {
      const std::string vehicleName = info.GetData3();
      if (!vehicleName.empty())
      {
        const float rollStdDevDegrees = m_vehicleHud.RollStdDev(vehicleName);
        value = StringUtils::Format("{:.1f} °", rollStdDevDegrees);
        return true;
      }
      break;
    }
    case SMARTHOME_PITCH:
    {
      const std::string vehicleName = info.GetData3();
      if (!vehicleName.empty())
      {
        const float pitchDegrees = m_vehicleHud.Pitch(vehicleName);
        value = StringUtils::Format("{:.1f} °", pitchDegrees);
        return true;
      }
      break;
    }
    case SMARTHOME_PITCH_STD_DEV:
    {
      const std::string vehicleName = info.GetData3();
      if (!vehicleName.empty())
      {
        const float pitchStdDevDegrees = m_vehicleHud.PitchStdDev(vehicleName);
        value = StringUtils::Format("{:.1f} °", pitchStdDevDegrees);
        return true;
      }
      break;
    }
    case SMARTHOME_YAW:
    {
      const std::string vehicleName = info.GetData3();
      if (!vehicleName.empty())
      {
        const float yawDegrees = m_vehicleHud.Yaw(vehicleName);
        value = StringUtils::Format("{:.1f} °", yawDegrees);
        return true;
      }
      break;
    }
    case SMARTHOME_YAW_STD_DEV:
    {
      const std::string vehicleName = info.GetData3();
      if (!vehicleName.empty())
      {
        const float yawStdDevDegrees = m_vehicleHud.YawStdDev(vehicleName);
        value = StringUtils::Format("{:.1f} °", yawStdDevDegrees);
        return true;
      }
      break;
    }
    case SMARTHOME_TILT:
    {
      const std::string vehicleName = info.GetData3();
      if (!vehicleName.empty())
      {
        const float tiltDegrees = m_vehicleHud.Tilt(vehicleName);
        value = StringUtils::Format("{:.1f} °", tiltDegrees);
        return true;
      }
      break;
    }
    case SMARTHOME_TILT_STD_DEV:
    {
      const std::string vehicleName = info.GetData3();
      if (!vehicleName.empty())
      {
        const float tiltStdDevDegrees = m_vehicleHud.TiltStdDev(vehicleName);
        value = StringUtils::Format("{:.1f} °", tiltStdDevDegrees);
        return true;
      }
      break;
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
