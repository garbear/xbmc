/*
 *  Copyright (C) 2026 Team Kodi
 *  This file is part of Kodi - https://kodi.tv
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 *  See LICENSES/README.md for more information.
 */

#pragma once

#include "spatial/SampleStamp.h"
#include "utils/math/Quaternion.h"

#include <array>
#include <optional>

namespace KODI::SPATIAL
{
using UTILS::Quaternion;
using PoseVector = std::array<double, 3>;
using PoseMatrix = std::array<PoseVector, 3>;

/// @brief Express a covariance block in a new basis using R C Rᵀ.
PoseMatrix RotateCovariance(const PoseMatrix& covariance, const Quaternion& rotation);

/*!
 * \brief Exact metric transform T_AB from frame B to frame A.
 */
struct RigidTransform
{
  /// @brief Unit Hamilton quaternion q_AB that rotates vectors from B to A
  Quaternion rotation;
  /// @brief Origin of B expressed in A, in metres
  PoseVector translation{};

  /// @brief Rotate a direction into A using only R_AB
  PoseVector RotateDirection(const PoseVector& direction) const;

  /// @brief Map a point into A using `p_A = R_AB p_B + t_AB`
  PoseVector TransformPoint(const PoseVector& point) const;

  /// @brief Return T_BA with inverse rotation R_BA and translation `-R_BA t_AB`
  RigidTransform Inverse() const;

  /*!
   * \brief Compose T_AB with the child transform T_BC to obtain T_AC
   *
   * The rotation is `q_AB * q_BC` and the translation is `t_AB + R_AB t_BC`.
   */
  RigidTransform operator*(const RigidTransform& child) const;
};

/*!
 * \brief Covariance of position and orientation errors expressed in reference frame A.
 *
 * Position error is additive (`p_true = p + delta_position_A`). A small angular error
 * acts on the left (`R_true = Exp(skew(delta_angle_A)) R_AB`). Each block is a row-major
 * 3-by-3 matrix. An absent block means its covariance is unknown.
 */
struct PoseCovariance
{
  /// @brief Position covariance in m²
  std::optional<PoseMatrix> position;

  /// @brief Angular covariance in rad²
  std::optional<PoseMatrix> angle;

  /// @brief Cross covariance `E[delta_position_A delta_angle_Aᵀ]` in m·rad
  std::optional<PoseMatrix> positionAngle;
};

/*! \brief Position and orientation of body B in reference A, each independently optional. */
class PoseEstimate
{
public:
  /*!
   * \brief Construct a pose estimate and normalize any supplied orientation.
   *
   * \param position Origin of B expressed in A, in metres, if observed.
   * \param orientation Rotation from B to A, if observed.
   * \param covariance Known uncertainty blocks for the observed components.
   * \return The estimate, or std::nullopt for non-finite input, a zero quaternion,
   * or a covariance block whose corresponding pose component is absent.
   */
  static std::optional<PoseEstimate> Create(std::optional<PoseVector> position,
                                            std::optional<Quaternion> orientation,
                                            PoseCovariance covariance = {});

  /// @brief Observed body origin in metres, expressed in A
  const auto& Position() const { return m_position; }

  /// @brief Observed unit rotation from B to A
  const auto& Orientation() const { return m_orientation; }

  /// @brief Available uncertainty blocks, expressed in A
  const auto& Covariance() const { return m_covariance; }

  /// @brief Return T_AB if both position and orientation are available, otherwise std::nullopt.
  std::optional<RigidTransform> AsTransform() const;

private:
  std::optional<PoseVector> m_position;
  std::optional<Quaternion> m_orientation;
  PoseCovariance m_covariance;
};

/*! \brief Exact calibration T_AB for the specified reference and body frame generations. */
struct PoseMount
{
  /// @brief Frame A in which the calibration is expressed
  FrameId reference;
  /// @brief Frame B whose pose the calibration specifies
  FrameId body;
  RigidTransform transform;
};

/*! \brief Sample timing and frame identities for one observation of body B in reference A. */
struct PoseStamp : SampleStamp
{
  /// @brief Reference frame A of the observation
  FrameId reference;

  /// @brief Observed body frame B
  FrameId body;

  /// @brief Original reference session, preserved when the pose is expressed in a registered frame
  uint64_t session{};

  /// @brief Require the same sample stream, named reference and body frames, and source session
  bool SameStream(const PoseStamp& other) const;

  /*!
   * \brief Measure the time since an earlier observation in the same pose stream.
   *
   * \return The interval from SampleStamp::ElapsedSince(), or std::nullopt if the pose stream
   * changes or the samples fail the timing checks.
   */
  std::optional<std::chrono::nanoseconds> ElapsedSince(const PoseStamp& previous) const;
};

/*!
 * \brief A pose estimate paired with the frames and timestamp of its observation
 */
struct PoseSample
{
  PoseEstimate estimate;
  PoseStamp stamp;

  /*!
   * \brief Express the pose of a rigidly attached child C in the same reference A.
   *
   * A nonzero mount offset requires both position and orientation to locate C. Its position
   * covariance also depends on angular and cross covariance. Missing inputs leave the
   * corresponding result unknown.
   *
   * \param mount Exact transform T_BC whose reference matches the observed body B.
   *
   * \return The observation of C, or std::nullopt for unnamed or mismatched mount frames,
   * an invalid transform, or an invalid resulting estimate.
   */
  std::optional<PoseSample> WithMount(const PoseMount& mount) const;

  /*!
   * \brief Express the same body observation in reference D, preserving its time and session.
   *
   * \param registration Exact transform T_DA whose body matches the current reference A
   *
   * \return The observation in D with its known covariance blocks rotated into D, or
   * std::nullopt for unnamed or mismatched registration frames, an invalid transform,
   * or an invalid resulting estimate.
   */
  std::optional<PoseSample> InReference(const PoseMount& registration) const;
};
} // namespace KODI::SPATIAL
