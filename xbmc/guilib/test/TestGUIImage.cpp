/*
 *  Copyright (C) 2026 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#include "FileItem.h"
#include "GUIInfoManager.h"
#include "ServiceBroker.h"
#include "games/controllers/guicontrols/GUIGameController.h"
#include "guilib/GUIComponent.h"
#include "guilib/GUIImage.h"
#include "guilib/GUIImageTransform.h"
#include "guilib/GUITexture.h"
#include "spatial/Pose.h"

#include <cmath>

#include <gtest/gtest.h>

namespace
{

class CTestGUITexture : public CGUITexture
{
public:
  CTestGUITexture(float posX, float posY, float width, float height, const CTextureInfo& texture)
    : CGUITexture(posX, posY, width, height, texture)
  {
  }
  CGUITexture* Clone() const override { return new CTestGUITexture(*this); }
  bool UsesCache() const { return m_use_cache; }

protected:
  void Begin(KODI::UTILS::COLOR::Color color) override {}
  void Draw(float* x,
            float* y,
            float* z,
            const CRect& texture,
            const CRect& diffuse,
            int orientation) override
  {
  }
  void End() override {}
};

class CTestGUIImage : public CGUIImage
{
public:
  using CGUIImage::CGUIImage;
  using CGUIImage::ProcessState;

  const CTestGUITexture& NextTexture() const
  {
    return static_cast<const CTestGUITexture&>(*m_textureNext);
  }
};

class ControllerImage : public KODI::GAME::CGUIGameController
{
public:
  using CGUIGameController::CGUIGameController;
  using CGUIControl::Animate;
  const auto& RequestedTexture() const { return m_nameStaging; }
};

class ImageInfoComponent : public CGUIComponent
{
public:
  ImageInfoComponent() : CGUIComponent(false)
  {
    m_guiInfoManager = std::make_unique<CGUIInfoManager>();
    CServiceBroker::RegisterGUI(this);
  }
};

class TestGUIImage : public ::testing::Test
{
protected:
  void SetUp() override
  {
    CGUITexture::Register(
        [](float posX, float posY, float width, float height,
           const CTextureInfo& texture) -> CGUITexture*
        { return new CTestGUITexture(posX, posY, width, height, texture); },
        [](const CRect&, KODI::UTILS::COLOR::Color, CTexture*, const CRect*, float, bool) {});
  }
};

} // namespace

TEST_F(TestGUIImage, SetFileNameAppliesUseCache)
{
  CTestGUIImage image(0, 1, 0, 0, 100, 100, CTextureInfo());

  image.SetFileName("http://localhost/photo.jpg", false, false);
  image.ProcessState();

  EXPECT_EQ(image.NextTexture().GetFileName(), "http://localhost/photo.jpg");
  EXPECT_FALSE(image.NextTexture().UsesCache());
}

TEST_F(TestGUIImage, SetFileNameAppliesUseCacheToPendingTexture)
{
  CTestGUIImage image(0, 1, 0, 0, 100, 100, CTextureInfo());

  image.SetFileName("http://localhost/photo.jpg");
  image.ProcessState();
  image.SetFileName("http://localhost/photo.jpg", false, false);
  image.ProcessState();

  EXPECT_EQ(image.NextTexture().GetFileName(), "http://localhost/photo.jpg");
  EXPECT_FALSE(image.NextTexture().UsesCache());
}

TEST_F(TestGUIImage, SetFileNameUsesCacheByDefault)
{
  CTestGUIImage image(0, 1, 0, 0, 100, 100, CTextureInfo());

  image.SetFileName("http://localhost/photo.jpg", false, false);
  image.ProcessState();
  image.SetFileName("http://localhost/other.jpg");
  image.ProcessState();

  EXPECT_EQ(image.NextTexture().GetFileName(), "http://localhost/other.jpg");
  EXPECT_TRUE(image.NextTexture().UsesCache());
}

TEST_F(TestGUIImage, ControllerSelectionPreservesExplicitTextureAndItemUpdates)
{
  using KODI::GUILIB::GUIINFO::CGUIInfoLabel;
  ImageInfoComponent gui;
  ControllerImage image(0, 1, 0, 0, 100, 100, {});
  ControllerImage direct(0, 2, 0, 0, 100, 100, CTextureInfo("direct.png"));
  direct.ActivateController(KODI::GAME::ControllerPtr{});
  EXPECT_EQ(direct.RequestedTexture(), "direct.png");

  image.SetInfo(CGUIInfoLabel("icon.png"));
  image.ActivateController(KODI::GAME::ControllerPtr{});
  EXPECT_EQ(image.RequestedTexture(), "icon.png");

  image.SetInfo(CGUIInfoLabel("$INFO[ListItem.Property(picture)]"));
  CFileItem item;
  for (const std::string name : {"pad-one.png", "pad-two.png", ""})
  {
    item.SetProperty("picture", name);
    image.UpdateInfo(&item);
    image.ActivateController(KODI::GAME::ControllerPtr{});
    EXPECT_EQ(image.RequestedTexture(), name);
  }
}

TEST_F(TestGUIImage, RebindsExplicitPoseWhenListItemChangesAndReleasesOnUnbind)
{
  using namespace KODI;
  class Sensor : public SPATIAL::IPoseSource
  {
  public:
    std::optional<SPATIAL::PoseSample> GetPoseSample() const override { return {}; }
  };

  ImageInfoComponent gui;
  ControllerImage image(0, 1, 0, 0, 100, 100, {});
  std::vector<std::string> requests;
  std::weak_ptr<SPATIAL::IPoseSource> subscription;
  image.SetPoseSource(GUILIB::GUIINFO::CGUIInfoLabel("$INFO[ListItem.Property(source)]"),
                      [&](const std::string& name)
                      {
                        requests.push_back(name);
                        auto sensor = std::make_shared<Sensor>();
                        subscription = sensor;
                        return sensor;
                      });

  CFileItem item;
  item.SetProperty("source", "first");
  image.UpdateInfo(&item);
  image.Animate(1);
  auto first = subscription;
  EXPECT_FALSE(first.expired());
  image.Animate(2);
  item.SetProperty("source", "second");
  image.UpdateInfo(&item);
  EXPECT_TRUE(first.expired());
  image.Animate(3);
  EXPECT_FALSE(subscription.expired());
  image.FreeResources();
  EXPECT_TRUE(subscription.expired());
  item.ClearProperty("source");
  image.UpdateInfo(&item);
  image.Animate(4);
  EXPECT_EQ(requests, (std::vector<std::string>{"first", "second"}));
}

TEST(TestGUIImageTransform, FusedAttitudeProjectsImageCornersDirectly)
{
  using namespace KODI;
  const double half = std::sqrt(0.5);
  const SPATIAL::PoseSample tracker{
      *SPATIAL::PoseEstimate::Create({}, UTILS::Quaternion{half, 0.0, 0.0, half}),
      {{5, 1, {}, {}}, {"image-view"}, {"tracked-image"}}};
  const auto transform = GUILIB::ImageRotation(*tracker.estimate.Orientation(), {60, 80}, 1);
  float x = 70, y = 100, z = 0;
  transform.TransformPosition(x, y, z);
  EXPECT_FLOAT_EQ(x, 70);
  EXPECT_FLOAT_EQ(y, 80);
  EXPECT_FLOAT_EQ(z, 20);
}

TEST(TestGUIImageTransform, NeutralAndEdgeOnViewsPreserveFrameDepth)
{
  using namespace KODI;
  const CPoint center{100, 60};
  const auto neutral = GUILIB::ImageRotation({}, center, 1.0f, 3.0f);
  float x = center.x, y = center.y, z = 10.0f;
  neutral.TransformPosition(x, y, z);
  EXPECT_FLOAT_EQ(x, center.x);
  EXPECT_FLOAT_EQ(z, 30.0f);

  const double half = std::sqrt(0.5);
  const auto edgeOn = GUILIB::ImageRotation({0.0, half, 0.0, half}, center, 1.0f, 3.0f);
  for (float depth : {-10.0f, 0.0f, 10.0f})
  {
    x = center.x;
    y = center.y;
    z = depth;
    edgeOn.TransformPosition(x, y, z);
    EXPECT_FLOAT_EQ(x, center.x + depth);
  }
}
