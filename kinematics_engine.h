// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once
// kinematics_engine.h — Abstract kinematics engine for forward/inverse transforms.
//
// Maps between Cartesian task-space (XYZ + optional ABC) and joint-space
// (motor positions). Factory creates the correct implementation based on
// KinematicsType.

#include <QVector>
#include <QString>
#include <QPointF>
#include <QtMath>
#include <memory>

namespace laserapp {

// ---------------------------------------------------------------------------
// Kinematics type
// ---------------------------------------------------------------------------
enum class KinematicsType {
	Cartesian,       // Identity — joint == Cartesian
	CoreXY,          // A=X+Y, B=X-Y
	CoreXZ,          // A=X+Z, B=X-Z
	HBot,            // H-bot (single rail variant of CoreXY)
	Delta,           // Linear delta (3 vertical rails)
	Scara,           // 2-link planar SCARA
	FiveAxisMill,    // 3 linear + 2 rotary (A/B)
	SixAxisRobot,    // 6-DOF articulated arm (DH convention)
};

// ---------------------------------------------------------------------------
// Pose / joint state
// ---------------------------------------------------------------------------

/// Cartesian task-space pose (up to 6 DOF).
struct CartesianPose {
	double x = 0.0, y = 0.0, z = 0.0;
	double a = 0.0, b = 0.0, c = 0.0; // rotation (degrees)

	QPointF xy() const { return {x, y}; }
	double distanceTo(const CartesianPose &o) const {
		double dx = x - o.x, dy = y - o.y, dz = z - o.z;
		return std::sqrt(dx*dx + dy*dy + dz*dz);
	}
};

/// Joint-space state (N joints).
struct JointState {
	QVector<double> positions; // radians for revolute, mm for prismatic

	int dof() const { return positions.size(); }
	double operator[](int i) const { return positions.value(i, 0.0); }
	double &operator[](int i) { return positions[i]; }
};

/// Joint descriptor — used for configuration.
struct JointDescriptor {
	enum Type { Revolute, Prismatic };
	Type type = Prismatic;
	double minLimit = -1e6;
	double maxLimit = 1e6;
	QString label; // "X", "Y", "Z", "A" etc.
};

// ---------------------------------------------------------------------------
// Kinematics parameters
// ---------------------------------------------------------------------------
struct KinematicsParams {
	KinematicsType type = KinematicsType::Cartesian;

	// Delta parameters
	double deltaRadius = 100.0;       // horizontal distance center-to-tower
	double deltaDiagonalRod = 250.0;  // rod length (all 3 identical)
	double deltaEffectorOffset = 20.0; // effector offset from center pivot

	// SCARA parameters
	double scaraArm1Length = 150.0;   // proximal arm (mm)
	double scaraArm2Length = 150.0;   // distal arm (mm)
	bool   scaraElbowUp = true;       // elbow-up configuration

	// Robot 6-DOF DH parameters (N rows: a, alpha, d, theta-offset)
	struct DHRow {
		double a     = 0.0;  // link length (mm)
		double alpha = 0.0;  // link twist (rad)
		double d     = 0.0;  // link offset (mm)
		double theta = 0.0;  // joint offset (rad)
	};
	QVector<DHRow> dhTable;

	// Generic joint descriptors
	QVector<JointDescriptor> joints;
};

// ---------------------------------------------------------------------------
// Abstract kinematics engine
// ---------------------------------------------------------------------------
class KinematicsEngine {
public:
	virtual ~KinematicsEngine() = default;

	/// Kinematics type this engine implements.
	virtual KinematicsType type() const = 0;

	/// Human-readable name.
	virtual QString typeName() const = 0;

	/// Number of degrees of freedom.
	virtual int dof() const = 0;

	/// Forward kinematics: joint → Cartesian.
	virtual CartesianPose forward(const JointState &joints) const = 0;

	/// Inverse kinematics: Cartesian → joint (may fail if unreachable).
	virtual bool inverse(const CartesianPose &pose, JointState &out) const = 0;

	/// Inverse nearest: IK with seed for best-match joint solution.
	virtual bool inverseNearest(const CartesianPose &pose,
	                            const JointState &seed,
	                            JointState &out) const;

	/// Check if a Cartesian pose is reachable.
	virtual bool isReachable(const CartesianPose &pose) const;

	/// Joint descriptors (limit info, type).
	virtual QVector<JointDescriptor> jointDescriptors() const;

	/// Factory: create engine from params.
	static std::unique_ptr<KinematicsEngine> create(const KinematicsParams &params);
};

// ---------------------------------------------------------------------------
// Helper: string ↔ KinematicsType
// ---------------------------------------------------------------------------
QString kinematicsTypeToString(KinematicsType t);
KinematicsType kinematicsTypeFromString(const QString &s);
QString kinematicsTypeDisplayName(KinematicsType t);
QVector<QPair<KinematicsType, QString>> allKinematicsTypes();

} // namespace laserapp
