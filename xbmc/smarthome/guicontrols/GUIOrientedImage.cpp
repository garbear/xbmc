/*
 *  Copyright (C) 2026 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#include "GUIOrientedImage.h"

#include "ServiceBroker.h"
#include "guilib/guiinfo/GUIInfoLabel.h"
#include "smarthome/SmartHomeServices.h"
#include "smarthome/guicontrols/ImuImageTransform.h"
#include "smarthome/ros2/IRos2.h"
#include "windowing/GraphicContext.h"
#include "windowing/WinSystem.h"

#include <utility>

using namespace KODI::SMART_HOME;

CGUIOrientedImage::CGUIOrientedImage(int parentID,
                                     int controlID,
                                     float posX,
                                     float posY,
                                     float width,
                                     float height,
                                     const CTextureInfo& texture,
                                     std::string topic,
                                     bool fit,
                                     unsigned int idleSpinPeriod)
  : CGUIImage(parentID, controlID, posX, posY, width, height, texture),
    m_topic(std::move(topic)),
    m_fit(fit),
    m_idleSpinPeriod(idleSpinPeriod)
{
}

void CGUIOrientedImage::SetCamera(const CPoint& camera)
{
  // An explicit skin camera takes precedence over the centered default
  m_useCenteredCamera = false;
  CGUIImage::SetCamera(camera);
}

void CGUIOrientedImage::AllocResources()
{
  CGUIImage::AllocResources();
  if (auto* ros = CServiceBroker::GetSmartHomeServices().Ros2(); ros && !m_subscription)
  {
    const std::string topic = GUILIB::GUIINFO::CGUIInfoLabel::GetLabel(m_topic, GetParentID());
    if (!topic.empty())
      m_subscription = ros->SubscribeOrientation(topic);
  }
}

void CGUIOrientedImage::FreeResources(bool immediately)
{
  m_subscription.reset();
  m_animation = {};
  CGUIImage::FreeResources(immediately);
}

bool CGUIOrientedImage::Animate(unsigned int currentTime)
{
  const bool animated = CGUIImage::Animate(currentTime);
  auto reading = m_subscription ? m_subscription->GetOrientation() : std::nullopt;
  const bool changed = m_animation.Update(currentTime, reading, m_idleSpinPeriod);
  const float cx = GetXPosition() + GetWidth() * 0.5f;
  const float cy = GetYPosition() + GetHeight() * 0.5f;
  if (m_useCenteredCamera)
    CGUIImage::SetCamera({cx, cy});

  if (m_animation.Orientation() != CImuImageAnimation::LEVEL)
  {
    auto& gfx = CServiceBroker::GetWinSystem()->GetGfxContext();
    const auto rotation =
        ImuImageTransform(m_animation.Orientation(), cx, cy, gfx.GetScalingPixelRatio());
    if (m_fit)
    {
      const CRect image = CGUIImage::CalcRenderRegion();
      const CRect viewport = CGUIControl::CalcRenderRegion();
      // Animate runs before Kodi pushes this control's camera. Use the same
      // camera for the fit as DoProcess and DoRender use for the image.
      gfx.SetCameraPosition(m_camera);
      gfx.AddTransform(m_transform);
      const CRect bounds = gfx.GenerateAABB(viewport);
      auto fits = [&](const TransformMatrix& transform)
      {
        gfx.AddTransform(transform);
        const CRect area = gfx.GenerateAABB(image);
        gfx.RemoveTransform();
        return area.x1 >= bounds.x1 && area.y1 >= bounds.y1 && area.x2 <= bounds.x2 &&
               area.y2 <= bounds.y2;
      };
      TransformMatrix fitted = rotation;
      if (!image.IsEmpty() && !fits(rotation))
      {
        // Find the largest uniform scale around the pivot that fits. Ten
        // halvings resolve a 1024-pixel image to within one pixel.
        float low = 0.0f;
        float high = 1.0f;
        for (unsigned int i = 0; i < 10; ++i)
        {
          const float scale = (low + high) * 0.5f;
          TransformMatrix scaled;
          scaled.SetScaler(scale, scale, cx, cy);
          if (fits(rotation * scaled))
            low = scale;
          else
            high = scale;
        }
        TransformMatrix shrink;
        shrink.SetScaler(low, low, cx, cy);
        fitted *= shrink;
      }
      gfx.RemoveTransform();
      gfx.RestoreCameraPosition();
      m_transform *= fitted;
    }
    else
      m_transform *= rotation;
  }
  return animated || changed;
}
