// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include <QObject>
#include <QPointF>
#include <QVector>

namespace laserapp {

struct TransportUnitInfo;
class DroneUnit;

/// Manages a fleet of DroneUnit instances.
class DroneFleetController : public QObject {
	Q_OBJECT
public:
	explicit DroneFleetController(QObject *parent = nullptr);
	~DroneFleetController() override;

	int addUnit(const TransportUnitInfo &config);
	void removeUnit(int index);
	DroneUnit *unitAt(int index) const;
	int unitCount() const;

	void connectAll();
	void disconnectAll();

	/// Returns the index of the closest idle drone to \a nearPosition,
	/// or -1 if none available.
	int findAvailableUnit(QPointF nearPosition) const;

	/// Commands all connected drones to land immediately.
	void emergencyStopAll();

signals:
	void unitsChanged();
	void unitStatusChanged(int index);

private:
	void connectUnitSignals(int index);

	QVector<DroneUnit *> units_;
};

} // namespace laserapp
