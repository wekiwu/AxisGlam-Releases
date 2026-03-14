// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "kinematics_engine.h"
#include "kinematics_cartesian.h"
#include "kinematics_corexy.h"
#include "kinematics_delta.h"
#include "kinematics_scara.h"
#include "kinematics_robot.h"

namespace laserapp {

// ---------------------------------------------------------------------------
// Default virtual implementations
// ---------------------------------------------------------------------------

bool KinematicsEngine::inverseNearest(const CartesianPose &pose,
                                       const JointState &/*seed*/,
                                       JointState &out) const
{
	// Default: ignore seed, just call normal IK.
	return inverse(pose, out);
}

bool KinematicsEngine::isReachable(const CartesianPose &pose) const
{
	JointState dummy;
	return inverse(pose, dummy);
}

QVector<JointDescriptor> KinematicsEngine::jointDescriptors() const
{
	QVector<JointDescriptor> descs;
	const int n = dof();
	descs.reserve(n);
	for (int i = 0; i < n; ++i) {
		JointDescriptor jd;
		jd.type = JointDescriptor::Prismatic;
		jd.label = QString(QChar('A' + i));
		descs.append(jd);
	}
	return descs;
}

// ---------------------------------------------------------------------------
// Factory
// ---------------------------------------------------------------------------

std::unique_ptr<KinematicsEngine> KinematicsEngine::create(const KinematicsParams &params)
{
	switch (params.type) {
	case KinematicsType::Cartesian:
		return std::make_unique<CartesianKinematics>();
	case KinematicsType::CoreXY:
		return std::make_unique<CoreXYKinematics>(false);
	case KinematicsType::CoreXZ:
		return std::make_unique<CoreXYKinematics>(true); // XZ variant
	case KinematicsType::HBot:
		return std::make_unique<CoreXYKinematics>(false); // H-bot same math
	case KinematicsType::Delta:
		return std::make_unique<DeltaKinematics>(
			params.deltaRadius, params.deltaDiagonalRod, params.deltaEffectorOffset);
	case KinematicsType::Scara:
		return std::make_unique<ScaraKinematics>(
			params.scaraArm1Length, params.scaraArm2Length, params.scaraElbowUp);
	case KinematicsType::FiveAxisMill:
		return std::make_unique<CartesianKinematics>(); // linear axes identity
	case KinematicsType::SixAxisRobot:
		return std::make_unique<RobotKinematics>(params.dhTable);
	}
	return std::make_unique<CartesianKinematics>();
}

// ---------------------------------------------------------------------------
// String helpers
// ---------------------------------------------------------------------------

QString kinematicsTypeToString(KinematicsType t)
{
	switch (t) {
	case KinematicsType::Cartesian:    return QStringLiteral("cartesian");
	case KinematicsType::CoreXY:       return QStringLiteral("corexy");
	case KinematicsType::CoreXZ:       return QStringLiteral("corexz");
	case KinematicsType::HBot:         return QStringLiteral("hbot");
	case KinematicsType::Delta:        return QStringLiteral("delta");
	case KinematicsType::Scara:        return QStringLiteral("scara");
	case KinematicsType::FiveAxisMill: return QStringLiteral("five_axis_mill");
	case KinematicsType::SixAxisRobot: return QStringLiteral("six_axis_robot");
	}
	return QStringLiteral("cartesian");
}

KinematicsType kinematicsTypeFromString(const QString &s)
{
	if (s == QStringLiteral("cartesian"))      return KinematicsType::Cartesian;
	if (s == QStringLiteral("corexy"))         return KinematicsType::CoreXY;
	if (s == QStringLiteral("corexz"))         return KinematicsType::CoreXZ;
	if (s == QStringLiteral("hbot"))           return KinematicsType::HBot;
	if (s == QStringLiteral("delta"))          return KinematicsType::Delta;
	if (s == QStringLiteral("scara"))          return KinematicsType::Scara;
	if (s == QStringLiteral("five_axis_mill")) return KinematicsType::FiveAxisMill;
	if (s == QStringLiteral("six_axis_robot")) return KinematicsType::SixAxisRobot;
	return KinematicsType::Cartesian;
}

QString kinematicsTypeDisplayName(KinematicsType t)
{
	switch (t) {
	case KinematicsType::Cartesian:    return QStringLiteral("Cartesian");
	case KinematicsType::CoreXY:       return QStringLiteral("CoreXY");
	case KinematicsType::CoreXZ:       return QStringLiteral("CoreXZ");
	case KinematicsType::HBot:         return QStringLiteral("H-Bot");
	case KinematicsType::Delta:        return QStringLiteral("Delta (Linear)");
	case KinematicsType::Scara:        return QStringLiteral("SCARA");
	case KinematicsType::FiveAxisMill: return QStringLiteral("5-Axis Mill");
	case KinematicsType::SixAxisRobot: return QStringLiteral("6-Axis Robot");
	}
	return QStringLiteral("Cartesian");
}

QVector<QPair<KinematicsType, QString>> allKinematicsTypes()
{
	return {
		{ KinematicsType::Cartesian,    QStringLiteral("Cartesian") },
		{ KinematicsType::CoreXY,       QStringLiteral("CoreXY") },
		{ KinematicsType::CoreXZ,       QStringLiteral("CoreXZ") },
		{ KinematicsType::HBot,         QStringLiteral("H-Bot") },
		{ KinematicsType::Delta,        QStringLiteral("Delta (Linear)") },
		{ KinematicsType::Scara,        QStringLiteral("SCARA") },
		{ KinematicsType::FiveAxisMill, QStringLiteral("5-Axis Mill") },
		{ KinematicsType::SixAxisRobot, QStringLiteral("6-Axis Robot") },
	};
}

} // namespace laserapp
