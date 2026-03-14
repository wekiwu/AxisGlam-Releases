// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once
// kinematics_robot.h — 6-DOF articulated robot kinematics (DH convention).
//
// Forward kinematics via DH parameter chain. Inverse kinematics uses
// iterative Jacobian transpose method for general 6-DOF arms.

#include "kinematics_engine.h"
#include <array>

namespace laserapp {

class RobotKinematics : public KinematicsEngine {
public:
	/// Construct from Denavit-Hartenberg table (up to 6 rows).
	explicit RobotKinematics(const QVector<KinematicsParams::DHRow> &dh = {});

	KinematicsType type() const override { return KinematicsType::SixAxisRobot; }
	QString typeName() const override { return QStringLiteral("6-Axis Robot"); }
	int dof() const override { return numJoints_; }

	CartesianPose forward(const JointState &joints) const override;
	bool inverse(const CartesianPose &pose, JointState &out) const override;
	bool inverseNearest(const CartesianPose &pose,
	                    const JointState &seed,
	                    JointState &out) const override;

	QVector<JointDescriptor> jointDescriptors() const override;

	/// Access the DH table.
	const QVector<KinematicsParams::DHRow> &dhTable() const { return dh_; }

	/// Load default ABB IRB 120-like DH parameters.
	void loadDefaultDH();

private:
	QVector<KinematicsParams::DHRow> dh_;
	int numJoints_ = 6;

	/// 4x4 homogeneous transformation matrix (row-major).
	using Mat4 = std::array<double, 16>;

	/// Single DH transform: Rz(theta) * Tz(d) * Tx(a) * Rx(alpha).
	static Mat4 dhTransform(double a, double alpha, double d, double theta);

	/// Multiply two 4x4 matrices.
	static Mat4 matMul(const Mat4 &a, const Mat4 &b);

	/// Identity matrix.
	static Mat4 matIdentity();

	/// Extract position from 4x4 transform.
	static CartesianPose poseFromMat(const Mat4 &m);

	/// Compute position Jacobian (3 x N) — position rows only.
	/// Returns column vectors for each joint.
	void positionJacobian(const JointState &joints,
	                      QVector<QVector<double>> &jCols) const;
};

} // namespace laserapp
