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
#include "games/GameServices.h"
#include "games/addons/input/GameClientTopology.h"
#include "games/agents/input/AgentInput.h"
#include "games/controllers/Controller.h"
#include "games/controllers/ControllerLayout.h"
#include "games/controllers/spatial/ControllerOrientation.h"
#include "guilib/GUIImageTransform.h"
#include "guilib/GUIListItem.h"
#include "guilib/GUITexture.h"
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
}

CGUIGameController::CGUIGameController(const CGUIGameController& from)
  : CGUIImage(from),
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
  if (m_orientation.SameRotation({}))
    CGUIImage::DoRender();
  else
    CServiceBroker::GetWinSystem()->GetGfxContext().DrawWithClipScissors(
        [this] { CGUIImage::DoRender(); });
}

void CGUIGameController::SetCamera(const CPoint& camera)
{
  m_useCenteredCamera = false;
  CGUIImage::SetCamera(camera);
}

bool CGUIGameController::Animate(unsigned int currentTime)
{
  const bool animated = CGUIImage::Animate(currentTime);
  UTILS::Quaternion orientation;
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

  if (device && device->Type() == PERIPHERALS::PERIPHERAL_JOYSTICK)
  {
    const auto& joystick = static_cast<const PERIPHERALS::CPeripheralJoystick&>(*device);
    orientation = ControllerIconRotationInView(joystick.GetIconRotation());
  }

  SetActivation(activation);

  const bool changed = !m_orientation.SameRotation(orientation);
  if (changed)
    m_orientation = orientation;

  if (m_useCenteredCamera)
    m_hasCamera = false;

  if (!m_orientation.SameRotation({}))
  {
    const CRect rect = CalcRenderRegion();
    if (rect.IsEmpty())
      return animated || changed;

    const auto& gfx = CServiceBroker::GetWinSystem()->GetGfxContext();

    const CPoint center{(rect.x1 + rect.x2) * 0.5f, (rect.y1 + rect.y2) * 0.5f};

    if (m_useCenteredCamera && !gfx.HasCustomCamera())
      CGUIImage::SetCamera(gfx.GetCameraForPoint(center, m_transform));

    const float aspect = gfx.GetScalingPixelRatio();

    // Frame the image from just over one diagonal away. Even its nearest
    // corner stays beyond the GUI camera's near plane at half its distance.
    const float distance = 1.1f * std::hypot(aspect * rect.Width(), rect.Height());

    const float depthScale = gfx.GetHeight() * gfx.GetGUIScaleY() / distance;
    m_transform *= GUILIB::ImageRotation(m_orientation, center, aspect, depthScale);
  }
  return animated || changed;
}

void CGUIGameController::UpdateInfo(const CGUIListItem* item /* = nullptr */)
{
  CGUIImage::UpdateInfo(item);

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
