// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once
// kinematics_cartesian.h — Cartesian (identity) kinematics.
//
// Joint positions map directly to XYZ. The simplest case: no transformation.

#include "kinematics_engine.h"

namespace laserapp {

class CartesianKinematics : public KinematicsEngine {
public:
	KinematicsType type() const override { return KinematicsType::Cartesian; }
	QString typeName() const override { return QStringLiteral("Cartesian"); }
	int dof() const override { return 3; }

	CartesianPose forward(const JointState &joints) const override {
		CartesianPose p;
		p.x = joints[0];
		p.y = joints[1];
		p.z = joints[2];
		return p;
	}

	bool inverse(const CartesianPose &pose, JointState &out) const override {
		out.positions = { pose.x, pose.y, pose.z };
		return true;
	}

	QVector<JointDescriptor> jointDescriptors() const override {
		return {
			{ JointDescriptor::Prismatic, -1e6, 1e6, QStringLiteral("X") },
			{ JointDescriptor::Prismatic, -1e6, 1e6, QStringLiteral("Y") },
			{ JointDescriptor::Prismatic, -1e6, 1e6, QStringLiteral("Z") },
		};
	}
};

} // namespace laserapp
