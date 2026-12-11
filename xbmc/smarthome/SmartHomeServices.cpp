/*
 *  Copyright (C) 2021-2026 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#include "SmartHomeServices.h"

#include "ServiceBroker.h"
#include "application/AppParams.h"
#include "smarthome/guiinfo/SmartHomeGuiInfo.h"
#include "smarthome/ros2/Ros2.h"
#include "utils/log.h"

#include <exception>

using namespace KODI;
using namespace SMART_HOME;

CSmartHomeServices::CSmartHomeServices()
#if defined(HAS_ROS2)
  : m_ros2(std::make_unique<CRos2>(GetCmdLineArgs()))
#endif
{
}

CSmartHomeServices::~CSmartHomeServices() = default;

void CSmartHomeServices::Initialize(CGUIInfoManager* guiInfoManager)
{
  CLog::Log(LOGDEBUG, "SMARTHOME: Initializing services");

  if (m_ros2)
  {
    try
    {
      m_ros2->Initialize();
    }
    catch (const std::exception& e)
    {
      CLog::Log(LOGERROR, "ROS2: Failed to initialize ROS: {}", e.what());
      m_ros2->Deinitialize();
      m_ros2.reset();
      return;
    }

    if (guiInfoManager != nullptr)
    {
      m_guiInfo = std::make_unique<CSmartHomeGuiInfo>(
          *guiInfoManager, *m_ros2->GetPropertyHUD(), *m_ros2->GetVehicleHUD());
      m_guiInfo->Initialize();
    }
  }
}

void CSmartHomeServices::Deinitialize()
{
  CLog::Log(LOGDEBUG, "SMARTHOME: Deinitializing services");

  if (m_guiInfo)
  {
    m_guiInfo->Deinitialize();
    m_guiInfo.reset();
  }

  if (m_ros2)
    m_ros2->Deinitialize();

  CLog::Log(LOGDEBUG, "SMARTHOME: Services deinitialized");
}

std::vector<std::string> CSmartHomeServices::GetCmdLineArgs()
{
  std::vector<std::string> args;

  auto appParams = CServiceBroker::GetAppParams();
  if (appParams)
    args = appParams->GetRawArgs();

  return args;
}
