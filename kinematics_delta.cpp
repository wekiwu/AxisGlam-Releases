// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "kinematics_delta.h"

namespace laserapp {

// ---------------------------------------------------------------------------
// Construction
// ---------------------------------------------------------------------------

DeltaKinematics::DeltaKinematics(double radius, double rodLength, double effOffset)
	: radius_(radius), rodLen_(rodLength), effOff_(effOffset)
{
}

// ---------------------------------------------------------------------------
// Tower geometry — 3 towers at 120° spacing
// ---------------------------------------------------------------------------

DeltaKinematics::Tower DeltaKinematics::tower(int i) const
{
	// Tower 0 at 90°, Tower 1 at 210°, Tower 2 at 330° (standard Marlin/RepRap)
	const double angle = qDegreesToRadians(90.0 + 120.0 * i);
	const double r = effRadius();
	return { r * std::cos(angle), r * std::sin(angle) };
}

// ---------------------------------------------------------------------------
// Inverse kinematics (single tower)
// ---------------------------------------------------------------------------

bool DeltaKinematics::towerIK(int i, double x, double y, double z, double &carriageZ) const
{
	const auto t = tower(i);
	const double dx = x - t.tx;
	const double dy = y - t.ty;
	const double rodSq = rodLen_ * rodLen_;
	const double hDistSq = dx * dx + dy * dy;

	const double discriminant = rodSq - hDistSq;
	if (discriminant < 0.0)
		return false; // point is outside rod reach

	carriageZ = z + std::sqrt(discriminant);
	return true;
}

// ---------------------------------------------------------------------------
// Full inverse kinematics: XYZ → 3 carriage heights
// ---------------------------------------------------------------------------

bool DeltaKinematics::inverse(const CartesianPose &pose, JointState &out) const
{
	out.positions.resize(3);
	for (int i = 0; i < 3; ++i) {
		if (!towerIK(i, pose.x, pose.y, pose.z, out.positions[i]))
			return false;
	}
	return true;
}

// ---------------------------------------------------------------------------
// Forward kinematics: 3 carriage heights → XYZ
// ---------------------------------------------------------------------------
// Uses trilateration: each tower constrains the effector to a sphere.
// The intersection of 3 spheres gives the position.

CartesianPose DeltaKinematics::forward(const JointState &joints) const
{
	CartesianPose result;
	if (joints.dof() < 3) return result;

	// Tower positions
	const auto t0 = tower(0);
	const auto t1 = tower(1);
	const auto t2 = tower(2);

	// Sphere centers: (tx, ty, carriageZ) with radius rodLen_
	const double x0 = t0.tx, y0 = t0.ty, z0 = joints[0];
	const double x1 = t1.tx, y1 = t1.ty, z1 = joints[1];
	const double x2 = t2.tx, y2 = t2.ty, z2 = joints[2];

	const double r2 = rodLen_ * rodLen_;

	// Trilateration: solve system of 3 sphere equations.
	// Sphere i: (x-xi)^2 + (y-yi)^2 + (z-zi)^2 = r^2
	//
	// Subtract sphere 0 from sphere 1 and 2 to get two linear equations:
	// 2(x1-x0)x + 2(y1-y0)y + 2(z1-z0)z = (x1^2-x0^2) + (y1^2-y0^2) + (z1^2-z0^2)
	// etc.

	const double a11 = 2.0 * (x1 - x0);
	const double a12 = 2.0 * (y1 - y0);
	const double a13 = 2.0 * (z1 - z0);
	const double b1 = (x1*x1 - x0*x0) + (y1*y1 - y0*y0) + (z1*z1 - z0*z0);

	const double a21 = 2.0 * (x2 - x0);
	const double a22 = 2.0 * (y2 - y0);
	const double a23 = 2.0 * (z2 - z0);
	const double b2 = (x2*x2 - x0*x0) + (y2*y2 - y0*y0) + (z2*z2 - z0*z0);

	// Two equations, three unknowns. Express x and y in terms of z, then
	// substitute back into sphere 0 to get a quadratic in z.

	const double det = a11 * a22 - a21 * a12;
	if (std::abs(det) < 1e-12) {
		// Degenerate — should not happen with proper 120° tower placement
		return result;
	}

	// x = (c1 + d1*z), y = (c2 + d2*z)
	const double c1 = (b1 * a22 - b2 * a12) / det;
	const double d1 = (a13 * a22 - a23 * a12) / (-det);
	const double c2 = (a11 * b2 - a21 * b1) / det;
	const double d2 = (a11 * a23 - a21 * a13) / (-det);

	// Substitute into sphere 0: (c1+d1*z - x0)^2 + (c2+d2*z - y0)^2 + (z-z0)^2 = r^2
	const double e1 = c1 - x0, e2 = c2 - y0;
	const double A = d1*d1 + d2*d2 + 1.0;
	const double B = 2.0 * (e1*d1 + e2*d2 - z0);
	const double C = e1*e1 + e2*e2 + z0*z0 - r2;

	const double disc = B*B - 4.0*A*C;
	if (disc < 0.0) return result; // no solution

	// Take the lower Z solution (effector hangs below carriages)
	const double zSol = (-B - std::sqrt(disc)) / (2.0 * A);
	result.x = c1 + d1 * zSol;
	result.y = c2 + d2 * zSol;
	result.z = zSol;

	return result;
}

// ---------------------------------------------------------------------------
// Reachability
// ---------------------------------------------------------------------------

bool DeltaKinematics::isReachable(const CartesianPose &pose) const
{
	double dummy;
	for (int i = 0; i < 3; ++i) {
		if (!towerIK(i, pose.x, pose.y, pose.z, dummy))
			return false;
	}
	return true;
}

// ---------------------------------------------------------------------------
// Joint descriptors
// ---------------------------------------------------------------------------

QVector<JointDescriptor> DeltaKinematics::jointDescriptors() const
{
	return {
		{ JointDescriptor::Prismatic, 0, 500, QStringLiteral("Tower A") },
		{ JointDescriptor::Prismatic, 0, 500, QStringLiteral("Tower B") },
		{ JointDescriptor::Prismatic, 0, 500, QStringLiteral("Tower C") },
	};
}

} // namespace laserapp
