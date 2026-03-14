// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "kinematics_robot.h"

namespace laserapp {

// ---------------------------------------------------------------------------
// Construction
// ---------------------------------------------------------------------------

RobotKinematics::RobotKinematics(const QVector<KinematicsParams::DHRow> &dh)
	: dh_(dh)
{
	if (dh_.isEmpty())
		loadDefaultDH();
	numJoints_ = dh_.size();
}

void RobotKinematics::loadDefaultDH()
{
	// Approximate ABB IRB 120 DH parameters.
	// a(mm), alpha(rad), d(mm), theta_offset(rad)
	dh_.clear();
	dh_.reserve(6);
	dh_.append({ 0.0,    -M_PI/2, 290.0,  0.0 }); // Joint 1
	dh_.append({ 270.0,   0.0,      0.0,  -M_PI/2 }); // Joint 2
	dh_.append({ 70.0,   -M_PI/2,   0.0,   0.0 }); // Joint 3
	dh_.append({ 0.0,     M_PI/2,  302.0,  0.0 }); // Joint 4
	dh_.append({ 0.0,    -M_PI/2,   0.0,   0.0 }); // Joint 5
	dh_.append({ 0.0,     0.0,      72.0,  0.0 }); // Joint 6
	numJoints_ = 6;
}

// ---------------------------------------------------------------------------
// 4x4 matrix utilities
// ---------------------------------------------------------------------------

RobotKinematics::Mat4 RobotKinematics::matIdentity()
{
	Mat4 m{};
	m[0] = m[5] = m[10] = m[15] = 1.0;
	return m;
}

RobotKinematics::Mat4 RobotKinematics::matMul(const Mat4 &a, const Mat4 &b)
{
	Mat4 c{};
	for (int r = 0; r < 4; ++r) {
		for (int col = 0; col < 4; ++col) {
			double sum = 0.0;
			for (int k = 0; k < 4; ++k)
				sum += a[r * 4 + k] * b[k * 4 + col];
			c[r * 4 + col] = sum;
		}
	}
	return c;
}

RobotKinematics::Mat4 RobotKinematics::dhTransform(double a, double alpha, double d, double theta)
{
	// Standard DH convention:
	// T = Rz(theta) * Tz(d) * Tx(a) * Rx(alpha)
	const double ct = std::cos(theta), st = std::sin(theta);
	const double ca = std::cos(alpha), sa = std::sin(alpha);

	Mat4 m{};
	m[0]  = ct;       m[1]  = -st * ca;  m[2]  = st * sa;   m[3]  = a * ct;
	m[4]  = st;       m[5]  = ct * ca;   m[6]  = -ct * sa;  m[7]  = a * st;
	m[8]  = 0.0;      m[9]  = sa;        m[10] = ca;        m[11] = d;
	m[12] = 0.0;      m[13] = 0.0;       m[14] = 0.0;       m[15] = 1.0;
	return m;
}

CartesianPose RobotKinematics::poseFromMat(const Mat4 &m)
{
	CartesianPose p;
	p.x = m[3];
	p.y = m[7];
	p.z = m[11];

	// Extract ZYX Euler angles from rotation matrix
	// R = Rz(c) * Ry(b) * Rx(a)
	const double sy = std::sqrt(m[0]*m[0] + m[4]*m[4]);
	if (sy > 1e-6) {
		p.a = qRadiansToDegrees(std::atan2(m[9], m[10]));  // roll
		p.b = qRadiansToDegrees(std::atan2(-m[8], sy));     // pitch
		p.c = qRadiansToDegrees(std::atan2(m[4], m[0]));    // yaw
	} else {
		p.a = qRadiansToDegrees(std::atan2(-m[6], m[5]));
		p.b = qRadiansToDegrees(std::atan2(-m[8], sy));
		p.c = 0.0;
	}
	return p;
}

// ---------------------------------------------------------------------------
// Forward kinematics
// ---------------------------------------------------------------------------

CartesianPose RobotKinematics::forward(const JointState &joints) const
{
	Mat4 T = matIdentity();
	for (int i = 0; i < numJoints_; ++i) {
		const auto &row = dh_[i];
		const double theta = joints[i] + row.theta; // joint angle + offset
		T = matMul(T, dhTransform(row.a, row.alpha, row.d, theta));
	}
	return poseFromMat(T);
}

// ---------------------------------------------------------------------------
// Position Jacobian (3 x N) using finite differences
// ---------------------------------------------------------------------------

void RobotKinematics::positionJacobian(const JointState &joints,
                                        QVector<QVector<double>> &jCols) const
{
	const double delta = 1e-6;
	const CartesianPose p0 = forward(joints);

	jCols.resize(numJoints_);
	JointState perturbed = joints;
	if (perturbed.positions.size() < numJoints_)
		perturbed.positions.resize(numJoints_, 0.0);

	for (int j = 0; j < numJoints_; ++j) {
		perturbed.positions[j] = joints[j] + delta;
		const CartesianPose p1 = forward(perturbed);
		perturbed.positions[j] = joints[j]; // restore

		jCols[j] = {
			(p1.x - p0.x) / delta,
			(p1.y - p0.y) / delta,
			(p1.z - p0.z) / delta,
		};
	}
}

// ---------------------------------------------------------------------------
// Inverse kinematics: iterative Jacobian transpose
// ---------------------------------------------------------------------------

bool RobotKinematics::inverse(const CartesianPose &pose, JointState &out) const
{
	// Start from zero joint angles
	JointState seed;
	seed.positions.fill(0.0, numJoints_);
	return inverseNearest(pose, seed, out);
}

bool RobotKinematics::inverseNearest(const CartesianPose &pose,
                                      const JointState &seed,
                                      JointState &out) const
{
	const int maxIter = 500;
	const double posTol = 0.01; // mm
	const double alpha = 0.0001; // step size

	out = seed;
	if (out.positions.size() < numJoints_)
		out.positions.resize(numJoints_, 0.0);

	for (int iter = 0; iter < maxIter; ++iter) {
		const CartesianPose current = forward(out);

		// Position error
		const double ex = pose.x - current.x;
		const double ey = pose.y - current.y;
		const double ez = pose.z - current.z;

		const double errSq = ex*ex + ey*ey + ez*ez;
		if (errSq < posTol * posTol)
			return true;

		// Compute Jacobian
		QVector<QVector<double>> jCols;
		positionJacobian(out, jCols);

		// Jacobian transpose step: dq = alpha * J^T * e
		for (int j = 0; j < numJoints_; ++j) {
			const double dq = alpha * (jCols[j][0] * ex +
			                           jCols[j][1] * ey +
			                           jCols[j][2] * ez);
			out.positions[j] += dq;
		}
	}

	// Check if converged
	const CartesianPose final_ = forward(out);
	const double dx = pose.x - final_.x;
	const double dy = pose.y - final_.y;
	const double dz = pose.z - final_.z;
	return (dx*dx + dy*dy + dz*dz) < posTol * posTol;
}

// ---------------------------------------------------------------------------
// Joint descriptors
// ---------------------------------------------------------------------------

QVector<JointDescriptor> RobotKinematics::jointDescriptors() const
{
	QVector<JointDescriptor> descs;
	descs.reserve(numJoints_);
	for (int i = 0; i < numJoints_; ++i) {
		descs.append({
			JointDescriptor::Revolute,
			-M_PI, M_PI,
			QStringLiteral("J%1").arg(i + 1)
		});
	}
	return descs;
}

} // namespace laserapp
