/*
 *  Copyright (C) 2026 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#include "Pose.h"

#include <algorithm>
#include <cmath>
#include <utility>

using namespace KODI::SPATIAL;

namespace
{
bool Finite(const PoseVector& v)
{
  return std::ranges::all_of(v, [](double x) { return std::isfinite(x); });
}

bool FiniteBlock(const std::optional<PoseMatrix>& block)
{
  return !block || std::ranges::all_of(*block, Finite);
}

PoseMatrix Transpose(const PoseMatrix& a)
{
  return {{{a[0][0], a[1][0], a[2][0]}, {a[0][1], a[1][1], a[2][1]}, {a[0][2], a[1][2], a[2][2]}}};
}

PoseMatrix Product(const PoseMatrix& a, const PoseMatrix& b)
{
  PoseMatrix out{};

  for (size_t i = 0; i < 3; ++i)
    for (size_t j = 0; j < 3; ++j)
      for (size_t k = 0; k < 3; ++k)
        out[i][j] += a[i][k] * b[k][j];

  return out;
}

void Add(PoseMatrix& a, const PoseMatrix& b)
{
  for (size_t i = 0; i < 3; ++i)
    for (size_t j = 0; j < 3; ++j)
      a[i][j] += b[i][j];
}

bool IsRigid(const RigidTransform& t)
{
  const auto& [x, y, z, w] = t.rotation;

  return Finite(t.translation) && std::abs(x * x + y * y + z * z + w * w - 1.0) < 1e-10;
}
} // namespace

PoseVector RigidTransform::RotateDirection(const PoseVector& direction) const
{
  return rotation.Rotate(direction);
}

PoseVector RigidTransform::TransformPoint(const PoseVector& point) const
{
  auto result = RotateDirection(point);

  for (size_t i = 0; i < 3; ++i)
    result[i] += translation[i];

  return result;
}

RigidTransform RigidTransform::Inverse() const
{
  const auto inverse = rotation.Inverse();

  return {inverse, inverse.Rotate({-translation[0], -translation[1], -translation[2]})};
}

RigidTransform RigidTransform::operator*(const RigidTransform& child) const
{
  return {rotation * child.rotation, TransformPoint(child.translation)};
}

std::optional<PoseEstimate> PoseEstimate::Create(std::optional<PoseVector> position,
                                                 std::optional<Quaternion> orientation,
                                                 PoseCovariance covariance)
{
  if ((position && !Finite(*position)) ||
      (!position && (covariance.position || covariance.positionAngle)) ||
      (!orientation && (covariance.angle || covariance.positionAngle)) ||
      !FiniteBlock(covariance.position) || !FiniteBlock(covariance.angle) ||
      !FiniteBlock(covariance.positionAngle))
    return std::nullopt;

  if (orientation)
  {
    orientation = orientation->Normalized();
    if (!orientation)
      return std::nullopt;
  }

  PoseEstimate estimate;
  estimate.m_position = position;
  estimate.m_orientation = orientation;
  estimate.m_covariance = std::move(covariance);

  return estimate;
}

std::optional<RigidTransform> PoseEstimate::AsTransform() const
{
  if (m_position && m_orientation)
    return RigidTransform{*m_orientation, *m_position};

  return std::nullopt;
}

bool SampleStamp::SameStream(const SampleStamp& other) const
{
  return source == other.source && continuity == other.continuity &&
         acquired.has_value() == other.acquired.has_value() &&
         (!acquired || (!acquired->clock.empty() && acquired->clock == other.acquired->clock &&
                        acquired->epoch == other.acquired->epoch));
}

std::optional<std::chrono::nanoseconds> SampleStamp::ElapsedSince(const SampleStamp& previous) const
{
  if (!SameStream(previous) || sequence <= previous.sequence)
    return std::nullopt;

  const auto dt =
      acquired ? acquired->ticks - previous.acquired->ticks
               : std::chrono::duration_cast<std::chrono::nanoseconds>(received - previous.received);

  if (dt <= dt.zero())
    return std::nullopt;

  return dt;
}

bool PoseStamp::SameStream(const PoseStamp& other) const
{
  return SampleStamp::SameStream(other) && !reference.name.empty() && !body.name.empty() &&
         reference == other.reference && body == other.body && session == other.session;
}

std::optional<std::chrono::nanoseconds> PoseStamp::ElapsedSince(const PoseStamp& previous) const
{
  return SameStream(previous) ? SampleStamp::ElapsedSince(previous) : std::nullopt;
}

std::optional<PoseSample> PoseSample::WithMount(const PoseMount& mount) const
{
  if (stamp.body.name.empty() || mount.body.name.empty() || stamp.body != mount.reference ||
      !IsRigid(mount.transform))
    return std::nullopt;

  auto position = estimate.Position();
  auto orientation = estimate.Orientation();
  auto cov = estimate.Covariance();

  if (mount.transform.translation != PoseVector{})
  {
    if (position && orientation)
    {
      const auto r = orientation->Rotate(mount.transform.translation);

      for (size_t i = 0; i < 3; ++i)
        (*position)[i] += r[i];

      // Upper-right block of the lever-arm Jacobian is -skew(r)
      const PoseMatrix lever{{{0.0, r[2], -r[1]}, {-r[2], 0.0, r[0]}, {r[1], -r[0], 0.0}}};

      if (cov.angle && cov.positionAngle)
      {
        const auto change = Product(lever, *cov.angle);
        if (cov.position)
        {
          const auto mixed = Product(*cov.positionAngle, Transpose(lever));
          Add(*cov.position, mixed);
          Add(*cov.position, Transpose(mixed));
          Add(*cov.position, Product(change, Transpose(lever)));
        }
        Add(*cov.positionAngle, change);
      }
      else
      {
        cov.position.reset();
        cov.positionAngle.reset();
      }
    }
    else
    {
      position.reset();
      cov.position.reset();
      cov.positionAngle.reset();
    }
  }

  if (orientation)
    orientation = *orientation * mount.transform.rotation;

  auto transformed = PoseEstimate::Create(position, orientation, cov);
  if (!transformed)
    return std::nullopt;

  PoseSample result{*transformed, stamp};
  result.stamp.body = mount.body;

  return result;
}

std::optional<PoseSample> PoseSample::InReference(const PoseMount& registration) const
{
  if (stamp.reference.name.empty() || registration.reference.name.empty() ||
      stamp.reference != registration.body || !IsRigid(registration.transform))
    return std::nullopt;

  const auto& t = registration.transform;

  auto position = estimate.Position();
  if (position)
    position = t.TransformPoint(*position);

  auto orientation = estimate.Orientation();
  if (orientation)
    orientation = t.rotation * *orientation;

  auto cov = estimate.Covariance();

  const auto rotation = t.rotation.ToRotationMatrix();
  for (auto* block : {&cov.position, &cov.angle, &cov.positionAngle})
  {
    if (*block)
      **block = Product(Product(rotation, **block), Transpose(rotation));
  }

  auto transformed = PoseEstimate::Create(position, orientation, cov);
  if (!transformed)
    return std::nullopt;

  PoseSample result{*transformed, stamp};
  result.stamp.reference = registration.reference;

  return result;
}
