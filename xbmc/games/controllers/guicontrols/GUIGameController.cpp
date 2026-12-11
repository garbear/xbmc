/*
 *  Copyright (C) 2014-2018 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#include "GUIGameController.h"

#include "FileItem.h"
#include "ServiceBroker.h"
#include "application/Application.h"
#include "games/GameServices.h"
#include "games/addons/input/GameClientTopology.h"
#include "games/agents/input/AgentInput.h"
#include "games/controllers/Controller.h"
#include "games/controllers/ControllerLayout.h"
#include "games/controllers/spatial/ControllerOrientation.h"
#include "guilib/GUIImageTransform.h"
#include "guilib/GUIListItem.h"
#include "guilib/GUITexture.h"
#include "input/InputManager.h"
#include "peripherals/Peripherals.h"
#include "peripherals/devices/PeripheralJoystick.h"
#include "utils/ItemProperties.h"
#include "utils/StringUtils.h"
#include "utils/log.h"
#include "windowing/GraphicContext.h"
#include "windowing/WinSystem.h"

#include <algorithm>
#include <cmath>
#include <mutex>
#include <numbers>
#include <tuple>

using namespace KODI;
using namespace GAME;

CGUIGameController::CGUIGameController(int parentID,
                                       int controlID,
                                       float posX,
                                       float posY,
                                       float width,
                                       float height,
                                       const CTextureInfo& texture)
  : CGUIImage(parentID, controlID, posX, posY, width, height, texture)
{
  // Initialize CGUIControl
  ControlType = GUICONTROL_GAMECONTROLLER;

  // Initialize CGUIImage
  SetAspectRatio(CAspectRatio::KEEP);
  if (!texture.filename.empty())
    SetFileName(texture.filename, true);
}

CGUIGameController::CGUIGameController(const CGUIGameController& from)
  : CGUIImage(from),
    m_poseSourceInfo(from.m_poseSourceInfo),
    m_resolvePoseSource(from.m_resolvePoseSource),
    m_poseSourceName(from.m_poseSourceInfo && from.m_poseSourceInfo->IsConstant()
                         ? from.m_poseSourceName
                         : std::string{}),
    m_poseFit(from.m_poseFit),
    m_motionFrame(from.m_motionFrame ? from.m_motionFrame->Clone() : nullptr),
    m_useCenteredCamera(from.m_useCenteredCamera),
    m_controllerIdInfo(from.m_controllerIdInfo),
    m_controllerAddressInfo(from.m_controllerAddressInfo),
    m_controllerDiffuse(from.m_controllerDiffuse),
    m_portAddressInfo(from.m_portAddressInfo),
    m_peripheralLocationInfo(from.m_peripheralLocationInfo),
    m_currentController(from.m_currentController),
    m_portAddress(from.m_portAddress),
    m_peripheralLocation(from.m_peripheralLocation)
{
  // Initialize CGUIControl
  ControlType = GUICONTROL_GAMECONTROLLER;

  // Initialize CGUIImage
  SetAspectRatio(CAspectRatio::KEEP);
}

CGUIGameController* CGUIGameController::Clone(void) const
{
  return new CGUIGameController(*this);
}

void CGUIGameController::DoRender()
{
  if (!m_motionFrame && m_orientation.SameRotation({}))
    CGUIImage::DoRender();
  else
    CServiceBroker::GetWinSystem()->GetGfxContext().DrawWithClipScissors(
        [this] { CGUIImage::DoRender(); });
}

CRect CGUIGameController::MotionFrameRect() const
{
  const float aspect = CServiceBroker::GetWinSystem()->GetGfxContext().GetScalingPixelRatio();
  const CRect bounds = CGUIControl::CalcRenderRegion();
  const float side = std::min(bounds.Width() * aspect, bounds.Height());
  const CPoint center{(bounds.x1 + bounds.x2) * 0.5f, (bounds.y1 + bounds.y2) * 0.5f};
  return {center.x - side * 0.5f / aspect, center.y - side * 0.5f,
          center.x + side * 0.5f / aspect, center.y + side * 0.5f};
}

void CGUIGameController::SetMotionFrame(const CTextureInfo& texture)
{
  m_motionFrame.reset(CGUITexture::CreateTexture(0, 0, 0, 0, texture));
}

void CGUIGameController::Process(unsigned int currentTime, CDirtyRegionList& dirtyregions)
{
  CGUIImage::Process(currentTime, dirtyregions);
  if (!m_motionFrame)
    return;

  const CRect rect = MotionFrameRect();
  m_motionFrame->SetPosition(rect.x1, rect.y1);
  m_motionFrame->SetWidth(rect.Width());
  m_motionFrame->SetHeight(rect.Height());
  if (m_motionFrame->Process(currentTime))
    MarkDirtyRegion();

  // The two end faces bound the box even when its middle plane is edge-on.
  auto& gfx = CServiceBroker::GetWinSystem()->GetGfxContext();
  const float halfDepth = rect.Height() * 0.5f;
  for (float z : {-halfDepth, halfDepth})
  {
    gfx.AddTransform(TransformMatrix::CreateTranslation(0, 0, z));
    m_renderRegion.Union(gfx.GenerateAABB(rect));
    gfx.RemoveTransform();
  }
}

void CGUIGameController::Render()
{
  if (m_motionFrame)
  {
    const CRect rect = MotionFrameRect();
    if (!rect.IsEmpty())
    {
      auto& gfx = CServiceBroker::GetWinSystem()->GetGfxContext();
      const auto drawFace = [&](const TransformMatrix& face, float opacity)
      {
        gfx.AddTransform(face * TransformMatrix::CreateFader(opacity));
        m_motionFrame->Render();
        gfx.RemoveTransform();
      };

      const float halfDepth = rect.Height() * 0.5f;
      for (float z : {-halfDepth, halfDepth})
        drawFace(TransformMatrix::CreateTranslation(0, 0, z), 0.7f);

      const float x = (rect.x1 + rect.x2) * 0.5f;
      const float y = (rect.y1 + rect.y2) * 0.5f;
      const auto toOrigin = TransformMatrix::CreateTranslation(-x, -y);
      constexpr float quarterTurn = std::numbers::pi_v<float> * 0.5f;
      TransformMatrix side;
      side.SetYRotation(quarterTurn, 0, 0);
      side *= TransformMatrix::CreateScaler(2.0f * halfDepth / rect.Width(), 1.0f);
      for (float edge : {rect.x1, rect.x2})
        drawFace(TransformMatrix::CreateTranslation(edge, y) * side * toOrigin, 0.7f);

      TransformMatrix cap;
      cap.SetXRotation(quarterTurn, 0, 0);
      for (float edge : {rect.y1, rect.y2})
        drawFace(TransformMatrix::CreateTranslation(x, edge) * cap * toOrigin,
                 edge == rect.y1 ? 1.0f : 0.7f);
    }
  }
  CGUIImage::Render();
}

void CGUIGameController::FreeResources(bool immediately)
{
  if (m_motionFrame)
    m_motionFrame->FreeResources(immediately);
  m_poseSource.reset();
  m_animation = {};
  CGUIImage::FreeResources(immediately);
}

void CGUIGameController::SetCamera(const CPoint& camera)
{
  m_useCenteredCamera = false;
  CGUIImage::SetCamera(camera);
}

UTILS::Quaternion CGUIGameController::ReadPoseRotation()
{
  const auto now = std::chrono::steady_clock::now();
  if (m_poseSourceInfo)
  {
    if (!IsVisible())
    {
      m_poseSource.reset();
      return {};
    }

    std::shared_ptr<SPATIAL::IPoseSource> source;
    if (StringUtils::StartsWithNoCase(m_poseSourceName, "peripherals://"))
      source = std::dynamic_pointer_cast<PERIPHERALS::CPeripheralJoystick>(
          CServiceBroker::GetPeripherals().GetByPath(m_poseSourceName));
    else if (m_resolvePoseSource && !m_poseSourceName.empty())
    {
      if (!m_poseSource)
        m_poseSource = m_resolvePoseSource(m_poseSourceName);
      source = m_poseSource;
    }
    return CControllerAnimation::PhysicalRotation(source ? source->GetPoseSample() : std::nullopt,
                                                  now);
  }

  std::string portAddress;
  std::string peripheralLocation;

  {
    std::lock_guard<std::mutex> lock(m_mutex);
    portAddress = m_portAddress;
    peripheralLocation = m_peripheralLocation;
  }

  // Highlight the controller if it is active
  float activation = 0.0f;

  PERIPHERALS::PeripheralPtr device;
  if (!portAddress.empty())
  {
    const auto& agents = CServiceBroker::GetGameServices().AgentInput();

    activation = agents.GetGamePortActivation(portAddress);

    if (peripheralLocation.empty())
      device = agents.GetPortPeripheral(portAddress);
  }

  if (StringUtils::StartsWith(peripheralLocation, "peripherals://"))
  {
    device = CServiceBroker::GetPeripherals().GetByPath(peripheralLocation);
    if (device)
      activation = std::max(device->GetActivation(), activation);
  }

  SetActivation(activation);
  if (device && device->Type() == PERIPHERALS::PERIPHERAL_JOYSTICK &&
      g_application.IsAppFocused() && CServiceBroker::GetInputManager().IsControllerEnabled())
  {
    const auto& joystick = static_cast<const PERIPHERALS::CPeripheralJoystick&>(*device);
    if (const auto attitude = joystick.GetPose())
    {
      m_animation.Update(*attitude, joystick.GetNeutralOrientation());
      return m_animation.GetRotation(now);
    }
  }
  m_animation = {};
  return {};
}

bool CGUIGameController::Animate(unsigned int currentTime)
{
  const bool animated = CGUIImage::Animate(currentTime);
  const auto orientation = ControllerIconRotationInView(ReadPoseRotation());

  const bool changed = !m_orientation.SameRotation(orientation);
  if (changed)
    m_orientation = orientation;

  if (m_useCenteredCamera)
    m_hasCamera = false;

  if (m_motionFrame || !m_orientation.SameRotation({}))
  {
    const CRect rect = m_motionFrame ? MotionFrameRect() : CalcRenderRegion();
    if (rect.IsEmpty())
      return animated || changed;

    const auto& gfx = CServiceBroker::GetWinSystem()->GetGfxContext();

    const CPoint center{(rect.x1 + rect.x2) * 0.5f, (rect.y1 + rect.y2) * 0.5f};

    if (m_useCenteredCamera && !gfx.HasCustomCamera())
      CGUIImage::SetCamera(gfx.GetCameraForPoint(center, m_transform));

    const float aspect = gfx.GetScalingPixelRatio();

    // Keep even the nearest corner beyond the camera's near plane.
    const float distance = m_motionFrame ? 2.4f * rect.Height()
                                         : 1.1f * std::hypot(aspect * rect.Width(), rect.Height());

    const float depthScale = gfx.GetHeight() * gfx.GetGUIScaleY() / distance;
    auto rotation = GUILIB::ImageRotation(m_orientation, center, aspect, depthScale);
    if (m_poseFit)
      FitPose(rotation, rect, center);
    m_transform *= rotation;
  }
  return animated || changed;
}

void CGUIGameController::FitPose(TransformMatrix& rotation,
                                 const CRect& image,
                                 const CPoint& center) const
{
  auto& gfx = CServiceBroker::GetWinSystem()->GetGfxContext();
  gfx.AddTransform(m_transform);
  if (m_hasCamera)
    gfx.SetCameraPosition(m_camera);
  const auto bounds = gfx.GenerateAABB(CGUIControl::CalcRenderRegion());
  const auto fits = [&](const TransformMatrix& transform)
  {
    gfx.AddTransform(transform);
    const auto area = gfx.GenerateAABB(image);
    gfx.RemoveTransform();
    return area.x1 >= bounds.x1 && area.y1 >= bounds.y1 && area.x2 <= bounds.x2 &&
           area.y2 <= bounds.y2;
  };
  if (!fits(rotation))
  {
    float low = 0;
    float high = 1;
    TransformMatrix shrink;
    for (unsigned int i = 0; i < 10; ++i)
    {
      const float scale = (low + high) * 0.5f;
      shrink.SetScaler(scale, scale, center.x, center.y);
      if (fits(rotation * shrink))
        low = scale;
      else
        high = scale;
    }
    shrink.SetScaler(low, low, center.x, center.y);
    rotation *= shrink;
  }
  if (m_hasCamera)
    gfx.RestoreCameraPosition();
  gfx.RemoveTransform();
}

void CGUIGameController::SetPoseSource(const GUILIB::GUIINFO::CGUIInfoLabel& source,
                                       PoseSourceResolver resolve)
{
  m_poseSourceInfo = source;
  m_poseSourceName = source.IsConstant() ? source.GetLabel(m_parentID) : std::string{};
  m_resolvePoseSource = std::move(resolve);
  m_poseSource.reset();
  m_animation = {};
}

void CGUIGameController::UpdateInfo(const CGUIListItem* item /* = nullptr */)
{
  CGUIImage::UpdateInfo(item);

  if (m_poseSourceInfo)
  {
    const auto& source =
        item ? m_poseSourceInfo->GetItemLabel(item) : m_poseSourceInfo->GetLabel(m_parentID);
    if (m_poseSourceName != source)
    {
      m_poseSource.reset();
      m_poseSourceName = source;
    }
  }

  m_controllerDiffuse.Update(item);

  if (item != nullptr)
  {
    std::string controllerId;
    std::string portAddress;
    std::string peripheralLocation;

    if (item->HasProperty(ITEM::PROPERTY::ADDON_ID))
      controllerId = item->GetProperty(ITEM::PROPERTY::ADDON_ID).asString();

    if (controllerId.empty())
      controllerId = m_controllerIdInfo.GetItemLabel(item);

    portAddress = m_portAddressInfo.GetItemLabel(item);
    peripheralLocation = m_peripheralLocationInfo.GetItemLabel(item);

    std::string controllerAddress = m_controllerAddressInfo.GetItemLabel(item);
    if (!controllerAddress.empty())
      std::tie(portAddress, controllerId) = CGameClientTopology::SplitAddress(controllerAddress);

    std::lock_guard<std::mutex> lock(m_mutex);

    if (!controllerId.empty())
      ActivateController(controllerId);
    m_portAddress = portAddress;
    m_peripheralLocation = peripheralLocation;
  }
  else if (!m_peripheralLocationInfo.IsConstant())
    SetDeviceLocation(m_peripheralLocationInfo.GetLabel(m_parentID));
}

