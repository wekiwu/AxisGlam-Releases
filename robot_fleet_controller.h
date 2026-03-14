// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include <QObject>
#include <QPointF>
#include <QVector>

namespace laserapp {

struct TransportUnitInfo;
class RobotUnit;

/// Manages a fleet of RobotUnit instances.
class RobotFleetController : public QObject {
	Q_OBJECT
public:
	explicit RobotFleetController(QObject *parent = nullptr);
	~RobotFleetController() override;

	int addUnit(const TransportUnitInfo &config);
	void removeUnit(int index);
	RobotUnit *unitAt(int index) const;
	int unitCount() const;

	void connectAll();
	void disconnectAll();

	/// Returns the index of the closest idle unit to \a nearPosition,
	/// or -1 if none available.
	int findAvailableUnit(QPointF nearPosition) const;

signals:
	void unitsChanged();
	void unitStatusChanged(int index);

private:
	void connectUnitSignals(int index);

	QVector<RobotUnit *> units_;
};

} // namespace laserapp
