/*
 *  Copyright (C) 2014-2018 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#pragma once

#include "games/controllers/ControllerTypes.h"
#include "games/controllers/spatial/ControllerAnimation.h"
#include "guilib/GUIImage.h"
#include "spatial/IPoseSource.h"
#include "utils/math/Quaternion.h"

#include <functional>
#include <mutex>
#include <optional>

namespace KODI
{
namespace GAME
{
/*!
 * \ingroup games
 */
class CGUIGameController : public CGUIImage
{
public:
  CGUIGameController(int parentID,
                     int controlID,
                     float posX,
                     float posY,
                     float width,
                     float height,
                     const CTextureInfo& texture);
  CGUIGameController(const CGUIGameController& from);

  ~CGUIGameController() override = default;

  // implementation of CGUIControl via CGUIImage
  CGUIGameController* Clone() const override;
  void DoRender() override;
  void Process(unsigned int currentTime, CDirtyRegionList& dirtyregions) override;
  void Render() override;
  void FreeResources(bool immediately = false) override;
  void SetCamera(const CPoint& camera) override;
  void UpdateInfo(const CGUIListItem* item = nullptr) override;

  // GUI functions
  using PoseSourceResolver =
      std::function<std::shared_ptr<SPATIAL::IPoseSource>(const std::string&)>;
  void SetPoseSource(const GUILIB::GUIINFO::CGUIInfoLabel& source, PoseSourceResolver resolve = {});
  void SetPoseFit(bool fit) { m_poseFit = fit; }
  void SetMotionFrame(const CTextureInfo& texture);
  void SetControllerID(const GUILIB::GUIINFO::CGUIInfoLabel& controllerId);
  void SetControllerAddress(const GUILIB::GUIINFO::CGUIInfoLabel& controllerAddress);
  void SetControllerDiffuse(const GUILIB::GUIINFO::CGUIInfoColor& color);
  void SetPortAddress(const GUILIB::GUIINFO::CGUIInfoLabel& portAddress);
  void SetPeripheralLocation(const GUILIB::GUIINFO::CGUIInfoLabel& peripheralLocation);

  // Game functions
  void ActivateController(const std::string& controllerId);
  void ActivateController(const ControllerPtr& controller);
  std::string GetPortAddress();
  std::string GetPeripheralLocation();
  void SetDeviceLocation(const std::string& location);

private:
  // GUI functions
  CRect MotionFrameRect() const;
  void SetActivation(float activation);
  bool Animate(unsigned int currentTime) override;
  UTILS::Quaternion ReadPoseRotation();
  void FitPose(TransformMatrix& rotation, const CRect& image, const CPoint& center) const;
  CControllerAnimation m_animation;
  std::optional<GUILIB::GUIINFO::CGUIInfoLabel> m_poseSourceInfo;
  PoseSourceResolver m_resolvePoseSource;
  std::string m_poseSourceName;
  std::shared_ptr<SPATIAL::IPoseSource> m_poseSource;
  bool m_poseFit{false};
  UTILS::Quaternion m_orientation;
  std::unique_ptr<CGUITexture> m_motionFrame;
  bool m_useCenteredCamera{true};

  // GUI parameters
  GUILIB::GUIINFO::CGUIInfoLabel m_controllerIdInfo;
  GUILIB::GUIINFO::CGUIInfoLabel m_controllerAddressInfo;
  GUILIB::GUIINFO::CGUIInfoColor m_controllerDiffuse;
  GUILIB::GUIINFO::CGUIInfoLabel m_portAddressInfo;
  GUILIB::GUIINFO::CGUIInfoLabel m_peripheralLocationInfo;

  // Game parameters
  ControllerPtr m_currentController;
  std::string m_portAddress;
  std::string m_peripheralLocation;

  // Synchronization parameters
  std::mutex m_mutex;
};
} // namespace GAME
} // namespace KODI