void CGUIGameController::SetControllerID(const GUILIB::GUIINFO::CGUIInfoLabel& controllerId)
{
  m_controllerIdInfo = controllerId;

  // Check if a controller ID is available without a listitem
  static const CFileItem empty;
  const std::string strControllerId = m_controllerIdInfo.GetItemLabel(&empty);
  if (!strControllerId.empty())
  {
    std::lock_guard<std::mutex> lock(m_mutex);
    ActivateController(strControllerId);
  }
}

void CGUIGameController::SetControllerAddress(
    const GUILIB::GUIINFO::CGUIInfoLabel& controllerAddress)
{
  m_controllerAddressInfo = controllerAddress;

  // Check if a controller address is available without a listitem
  static const CFileItem empty;
  const std::string strControllerAddress = m_controllerAddressInfo.GetItemLabel(&empty);
  if (!strControllerAddress.empty())
  {
    std::string controllerId;
    std::string portAddress;
    std::tie(portAddress, controllerId) = CGameClientTopology::SplitAddress(strControllerAddress);

    std::lock_guard<std::mutex> lock(m_mutex);
    ActivateController(controllerId);
    m_portAddress = portAddress;
  }
}

void CGUIGameController::SetControllerDiffuse(const GUILIB::GUIINFO::CGUIInfoColor& color)
{
  m_controllerDiffuse = color;
}

