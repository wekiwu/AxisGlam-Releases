// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once
// kinematics_scara.h — 2-link planar SCARA kinematics.
//
// Joint 0 (shoulder) and Joint 1 (elbow) are revolute in the XY plane.
// Joint 2 is a prismatic Z axis. FK/IK use standard 2-link planar geometry.

#include "kinematics_engine.h"

namespace laserapp {

class ScaraKinematics : public KinematicsEngine {
public:
	/// @param arm1   Proximal arm length (mm).
	/// @param arm2   Distal arm length (mm).
	/// @param elbowUp  If true, use elbow-up solution; else elbow-down.
	ScaraKinematics(double arm1 = 150.0, double arm2 = 150.0, bool elbowUp = true);

	KinematicsType type() const override { return KinematicsType::Scara; }
	QString typeName() const override { return QStringLiteral("SCARA"); }
	int dof() const override { return 3; }

	CartesianPose forward(const JointState &joints) const override;
	bool inverse(const CartesianPose &pose, JointState &out) const override;
	bool inverseNearest(const CartesianPose &pose,
	                    const JointState &seed,
	                    JointState &out) const override;
	bool isReachable(const CartesianPose &pose) const override;

	QVector<JointDescriptor> jointDescriptors() const override;

	double arm1Length() const { return l1_; }
	double arm2Length() const { return l2_; }

private:
	double l1_, l2_;
	bool elbowUp_;
};

} // namespace laserapp
