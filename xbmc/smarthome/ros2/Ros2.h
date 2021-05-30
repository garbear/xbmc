/*
 *  Copyright (C) 2021-2026 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#pragma once

#include "IRos2.h"

#include <memory>
#include <string>
#include <vector>

namespace KODI
{
namespace SMART_HOME
{

class CRos2Node;

class CRos2 : public IRos2
{
public:
  explicit CRos2(std::vector<std::string> cmdLineArgs);
  ~CRos2() override;

  // Implementation of IRos2
  void Initialize() override;
  void Deinitialize() override;
  std::shared_ptr<IImuOrientation> SubscribeOrientation(const std::string& topic) override;
  virtual IVehicleHUD* GetVehicleHUD() const override;

private:
  // Construction parameters
  std::vector<std::string> m_cmdLineArgs;

  // ROS parameters
  std::unique_ptr<CRos2Node> m_node;
};
} // namespace SMART_HOME
} // namespace KODI