void CGUIGameController::SetPortAddress(const GUILIB::GUIINFO::CGUIInfoLabel& portAddress)
{
  m_portAddressInfo = portAddress;

  // Check if a port address is available without a listitem
  static const CFileItem empty;
  const std::string strPortAddress = m_portAddressInfo.GetItemLabel(&empty);
  if (!strPortAddress.empty())
  {
    std::lock_guard<std::mutex> lock(m_mutex);
    m_portAddress = strPortAddress;
  }
}

void CGUIGameController::SetPeripheralLocation(
    const GUILIB::GUIINFO::CGUIInfoLabel& peripheralLocation)
{
  m_peripheralLocationInfo = peripheralLocation;

  // Check if a port address is available without a listitem
  static const CFileItem empty;
  const std::string strPeripheralLocation = m_peripheralLocationInfo.GetItemLabel(&empty);
  if (!strPeripheralLocation.empty())
  {
    std::lock_guard<std::mutex> lock(m_mutex);
    m_peripheralLocation = strPeripheralLocation;
  }
}

void CGUIGameController::ActivateController(const std::string& controllerId)
{
  CGameServices& gameServices = CServiceBroker::GetGameServices();

  ControllerPtr controller = gameServices.GetController(controllerId);

  ActivateController(controller);
}

