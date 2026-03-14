// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "kinematics_scara.h"

namespace laserapp {

// ---------------------------------------------------------------------------
// Construction
// ---------------------------------------------------------------------------

ScaraKinematics::ScaraKinematics(double arm1, double arm2, bool elbowUp)
	: l1_(arm1), l2_(arm2), elbowUp_(elbowUp)
{
}

// ---------------------------------------------------------------------------
// Forward kinematics: (theta1, theta2, z) → (x, y, z)
// ---------------------------------------------------------------------------

CartesianPose ScaraKinematics::forward(const JointState &joints) const
{
	// joints[0] = shoulder angle (rad)
	// joints[1] = elbow angle (rad) — relative to arm1
	// joints[2] = Z position (mm)
	const double theta1 = joints[0];
	const double theta2 = joints[1];

	CartesianPose p;
	p.x = l1_ * std::cos(theta1) + l2_ * std::cos(theta1 + theta2);
	p.y = l1_ * std::sin(theta1) + l2_ * std::sin(theta1 + theta2);
	p.z = joints[2];
	return p;
}

// ---------------------------------------------------------------------------
// Inverse kinematics: (x, y, z) → (theta1, theta2, z)
// ---------------------------------------------------------------------------

bool ScaraKinematics::inverse(const CartesianPose &pose, JointState &out) const
{
	const double x = pose.x;
	const double y = pose.y;
	const double dist2 = x * x + y * y;
	const double l1sq = l1_ * l1_;
	const double l2sq = l2_ * l2_;

	// cos(theta2) from law of cosines
	const double cosTheta2 = (dist2 - l1sq - l2sq) / (2.0 * l1_ * l2_);

	// Check reachability
	if (cosTheta2 < -1.0 || cosTheta2 > 1.0)
		return false;

	// Two solutions: elbow-up and elbow-down
	const double sinTheta2 = std::sqrt(1.0 - cosTheta2 * cosTheta2);
	const double theta2 = elbowUp_
		? std::atan2(sinTheta2, cosTheta2)
		: std::atan2(-sinTheta2, cosTheta2);

	// theta1 from geometric relationships
	const double k1 = l1_ + l2_ * cosTheta2;
	const double k2 = l2_ * std::sin(theta2);
	const double theta1 = std::atan2(y, x) - std::atan2(k2, k1);

	out.positions.resize(3);
	out.positions[0] = theta1;
	out.positions[1] = theta2;
	out.positions[2] = pose.z;
	return true;
}

// ---------------------------------------------------------------------------
// Inverse nearest: picks the elbow configuration closest to seed
// ---------------------------------------------------------------------------

bool ScaraKinematics::inverseNearest(const CartesianPose &pose,
                                      const JointState &seed,
                                      JointState &out) const
{
	const double x = pose.x;
	const double y = pose.y;
	const double dist2 = x * x + y * y;
	const double l1sq = l1_ * l1_;
	const double l2sq = l2_ * l2_;
	const double cosTheta2 = (dist2 - l1sq - l2sq) / (2.0 * l1_ * l2_);

	if (cosTheta2 < -1.0 || cosTheta2 > 1.0)
		return false;

	const double sinTheta2 = std::sqrt(1.0 - cosTheta2 * cosTheta2);

	// Try both solutions, pick closest to seed
	double bestDist = 1e30;
	for (int sign = -1; sign <= 1; sign += 2) {
		const double t2 = std::atan2(sign * sinTheta2, cosTheta2);
		const double k1 = l1_ + l2_ * cosTheta2;
		const double k2 = l2_ * std::sin(t2);
		const double t1 = std::atan2(y, x) - std::atan2(k2, k1);

		const double d1 = t1 - seed[0];
		const double d2 = t2 - seed[1];
		const double dist = d1 * d1 + d2 * d2;

		if (dist < bestDist) {
			bestDist = dist;
			out.positions.resize(3);
			out.positions[0] = t1;
			out.positions[1] = t2;
			out.positions[2] = pose.z;
		}
	}

	return true;
}

// ---------------------------------------------------------------------------
// Reachability
// ---------------------------------------------------------------------------

bool ScaraKinematics::isReachable(const CartesianPose &pose) const
{
	const double dist = std::sqrt(pose.x * pose.x + pose.y * pose.y);
	const double maxReach = l1_ + l2_;
	const double minReach = std::abs(l1_ - l2_);
	return (dist >= minReach - 1e-6 && dist <= maxReach + 1e-6);
}

// ---------------------------------------------------------------------------
// Joint descriptors
// ---------------------------------------------------------------------------

QVector<JointDescriptor> ScaraKinematics::jointDescriptors() const
{
	return {
		{ JointDescriptor::Revolute,  -M_PI, M_PI, QStringLiteral("Shoulder") },
		{ JointDescriptor::Revolute,  -M_PI, M_PI, QStringLiteral("Elbow") },
		{ JointDescriptor::Prismatic, 0,     300,  QStringLiteral("Z") },
	};
}

} // namespace laserapp
