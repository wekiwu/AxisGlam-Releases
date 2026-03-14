// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once
// kinematics_corexy.h — CoreXY (and CoreXZ / H-Bot) kinematics.
//
// CoreXY: Motor A = X + Y, Motor B = X - Y
// CoreXZ variant: Motor A = X + Z, Motor B = X - Z
// Both use 2 correlated motors + 1 independent axis.

#include "kinematics_engine.h"

namespace laserapp {

class CoreXYKinematics : public KinematicsEngine {
public:
	/// If xzMode is true, the correlated pair is X-Z instead of X-Y.
	explicit CoreXYKinematics(bool xzMode = false) : xzMode_(xzMode) {}

	KinematicsType type() const override {
		return xzMode_ ? KinematicsType::CoreXZ : KinematicsType::CoreXY;
	}

	QString typeName() const override {
		return xzMode_ ? QStringLiteral("CoreXZ") : QStringLiteral("CoreXY");
	}

	int dof() const override { return 3; }

	CartesianPose forward(const JointState &joints) const override {
		// joints[0] = motor A, joints[1] = motor B, joints[2] = independent axis
		const double motorA = joints[0];
		const double motorB = joints[1];
		CartesianPose p;
		if (xzMode_) {
			// A = X + Z, B = X - Z  =>  X = (A+B)/2, Z = (A-B)/2
			p.x = (motorA + motorB) * 0.5;
			p.z = (motorA - motorB) * 0.5;
			p.y = joints[2]; // independent
		} else {
			// A = X + Y, B = X - Y  =>  X = (A+B)/2, Y = (A-B)/2
			p.x = (motorA + motorB) * 0.5;
			p.y = (motorA - motorB) * 0.5;
			p.z = joints[2]; // independent
		}
		return p;
	}

	bool inverse(const CartesianPose &pose, JointState &out) const override {
		out.positions.resize(3);
		if (xzMode_) {
			out.positions[0] = pose.x + pose.z; // A = X + Z
			out.positions[1] = pose.x - pose.z; // B = X - Z
			out.positions[2] = pose.y;           // independent
		} else {
			out.positions[0] = pose.x + pose.y; // A = X + Y
			out.positions[1] = pose.x - pose.y; // B = X - Y
			out.positions[2] = pose.z;           // independent
		}
		return true;
	}

	QVector<JointDescriptor> jointDescriptors() const override {
		return {
			{ JointDescriptor::Prismatic, -1e6, 1e6, QStringLiteral("A (motor)") },
			{ JointDescriptor::Prismatic, -1e6, 1e6, QStringLiteral("B (motor)") },
			{ JointDescriptor::Prismatic, -1e6, 1e6,
			  xzMode_ ? QStringLiteral("Y") : QStringLiteral("Z") },
		};
	}

private:
	bool xzMode_ = false;
};

} // namespace laserapp
