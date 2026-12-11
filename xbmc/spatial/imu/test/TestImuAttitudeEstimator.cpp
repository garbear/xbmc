/*
 *  Copyright (C) 2026 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#include "spatial/Gravity.h"
#include "spatial/imu/ImuAttitudeTracker.h"
#include "spatial/imu/StationaryImuCalibration.h"

#include <array>
#include <cmath>
#include <limits>
#include <numbers>

#include <gtest/gtest.h>

using namespace KODI::SPATIAL;
using namespace std::chrono_literals;

TEST(TestImuAttitudeEstimator, AcquisitionClockDrivesTiltAndHeadingAcrossBatches)
{
  const FrameId sensor{"tripod-imu", 7};
  const FrameId body{"tripod-head", 7};
  const ImuBiasParameters bias{0.1, 0.001, 0.002, 0.001, 0.01, 0.05};
  CImuAttitudeTracker streamed(sensor, body, {"level", 7}, bias);
  CImuAttitudeTracker batched = streamed;
  ImuSample sample{sensor,
                   {7, 0, AcquisitionTime{"hardware", 1, 0ms}, {}},
                   PoseVector{0.0, 1.0, 0.0},
                   PoseVector{0.0, GRAVITY, 0.0}};
  for (int i = 0; i <= 100; ++i)
  {
    sample.stamp.sequence = i;
    sample.stamp.acquired->ticks = i * 10ms;
    sample.stamp.received = std::chrono::steady_clock::time_point{} + i * 10ms;
    streamed.Update(sample);
    sample.stamp.received += (9 - i % 10) * 10ms;
    batched.Update(sample);
  }
  const auto observation = batched.GetPose().value();
  EXPECT_EQ(observation.pose.stamp.body, body);
  EXPECT_EQ(observation.pose.stamp.acquired->ticks, 1s);
  EXPECT_EQ(observation.pose.stamp.received, sample.stamp.received);
  const Quaternion turn{0.0, std::sin(0.5), 0.0, std::cos(0.5)};
  EXPECT_TRUE(observation.pose.estimate.Orientation()->SameRotation(turn));
  EXPECT_TRUE(streamed.GetPose()->pose.estimate.Orientation()->SameRotation(turn));
  ASSERT_TRUE(streamed.GetWorldRestTilt());
  const auto up = streamed.GetWorldRestTilt()->up;
  EXPECT_NEAR(up[0], 0.0, 1e-12);
  EXPECT_NEAR(up[1], 1.0, 1e-12);
  EXPECT_NEAR(up[2], 0.0, 1e-12);

  ++sample.stamp.sequence;
  sample.stamp.received += 10ms;
  sample.angularRate.reset();
  batched.Update(sample); // Duplicate acquisition time, later delivery
  EXPECT_EQ(batched.GetPose()->pose.stamp.received, observation.pose.stamp.received);
  sample.stamp.acquired->ticks += 10ms;
  batched.Update(sample);
  EXPECT_FALSE(batched.GetPose());
  sample.angularRate = PoseVector{};
  ++sample.stamp.sequence;
  sample.stamp.acquired->ticks += 10ms;
  batched.Update(sample);
  const auto recovered = batched.GetPose().value();
  EXPECT_TRUE(recovered.pose.estimate.Orientation()->SameRotation({}));
  EXPECT_FALSE(recovered.pose.stamp.SameStream(observation.pose.stamp));
  EXPECT_EQ(recovered.pose.stamp.continuity, observation.pose.stamp.continuity);

  const auto oldSegment = sample;
  ++sample.stamp.continuity;
  sample.stamp.acquired->epoch++;
  sample.stamp.acquired->ticks = 0ms;
  batched.Update(sample);
  const auto restarted = batched.GetPose().value();
  EXPECT_FALSE(restarted.pose.stamp.SameStream(recovered.pose.stamp));
  batched.Update(oldSegment);
  EXPECT_EQ(batched.GetPose()->pose.stamp.continuity, restarted.pose.stamp.continuity);
  sample.sensor = {"another-sensor"};
  ++sample.stamp.sequence;
  sample.stamp.acquired->ticks += 10ms;
  batched.Update(sample);
  EXPECT_EQ(batched.GetPose()->pose.stamp.sequence, restarted.pose.stamp.sequence);

  sample.sensor = sensor;
  sample.angularRate = PoseVector{0.0, std::numeric_limits<double>::quiet_NaN(), 0.0};
  batched.Update(sample);
  EXPECT_FALSE(batched.GetPose());
  ASSERT_TRUE(batched.GetWorldRestTilt());
  EXPECT_EQ(batched.GetWorldRestTilt()->stamp.sequence, sample.stamp.sequence);
}

TEST(TestImuAttitudeTracker, GravityAloneReportsMountedWorldUpWithEveryHeadingPossible)
{
  const FrameId sensor{"remote-imu", 1};
  const FrameId body{"remote", 1};
  const Quaternion mount{0.5, -0.5, 0.5, 0.5};
  const PoseVector up{0.0, std::sqrt(0.75), 0.5};
  const PoseVector bias{0.3, -0.4, 0.2};
  auto force = mount.Inverse().Rotate(up);
  for (size_t i = 0; i < up.size(); ++i)
    force[i] = GRAVITY * force[i] + bias[i];

  CImuAttitudeTracker remote(sensor, body, {"world", 1}, {}, mount, {.forceBias = bias});
  ImuSample sample{sensor, {1, 1, {}, {}}, {}, force};
  remote.Update(sample);
  const auto tilt = remote.GetWorldRestTilt();
  ASSERT_TRUE(tilt);
  EXPECT_EQ(tilt->body, body);
  EXPECT_EQ(tilt->stamp.sequence, 1u);
  for (size_t i = 0; i < up.size(); ++i)
    EXPECT_NEAR(tilt->up[i], up[i], 1e-12);
  EXPECT_FALSE(remote.GetPose());

  ++sample.stamp.sequence;
  sample.stamp.received += 10ms;
  sample.specificForce = bias;
  remote.Update(sample);
  EXPECT_FALSE(remote.GetWorldRestTilt());
}

TEST(TestImuAttitudeTracker, QuietWindowDistinguishesKnownBiasFromEstimatedBiasAndNoise)
{
  const FrameId sensor{"imu", 1};
  const ImuBiasParameters limits{0.1, 0.015, 0.04, 0.01, 0.06, 0.1};
  const ImuCalibration supplied{.rateBias = PoseVector{0.1, 0.0, 0.0}, .forceNoise = 0.03};
  CImuAttitudeTracker known(sensor, {"pad"}, {"level"}, limits, {}, supplied);
  CImuAttitudeTracker learning(sensor, {"pad"}, {"level"}, limits);
  EXPECT_FALSE(learning.EstimatedCalibration().rateBias);
  EXPECT_FALSE(learning.EstimatedCalibration().rateNoise);
  ImuSample sample{sensor, {1, 0, {}, {}}, {}, {}};
  for (int i = 0; i <= 32; ++i)
  {
    const double sign = i % 2 ? -1.0 : 1.0;
    sample.stamp.sequence = i;
    sample.stamp.received += 100ms;
    sample.specificForce = PoseVector{sign * 0.02, GRAVITY, 0.0};
    sample.angularRate = PoseVector{0.02, sign * 0.01, 0.0};
    learning.Update(sample);
    sample.angularRate->front() = 0.1;
    known.Update(sample);
  }
  const auto& learned = learning.EstimatedCalibration();
  ASSERT_TRUE(learned.rateBias);
  EXPECT_NEAR((*learned.rateBias)[0], 0.02, 1e-10);
  ASSERT_TRUE(learned.rateNoise);
  EXPECT_NEAR(*learned.rateNoise, 0.01, 1e-8);
  ASSERT_TRUE(learned.forceNoise);
  EXPECT_NEAR(*learned.forceNoise, 0.02, 1e-8);
  EXPECT_FALSE(learned.forceBias);
  ASSERT_TRUE(known.GetPose());
  EXPECT_LT(std::abs(known.GetPose()->pose.estimate.Orientation()->x), 0.001);
  EXPECT_FALSE(known.EstimatedCalibration().rateBias);
  EXPECT_EQ(known.Calibration().rateBias, supplied.rateBias);
  EXPECT_EQ(known.Calibration().forceNoise, supplied.forceNoise);
  learning.Reset();
  EXPECT_FALSE(learning.EstimatedCalibration().rateBias);
  EXPECT_FALSE(learning.GetWorldRestTilt());
  known.Reset();
  EXPECT_EQ(known.Calibration().rateBias, supplied.rateBias);
}

TEST(TestImuAttitudeTracker, ConfirmedStationaryWindowMeasuresBiasNoiseAndMountedUp)
{
  const FrameId sensor{"pad imu", 7};
  const Quaternion mount{0.5, 0.5, 0.5, 0.5};
  const PoseVector bias{0.01, -0.08, 0.02};
  const PoseVector force{0.0, GRAVITY * 0.8, GRAVITY * 0.6};
  ImuSample sample{sensor, {7, 0, {}, {}}, bias, force};
  CStationaryImuCalibration window;
  for (int i = 0; i <= 300; ++i)
  {
    sample.stamp.sequence = i;
    sample.stamp.received += 10ms;
    sample.angularRate->front() = bias.front() + (i % 2 ? -0.008 : 0.008);
    sample.specificForce->front() = i % 2 ? -0.04 : 0.04;
    window.Update(sample, mount);
    if (i < 300)
      EXPECT_FALSE(window.Result());
  }
  ASSERT_TRUE(window.Result());
  EXPECT_EQ(window.Progress(), 1.0);
  EXPECT_TRUE(window.IsStable());
  const auto& result = *window.Result();
  EXPECT_NEAR(result.gyroBias[0], bias[0], 0.00003);
  EXPECT_EQ(result.gyroBias[1], bias[1]);
  EXPECT_NEAR(result.accelerometerNoise, 0.04, 1e-6);
  EXPECT_NEAR(result.gyroNoise, 0.008, 1e-6);
  const auto expectedUp = mount.Rotate({0.0, 0.8, 0.6});
  for (size_t i = 0; i < 3; ++i)
    EXPECT_NEAR(result.bodyUp[i], expectedUp[i], 0.00002);
}

TEST(TestImuAttitudeTracker, StationaryCalibrationRejectsMotionAndDiscontinuities)
{
  auto expectRejection = [](auto disturb)
  {
    CStationaryImuCalibration window;
    ImuSample sample{{"pad imu"}, {7, 0, {}, {}}, PoseVector{}, PoseVector{0.0, GRAVITY, 0.0}};
    for (int i = 0; i <= 300; ++i)
    {
      sample.stamp.sequence = i;
      sample.stamp.received += 10ms;
      if (i == 100)
        disturb(sample);
      window.Update(sample);
    }
    EXPECT_FALSE(window.IsStable());
    EXPECT_EQ(window.Progress(), 1.0);
    EXPECT_FALSE(window.Result());
  };
  expectRejection([](auto& sample) { sample.angularRate->front() = 1.0; });
  expectRejection([](auto& sample) { sample.specificForce = PoseVector{0.0, 0.0, GRAVITY}; });
  expectRejection([](auto& sample) { ++sample.stamp.continuity; });
  expectRejection([](auto& sample) { sample.angularRate.reset(); });
  expectRejection([](auto& sample)
                  { sample.specificForce->front() = std::numeric_limits<double>::quiet_NaN(); });
}

TEST(TestImuAttitudeTracker, ModelSeedRefinesPerConnectionAndPreservesSlowTurns)
{
  const FrameId sensor{"imu", 1};
  const ImuBiasParameters limits{0.29, 0.0038, 0.0035, 0.00087, 0.011, 0.052};
  const PoseVector bias{0.0, 0.08, 0.0};
  const ImuCalibration seed{.rateBias = bias, .forceNoise = 0.03, .rateNoise = 0.007};
  CImuAttitudeTracker first(sensor, {"pad"}, {"level"}, limits);
  CImuAttitudeTracker second = first;
  first.SetCalibrationSeed(seed);
  second.SetCalibrationSeed(seed);
  ImuSample sample{sensor, {1, 0, {}, {}}, bias, PoseVector{0.0, GRAVITY, 0.0}};
  for (int i = 0; i <= 400; ++i)
  {
    sample.stamp.sequence++;
    sample.stamp.received += 10ms;
    sample.angularRate = PoseVector{i % 2 ? -0.007 : 0.007, 0.0806, 0.0};
    first.Update(sample);
    sample.angularRate->at(1) = 0.0794;
    second.Update(sample);
  }
  ASSERT_TRUE(first.EstimatedCalibration().rateBias);
  ASSERT_TRUE(second.EstimatedCalibration().rateBias);
  EXPECT_NEAR(first.EstimatedCalibration().rateBias->at(1), 0.0803, 1e-8);
  EXPECT_NEAR(second.EstimatedCalibration().rateBias->at(1), 0.0797, 1e-8);
  ASSERT_TRUE(first.GetPose());
  EXPECT_TRUE(first.GetPose()->lowMotion);
  const auto before = first.GetPose()->pose;
  for (int i = 0; i < 600; ++i)
  {
    ++sample.stamp.sequence;
    sample.stamp.received += 10ms;
    sample.angularRate = PoseVector{0.0, 0.0806 + 0.009, 0.0};
    first.Update(sample);
  }
  EXPECT_FALSE(first.GetPose()->lowMotion);
  const auto rotation =
      *first.GetPose()->pose.estimate.Orientation() * before.estimate.Orientation()->Inverse();
  EXPECT_NEAR(2.0 * std::atan2(rotation.y, rotation.w), (0.009 + 0.0806 - 0.0803) * 6.0, 0.0001);
  EXPECT_NEAR(first.EstimatedCalibration().rateBias->at(1), 0.0803, 1e-8);
  first.SetCalibrationSeed({});
  EXPECT_FALSE(first.EstimatedCalibration().rateBias);
  EXPECT_TRUE(first.GetPose()->pose.stamp.SameStream(before.stamp));
}

TEST(TestImuAttitudeTracker, QuieterModelSeedCanBeRefinedWhenMeasuredGravityContradictsTilt)
{
  const ImuBiasParameters limits{0.29, 0.0038, 0.0035, 0.00087, 0.011, 0.052};
  CImuAttitudeTracker body({"imu"}, {"pad"}, {"level"}, limits);
  body.SetCalibrationSeed({.rateBias = PoseVector{0.007, 0.001, 0.0}, .rateNoise = 0.0016});
  ImuSample sample{{"imu"}, {1, 0, {}, {}}, PoseVector{}, PoseVector{0.0, GRAVITY, 0.0}};
  for (int i = 0; i < 1000; ++i)
  {
    ++sample.stamp.sequence;
    sample.stamp.received += 10ms;
    sample.angularRate = PoseVector{0.025, 0.019, i % 2 ? -0.007 : 0.007};
    body.Update(sample);
  }
  ASSERT_TRUE(body.EstimatedCalibration().rateBias);
  EXPECT_NEAR(body.EstimatedCalibration().rateBias->at(0), 0.025, 1e-8);
  EXPECT_NEAR(body.EstimatedCalibration().rateBias->at(1), 0.001, 1e-8);
  EXPECT_TRUE(body.GetPose()->lowMotion);
}

TEST(TestImuAttitudeTracker, LowNoiseModelPreservesSteadyYawBelowQuietMeanLimit)
{
  const ImuBiasParameters limits{0.29, 0.0038, 0.0035, 0.00087, 0.011, 0.052};
  CImuAttitudeTracker body({"imu"}, {"pad"}, {"level"}, limits);
  body.SetCalibrationSeed({.rateBias = PoseVector{0.0, 0.1, 0.0}, .rateNoise = 0.0002});
  ImuSample sample{
      {"imu"}, {1, 0, {}, {}}, PoseVector{0.0, 0.102, 0.0}, PoseVector{0.0, GRAVITY, 0.0}};
  for (int i = 0; i < 600; ++i)
  {
    ++sample.stamp.sequence;
    sample.stamp.received += 10ms;
    body.Update(sample);
  }
  ASSERT_TRUE(body.GetPose());
  EXPECT_FALSE(body.GetPose()->lowMotion);
  EXPECT_FALSE(body.EstimatedCalibration().rateBias);
  const auto q = *body.GetPose()->pose.estimate.Orientation();
  EXPECT_NEAR(2.0 * std::atan2(q.y, q.w), 5.99 * 0.002, 1e-8);
}

TEST(TestImuAttitudeTracker, UncalibratedNoisyGyroPreservesUnobservableHeading)
{
  const ImuBiasParameters limits{0.29, 0.0038, 0.0035, 0.00087, 0.011, 0.052};
  CImuAttitudeTracker resting({"imu"}, {"pad"}, {"level"}, limits);
  CImuAttitudeTracker turning = resting;
  ImuSample sample{{"imu"}, {1, 0, {}, {}}, PoseVector{}, PoseVector{0.0, GRAVITY, 0.0}};
  constexpr std::array<double, 10> noise{0.014, -0.014};
  unsigned int quietSamples = 0;
  for (int i = 0; i < 2000; ++i)
  {
    ++sample.stamp.sequence;
    sample.stamp.received += 4ms;
    sample.angularRate = PoseVector{0.021, -0.015, noise[i % noise.size()]};
    resting.Update(sample);
    if (i >= 1750 && resting.GetPose()->lowMotion)
      ++quietSamples;

    sample.angularRate->at(0) = 0.0;
    turning.Update(sample);
  }

  ASSERT_TRUE(resting.EstimatedCalibration().rateBias);
  EXPECT_NEAR(resting.EstimatedCalibration().rateBias->at(0), 0.021, 1e-6);
  EXPECT_NEAR(resting.EstimatedCalibration().rateBias->at(1), 0.0, 1e-8);
  EXPECT_EQ(quietSamples, 250u);
  EXPECT_NEAR(turning.EstimatedCalibration().rateBias.value_or(PoseVector{})[1], 0.0, 1e-8);
  EXPECT_FALSE(turning.GetPose()->lowMotion);
}

TEST(TestImuAttitudeTracker, InvalidStoredGyroBiasIsRejectedOnEveryAxis)
{
  for (size_t i = 0; i < 3; ++i)
  {
    PoseVector bias{};
    bias[i] = std::numeric_limits<double>::quiet_NaN();
    EXPECT_FALSE(StationaryImuMeasurement::ValidSensorStatistics(bias, 0.0, 0.0)) << i;
  }
}

namespace
{
// Stationary calibration records from the two physical controllers, in sensor axes.
const StationaryImuMeasurement DUALSENSE{
    Quaternion{-0.08774638407969057, 0.0, -0.015150418591298984, 0.99602762858138016}
        .Inverse()
        .Rotate({0, 1, 0}),
    {-0.0011276787307661798, -0.00097594285374365502, 0.0002672224480488579},
    0.016050988727111769,
    0.00068075864365054308};
const StationaryImuMeasurement PS4_COMPATIBLE{
    Quaternion{-0.10688024025379587, 0.0, 0.0015695485177453412, 0.99427066272758013}
        .Inverse()
        .Rotate({0, 1, 0}),
    {-0.007160095700534652, -0.0026812161311546767, 0.015526222613509204},
    0.03517602907910735,
    0.0015958402192503944};
constexpr double RAD = std::numbers::pi / 180.0;
constexpr ImuBiasParameters LIMITS{0.03 * GRAVITY, 0.22 * RAD, 0.20 * RAD,
                                   0.05 * RAD,     0.65 * RAD, 3.0 * RAD};

ImuCalibration Seed(const StationaryImuMeasurement& record)
{
  return {.rateBias = record.gyroBias,
          .forceNoise = record.accelerometerNoise,
          .rateNoise = record.gyroNoise};
}

ImuSample Measurement(int frame,
                      const StationaryImuMeasurement& device,
                      const PoseVector& up,
                      double yaw)
{
  PoseVector force{}, rate{};
  for (size_t i = 0; i < up.size(); ++i)
  {
    force[i] = GRAVITY * up[i];
    rate[i] = device.gyroBias[i] + yaw * up[i];
  }
  const double sign = frame % 2 == 0 ? 1.0 : -1.0;
  rate[0] += sign * device.gyroNoise;
  force[2] += sign * device.accelerometerNoise;
  return {
      {"imu"},
      {1, static_cast<uint64_t>(frame), {}, std::chrono::steady_clock::time_point{} + frame * 10ms},
      rate,
      force};
}

double Heading(const CImuAttitudeEstimator& estimator)
{
  const auto& q = estimator.Orientation().value();
  return 2.0 * std::atan2(q.y, q.w) / RAD;
}
} // namespace

TEST(TestImuAttitudeEstimator, FactorySeedLearnsObservableBiasDuringSlowYawFromConnection)
{
  for (const auto& device : {DUALSENSE, PS4_COMPATIBLE})
  {
    for (const auto& up : {device.bodyUp, PoseVector{-0.6, 0.0, 0.8}})
    {
      for (double yaw : {0.1, 0.3, 1.0})
      {
        SCOPED_TRACE(yaw);
        CImuAttitudeEstimator resting(LIMITS);
        resting.SetCalibrationSeed(Seed(DUALSENSE));
        auto turning = resting;
        for (int frame = 0; frame <= 3000; ++frame)
        {
          resting.Update(Measurement(frame, device, up, 0.0), {}, 0.01);
          turning.Update(Measurement(frame, device, up, yaw * RAD), {}, 0.01);
        }

        const auto& estimate = turning.EstimatedCalibration();
        ASSERT_TRUE(estimate.rateNoise);
        ASSERT_TRUE(estimate.forceNoise);
        EXPECT_NEAR(*estimate.rateNoise, device.gyroNoise, 1e-8);
        EXPECT_NEAR(*estimate.forceNoise, device.accelerometerNoise, 1e-8);
        const auto bias = estimate.rateBias.value_or(DUALSENSE.gyroBias);
        PoseVector error{};
        double parallel = 0.0;
        for (size_t i = 0; i < up.size(); ++i)
        {
          error[i] = device.gyroBias[i] - bias[i];
          parallel += error[i] * up[i];
        }
        for (size_t i = 0; i < up.size(); ++i)
          EXPECT_NEAR(error[i] - parallel * up[i], 0.0, 0.005 * RAD);
        EXPECT_NEAR(Heading(turning) - Heading(resting), 30.0 * yaw, 0.08);
      }
    }
  }
}

TEST(TestImuAttitudeEstimator, GravityTracksRealTiltWhenMotionStartsInsideBiasWindow)
{
  CImuAttitudeEstimator estimator(LIMITS);
  estimator.SetCalibrationSeed(Seed(DUALSENSE));
  double tilt = 0.0;
  for (int frame = 0; frame <= 600; ++frame)
  {
    const double pitchRate = frame > 150 ? 0.4 * RAD : 0.0;
    tilt += pitchRate * 0.01;
    auto sample = Measurement(frame, PS4_COMPATIBLE, {0.0, std::cos(tilt), -std::sin(tilt)}, 0.0);
    sample.angularRate->front() += pitchRate;
    estimator.Update(sample, {}, 0.01);
  }
  ASSERT_TRUE(estimator.EstimatedCalibration().rateBias);
  EXPECT_NEAR(estimator.EstimatedCalibration().rateBias->front(), PS4_COMPATIBLE.gyroBias.front(),
              0.01 * RAD);
  EXPECT_NEAR(estimator.WorldUp()->at(2), -std::sin(tilt), 0.001);
}

TEST(TestImuAttitudeEstimator, ConfirmedRestResolvesHeadingBiasAfterReconnect)
{
  const PoseVector up{0.0, 1.0, 0.0};
  auto device = PS4_COMPATIBLE;
  device.gyroBias = DUALSENSE.gyroBias;
  device.gyroBias[1] += RAD;
  CImuAttitudeEstimator automatic(LIMITS);
  automatic.SetCalibrationSeed(Seed(DUALSENSE));
  CStationaryImuCalibration window;
  for (int frame = 0; frame <= 3000; ++frame)
  {
    const auto sample = Measurement(frame, device, up, 0.0);
    automatic.Update(sample, {}, 0.01);
    window.Update(sample);
  }
  EXPECT_NEAR(Heading(automatic), 30.0, 0.01);
  ASSERT_TRUE(window.Result());
  CImuAttitudeEstimator reconnected(LIMITS);
  reconnected.SetCalibrationSeed(Seed(*window.Result()));
  for (int frame = 0; frame <= 3000; ++frame)
    reconnected.Update(Measurement(frame, device, up, frame > 1500 ? 0.1 * RAD : 0.0), {}, 0.01);
  EXPECT_NEAR(Heading(reconnected), 1.5, 0.01);
}

TEST(TestImuAttitudeEstimator, MissingAndInvalidSeedsStillLearnLargeTransverseBias)
{
  const double nan = std::numeric_limits<double>::quiet_NaN();
  auto device = PS4_COMPATIBLE;
  device.gyroBias = {0.08, 0.0, 0.0};
  for (const auto& seed : {ImuCalibration{}, ImuCalibration{.rateBias = PoseVector{0.0, nan, 0.0},
                                                            .forceNoise = -1.0,
                                                            .rateNoise = nan}})
  {
    CImuAttitudeEstimator estimator(LIMITS);
    estimator.SetCalibrationSeed(seed);
    for (int frame = 0; frame <= 400; ++frame)
      estimator.Update(Measurement(frame, device, {0.0, 1.0, 0.0}, 0.0), {}, 0.01);
    ASSERT_TRUE(estimator.EstimatedCalibration().rateBias);
    EXPECT_NEAR(estimator.EstimatedCalibration().rateBias->front(), 0.08, 0.001 * RAD);
    EXPECT_TRUE(estimator.IsLowMotion());
  }
}

TEST(TestImuAttitudeEstimator, StationaryMeasurementOnThisConnectionCarriesPriorWeight)
{
  CImuAttitudeEstimator measured(LIMITS), inherited(LIMITS);
  measured.SetCalibrationSeed(Seed(DUALSENSE), true);
  inherited.SetCalibrationSeed(Seed(DUALSENSE));
  for (int frame = 0; frame <= 301; ++frame)
  {
    const auto sample = Measurement(frame, PS4_COMPATIBLE, {0.0, 1.0, 0.0}, 0.0);
    inherited.Update(sample, {}, 0.01);
    measured.Update(sample, {}, 0.01);
  }
  ASSERT_TRUE(measured.EstimatedCalibration().rateBias);
  ASSERT_TRUE(inherited.EstimatedCalibration().rateBias);
  EXPECT_NEAR(inherited.EstimatedCalibration().rateBias->front(), PS4_COMPATIBLE.gyroBias.front(),
              0.001 * RAD);
  EXPECT_NEAR(measured.EstimatedCalibration().rateBias->front(),
              (DUALSENSE.gyroBias.front() + PS4_COMPATIBLE.gyroBias.front()) / 2.0, 0.001 * RAD);
}

TEST(TestImuAttitudeTracker, OutputReferenceBasisAndRawSampleAcceptance)
{
  const double h = std::sqrt(0.5);
  const Quaternion toZUp{h, 0, 0, h};
  const FrameId sensor{"imu", 31};
  CImuAttitudeTracker tracker(sensor, {"body", 31}, {"gravity", 31}, {}, {}, {}, toZUp);
  ImuSample sample{sensor, {31, 1, {}, {}}, {}, PoseVector{0, GRAVITY, 0}};
  EXPECT_TRUE(tracker.Update(sample));
  EXPECT_FALSE(tracker.GetPose());
  EXPECT_FALSE(tracker.Update(sample));
  ++sample.stamp.sequence;
  sample.stamp.received += 10ms;
  sample.angularRate = PoseVector{};
  ASSERT_TRUE(tracker.Update(sample));
  ASSERT_TRUE(tracker.GetPose());
  EXPECT_TRUE(tracker.GetPose()->pose.estimate.Orientation()->SameRotation(toZUp));
  EXPECT_FALSE(tracker.GetPose()->pose.estimate.Position());
  EXPECT_NEAR(tracker.GetWorldRestTilt()->up[1], 1, 1e-12);
}
