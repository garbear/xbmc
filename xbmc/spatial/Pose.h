/*
 *  Copyright (C) 2026 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#pragma once

#include "spatial/SampleStamp.h"
#include "utils/Quaternion.h"

#include <array>
#include <optional>

namespace KODI::SPATIAL
{
using UTILS::Quaternion;
using PoseVector = std::array<double, 3>;
using PoseMatrix = std::array<PoseVector, 3>;

/*!
 * \brief Exact metric transform T_AB. Its unit Hamilton rotation maps B to A.
 * Translation is the origin of B expressed in A, in metres. For a point,
 * p_A = R_AB p_B + t_AB. A direction uses only R_AB.
 * T_AB * T_BC has rotation q_AB * q_BC and translation t_AB + R_AB t_BC.
 * T_BA has the inverse rotation R_BA and translation -R_BA t_AB.
 */
struct RigidTransform
{
  Quaternion rotation;
  PoseVector translation{};

  PoseVector RotateDirection(const PoseVector& direction) const;
  PoseVector TransformPoint(const PoseVector& point) const;
  RigidTransform Inverse() const;
  RigidTransform operator*(const RigidTransform& child) const;
};

/*!
 * \brief Covariance of additive position error and small left angular error, expressed in A.
 * p_true = p + delta_position_A and R_true = Exp(skew(delta_angle_A)) R_AB. Blocks are row-major, in m², rad² and m·rad.
 * The cross block is E[delta_position delta_angleᵀ]. Missing blocks are unknown.
 */
struct PoseCovariance
{
  std::optional<PoseMatrix> position;
  std::optional<PoseMatrix> angle;
  std::optional<PoseMatrix> positionAngle;
};

class PoseEstimate
{
public:
  /*! \brief Construct a partial observation, normalizing rotation and rejecting inconsistent blocks. */
  static std::optional<PoseEstimate> Create(std::optional<PoseVector> position,
                                            std::optional<Quaternion> orientation,
                                            PoseCovariance covariance = {});

  const auto& Position() const { return m_position; }
  const auto& Orientation() const { return m_orientation; }
  const auto& Covariance() const { return m_covariance; }
  std::optional<RigidTransform> AsTransform() const;

private:
  std::optional<PoseVector> m_position;
  std::optional<Quaternion> m_orientation;
  PoseCovariance m_covariance;
};

/*! \brief Exact calibration T_AB, valid until its frame or calibration is revised. */
struct PoseMount
{
  FrameId reference;
  FrameId body;
  RigidTransform transform;
};

struct PoseStamp : SampleStamp
{
  FrameId reference;
  FrameId body;
  // Source reference session survives re-expression into a registered frame.
  uint64_t session{};

  bool SameStream(const PoseStamp& other) const;
  std::optional<std::chrono::nanoseconds> ElapsedSince(const PoseStamp& previous) const;
};

struct PoseSample
{
  PoseEstimate estimate;
  PoseStamp stamp;

  /*! \brief Observe a rigidly attached child using an exact, matching T_BC. */
  std::optional<PoseSample> WithMount(const PoseMount& mount) const;
  /*! \brief Express the same observation in another reference using an exact T_DA. */
  std::optional<PoseSample> InReference(const PoseMount& registration) const;
};
} // namespace KODI::SPATIAL
