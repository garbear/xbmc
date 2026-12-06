/*
 *  Copyright (C) 2026 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#pragma once

#include "guilib/GUIImage.h"
#include "smarthome/guicontrols/IImuOrientation.h"
#include "smarthome/guicontrols/ImuImageAnimation.h"

#include <memory>
#include <string>

namespace KODI::SMART_HOME
{
class CGUIOrientedImage : public CGUIImage
{
public:
  CGUIOrientedImage(int parentID,
                    int controlID,
                    float posX,
                    float posY,
                    float width,
                    float height,
                    const CTextureInfo& texture,
                    std::string topic,
                    bool fit,
                    unsigned int idleSpinPeriod);

  CGUIOrientedImage* Clone() const override { return new CGUIOrientedImage(*this); }
  void SetCamera(const CPoint& camera) override;
  void AllocResources() override;
  void FreeResources(bool immediately = false) override;

protected:
  bool Animate(unsigned int currentTime) override;

private:
  std::string m_topic;
  bool m_fit;
  unsigned int m_idleSpinPeriod;
  bool m_useCenteredCamera{true};
  std::shared_ptr<IImuOrientation> m_subscription;
  CImuImageAnimation m_animation;
};
} // namespace KODI::SMART_HOME
