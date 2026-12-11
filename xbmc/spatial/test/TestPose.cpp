/*
 *  Copyright (C) 2026 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#include "spatial/Gravity.h"
#include "spatial/Pose.h"

#include <cmath>

#include <gtest/gtest.h>

using namespace KODI::SPATIAL;
using namespace std::chrono_literals;

TEST(TestPose, TransformCompositionMapsPointsAndDirections)
{
  const double h = std::sqrt(0.5);
  const RigidTransform a{{0.0, 0.0, h, h}, {1.0, 2.0, 3.0}};
  const RigidTransform b{{1.0, 0.0, 0.0, 0.0}, {2.0, 0.0, 0.0}};
  const auto c = a * b;
  const PoseVector point{0.0, 1.0, 0.0};
  for (size_t i = 0; i < 3; ++i)
  {
    EXPECT_NEAR(c.TransformPoint(point)[i], a.TransformPoint(b.TransformPoint(point))[i], 1e-12);
    EXPECT_NEAR(c.Inverse().TransformPoint(c.TransformPoint(point))[i], point[i], 1e-12);
  }
  EXPECT_NEAR(c.TransformPoint(point)[0], 2.0, 1e-12);
  EXPECT_NEAR(c.RotateDirection(point)[0], 1.0, 1e-12);
}

TEST(TestPose, PartialObservationsAndStaticMounts)
{
  const PoseMount camera{{"tracker", 1}, {"camera", 1}, {{}, {2.0, 0.0, 0.0}}};
  PoseStamp stamp{{1, 4, {}, {}}, {"room", 7, 1}, camera.reference};
  PoseSample tracker{*PoseEstimate::Create(PoseVector{}, {}), stamp};
  EXPECT_TRUE(tracker.estimate.Position());
  EXPECT_FALSE(tracker.estimate.AsTransform());
  EXPECT_FALSE(tracker.WithMount(camera)->estimate.Position());
  auto coLocated = camera;
  coLocated.transform.translation = {};
  EXPECT_EQ(tracker.WithMount(coLocated)->estimate.Position(), PoseVector{});
  PoseSample pad{*PoseEstimate::Create({}, Quaternion{}), stamp};
  EXPECT_TRUE(pad.WithMount(camera)->estimate.Orientation());
  EXPECT_FALSE(pad.WithMount(camera)->estimate.Position());
  EXPECT_FALSE(PoseEstimate::Create({}, Quaternion{0.0, 0.0, 0.0, 0.0}));
  EXPECT_FALSE(PoseEstimate::Create({}, Quaternion{}, {PoseMatrix{}, {}, {}}));
  EXPECT_FALSE(PoseEstimate::Create(PoseVector{}, {}, {{}, {}, PoseMatrix{}}));
  PoseSample localized{*PoseEstimate::Create(PoseVector{}, Quaternion{0.0, 0.0, 0.0, 2.0}), stamp};
  auto child = localized.WithMount(camera);
  ASSERT_TRUE(child);
  ASSERT_TRUE(child->estimate.AsTransform());
  EXPECT_EQ(child->estimate.AsTransform()->translation, camera.transform.translation);
  EXPECT_FALSE(child->WithMount(camera));
  auto restarted = localized;
  ++restarted.stamp.session;
  ++restarted.stamp.reference.generation;
  const FrameId room{"shared-world"};
  const auto oldWorld = localized.InReference({room, localized.stamp.reference, {}}).value();
  const auto newWorld = restarted.InReference({room, restarted.stamp.reference, {}}).value();
  EXPECT_FALSE(newWorld.stamp.SameStream(oldWorld.stamp));
  auto differentSession = camera;
  ++differentSession.reference.generation;
  EXPECT_FALSE(localized.WithMount(differentSession));
  EXPECT_FALSE(localized.InReference(camera));
  EXPECT_EQ(child->stamp.received, stamp.received);
}

TEST(TestPose, OffsetAndReferenceChangesPreserveCorrelations)
{
  PoseCovariance cov{PoseMatrix{}, PoseMatrix{}, PoseMatrix{}};
  (*cov.position)[1][1] = 1.0;
  (*cov.angle)[2][2] = 0.25;
  (*cov.positionAngle)[1][2] = 0.125;
  PoseSample sample{*PoseEstimate::Create(PoseVector{}, Quaternion{}, cov),
                    {{1, 1, {}, {}}, {"table"}, {"sensor"}}};
  const PoseMount offset{sample.stamp.body, {"lens"}, {{}, {2.0, 0.0, 0.0}}};
  const auto lens = sample.WithMount(offset).value();
  EXPECT_DOUBLE_EQ((*lens.estimate.Covariance().position)[1][1], 2.5);
  EXPECT_DOUBLE_EQ((*lens.estimate.Covariance().positionAngle)[1][2], 0.625);
  const double h = std::sqrt(0.5);
  const PoseMount room{{"room"}, sample.stamp.reference, {{0.0, 0.0, h, h}, {0.0, 1.0, 0.0}}};
  const auto inRoom = lens.InReference(room).value();
  EXPECT_NEAR((*inRoom.estimate.Covariance().positionAngle)[0][2], -0.625, 1e-12);
  EXPECT_NEAR((*inRoom.estimate.Position())[1], 3.0, 1e-12);
  cov.positionAngle.reset();
  sample.estimate = *PoseEstimate::Create(PoseVector{}, Quaternion{}, cov);
  const auto unknown = sample.WithMount(offset).value().estimate.Covariance();
  EXPECT_FALSE(unknown.position);
  EXPECT_FALSE(unknown.positionAngle);
  EXPECT_TRUE(unknown.angle);
  auto sameOrigin = offset;
  sameOrigin.transform.translation = {};
  EXPECT_TRUE(sample.WithMount(sameOrigin)->estimate.Covariance().position);
}

TEST(TestPose, IntervalsRequireTheSameOrderedStreamAndClockEpoch)
{
  PoseStamp first{{4, 1, AcquisitionTime{"device", 2, 5ms}, {}}, {"gravity", 4, 1}, {"pad", 4}};
  auto next = first;
  ++next.sequence;
  next.acquired->ticks += 10ms;
  next.received += 50ms;
  EXPECT_EQ(next.ElapsedSince(first), 10ms);
  next.acquired->clock = "camera";
  EXPECT_FALSE(next.ElapsedSince(first));
  next.acquired->clock = first.acquired->clock;
  ++next.acquired->epoch;
  EXPECT_FALSE(next.ElapsedSince(first));
  next.acquired.reset();
  EXPECT_FALSE(next.ElapsedSince(first));
  first.acquired.reset();
  EXPECT_EQ(next.ElapsedSince(first), 50ms);
  ++next.reference.generation;
  EXPECT_FALSE(next.ElapsedSince(first));
  next.reference = first.reference;
  ++next.source;
  EXPECT_FALSE(next.ElapsedSince(first));
  EXPECT_FALSE(first.ElapsedSince(first));
}

TEST(TestPose, GravityDirectionCanUseDifferentReferenceAxes)
{
  const PoseVector referenceUp{0, 0, 1};
  for (const PoseVector& bodyUp : {PoseVector{0, 1, 0}, PoseVector{0, 0, -1}})
  {
    const auto up = GravityAlignedOrientation(bodyUp, referenceUp).Rotate(bodyUp);
    for (unsigned int i = 0; i < 3; ++i)
      EXPECT_NEAR(up[i], referenceUp[i], 1e-12);
  }
}

TEST(TestPose, OpposingInclinedDirectionsChooseAPerpendicularAxis)
{
  const double h = std::sqrt(0.5);
  const PoseVector down{h, -h, 0};
  const PoseVector up{-h, h, 0};
  const auto aligned = GravityAlignedOrientation(down, up).Rotate(down);
  for (size_t i = 0; i < up.size(); ++i)
    EXPECT_NEAR(aligned[i], up[i], 1e-12);
}
