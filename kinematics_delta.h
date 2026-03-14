// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once
// kinematics_delta.h — Linear delta kinematics (3 vertical rails).
//
// Forward: trilateration from 3 carriage heights → XYZ effector position.
// Inverse: geometric projection from XYZ → 3 carriage heights.

#include "kinematics_engine.h"

namespace laserapp {

class DeltaKinematics : public KinematicsEngine {
public:
	/// @param radius      Horizontal distance from center to tower axis (mm).
	/// @param rodLength   Diagonal rod length (mm). All 3 rods identical.
	/// @param effOffset   Effector horizontal offset from rod joint to center (mm).
	DeltaKinematics(double radius = 100.0,
	                double rodLength = 250.0,
	                double effOffset = 20.0);

	KinematicsType type() const override { return KinematicsType::Delta; }
	QString typeName() const override { return QStringLiteral("Delta (Linear)"); }
	int dof() const override { return 3; }

	CartesianPose forward(const JointState &joints) const override;
	bool inverse(const CartesianPose &pose, JointState &out) const override;
	bool isReachable(const CartesianPose &pose) const override;

	QVector<JointDescriptor> jointDescriptors() const override;

	// Parameters
	double radius() const { return radius_; }
	double rodLength() const { return rodLen_; }
	double effectorOffset() const { return effOff_; }

private:
	double radius_;   // tower radius
	double rodLen_;   // rod length
	double effOff_;   // effector offset

	// Effective radius = tower radius - effector offset
	double effRadius() const { return radius_ - effOff_; }

	// Tower positions (120 degrees apart)
	struct Tower { double tx, ty; }; // XY of tower base
	Tower tower(int i) const;

	// Single-tower IK: given (x,y,z) → carriage height for tower i
	bool towerIK(int i, double x, double y, double z, double &carriageZ) const;
};

} // namespace laserapp
