/*
 *  Copyright (C) 2021-2026 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#pragma once

#include <memory>
#include <string>
#include <vector>

class CGUIInfoManager;

namespace KODI
{
namespace SMART_HOME
{
class CSmartHomeGuiInfo;
class IRos2;

class CSmartHomeServices
{
public:
  CSmartHomeServices();
  ~CSmartHomeServices();

  void Initialize(CGUIInfoManager* guiInfoManager);
  void Deinitialize();

  // Smart home subsystems
  IRos2* Ros2() { return m_ros2.get(); }

private:
  static std::vector<std::string> GetCmdLineArgs();

  // Subsystems
  std::unique_ptr<CSmartHomeGuiInfo> m_guiInfo;
  std::unique_ptr<IRos2> m_ros2;
};

} // namespace SMART_HOME
} // namespace KODI