void CGUIGameController::ActivateController(const ControllerPtr& controller)
{
  m_currentController = controller;

  if (!m_info.IsEmpty())
    return;

  if (m_currentController)
    SetFileName(m_currentController->Layout().ImagePath());
  else
    SetFileName("");
}

std::string CGUIGameController::GetPortAddress()
{
  std::lock_guard<std::mutex> lock(m_mutex);
  return m_portAddress;
}

std::string CGUIGameController::GetPeripheralLocation()
{
  std::lock_guard<std::mutex> lock(m_mutex);
  return m_peripheralLocation;
}

void CGUIGameController::SetDeviceLocation(const std::string& location)
{
  std::lock_guard lock(m_mutex);
  m_peripheralLocation = location;
}

void CGUIGameController::SetActivation(float activation)
{
  // Validate parameters
  if (activation < 0.0f)
    activation = 0.0f;
  if (activation > 1.0f)
    activation = 1.0f;

  // Get diffuse color parts
  const uint8_t alpha = (m_controllerDiffuse >> 24) & 0xff;
  const uint8_t red = (m_controllerDiffuse >> 16) & 0xff;
  const uint8_t green = (m_controllerDiffuse >> 8) & 0xff;
  const uint8_t blue = m_controllerDiffuse & 0xff;

  // Merge the diffuse color with white as a portion of the activation
  const uint8_t newAlpha = static_cast<uint8_t>(0xff - (0xff - alpha) * activation);
  const uint8_t newRed = static_cast<uint8_t>(0xff - (0xff - red) * activation);
  const uint8_t newGreen = static_cast<uint8_t>(0xff - (0xff - green) * activation);
  const uint8_t newBlue = static_cast<uint8_t>(0xff - (0xff - blue) * activation);

  const UTILS::COLOR::Color activationColor =
      (newAlpha << 24) | (newRed << 16) | (newGreen << 8) | newBlue;

  if (CGUIImage::SetColorDiffuse(GUILIB::GUIINFO::CGUIInfoColor(activationColor)))
    CGUIImage::UpdateDiffuseColor(nullptr);
}
