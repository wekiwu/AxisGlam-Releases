// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include <QDateTime>
#include <QHash>
#include <QObject>
#include <QPointF>
#include <QString>
#include <QVector>

class QSettings;
class QTimer;

namespace laserapp {

class RobotFleetController;
class DroneFleetController;
class FacilityGraph;
class AITaskPlanner;

// ---------------------------------------------------------------------------
// TransportUnitInfo — describes any transport unit (robot, drone, etc.)
// ---------------------------------------------------------------------------

struct TransportUnitInfo {
	enum class Type { WheeledRobot, Drone };
	enum class Status {
		Offline,
		Idle,
		Moving,
		Loading,
		Unloading,
		Charging,
		Error,
	};

	QString id;                  // UUID
	QString name;                // User-visible label
	Type type = Type::WheeledRobot;

	// Connection
	QString connectionType;      // "serial" or "tcp"
	QString address;             // COM port or host:port
	int baudRate = 115200;

	// Current state
	Status status = Status::Offline;
	QPointF position;
	double heading = 0.0;        // degrees
	int batteryPercent = -1;     // -1 = unknown
	QString currentTaskId;

	// Capabilities
	double maxPayloadKg = 5.0;
	double maxSpeedMps = 1.0;
	double maxAltitudeM = 0.0;   // 0 for ground units
};

// ---------------------------------------------------------------------------
// TransportTask — a material transport job between two stations
// ---------------------------------------------------------------------------

struct TransportTask {
	enum class Status {
		Pending,
		Dispatched,
		EnRoute_Pickup,
		Loading,
		EnRoute_Delivery,
		Unloading,
		Completed,
		Failed,
		Cancelled,
	};

	QString id;                  // UUID
	QString sourceStationId;
	QString destStationId;
	QString assignedUnitId;
	QString materialId;

	Status status = Status::Pending;
	int priority = 0;           // lower = more urgent (1=highest, 10=lowest)

	QDateTime createdAt;
	QDateTime completedAt;
	QString failureReason;

	double distanceTraveled = 0.0;
	qint64 durationMs = 0;

	bool operator==(const TransportTask &other) const { return id == other.id; }
};

// ---------------------------------------------------------------------------
// TransportManager — central singleton coordinating transport units & tasks
// ---------------------------------------------------------------------------

class TransportManager : public QObject {
	Q_OBJECT
public:
	static TransportManager &instance();

	// Fleet accessors
	RobotFleetController *robotFleet() const { return robotFleet_; }
	DroneFleetController *droneFleet() const { return droneFleet_; }
	FacilityGraph *facilityGraph() const { return facilityGraph_; }
	AITaskPlanner *planner() const { return planner_; }

	// Task dispatch
	QString dispatch(const TransportTask &task);
	void cancelTask(const QString &taskId);
	void cancelAll();

	// Task queries
	QVector<TransportTask> activeTasks() const;
	QVector<TransportTask> taskHistory() const;

	// AI planner toggle
	void setAIPlannerEnabled(bool enabled);
	bool isAIPlannerEnabled() const;

	// Persistence
	void saveSettings(QSettings &s) const;
	void loadSettings(QSettings &s);

signals:
	void taskDispatched(const laserapp::TransportTask &task);
	void taskProgress(const QString &taskId, laserapp::TransportTask::Status status);
	void taskCompleted(const QString &taskId, bool success);
	void unitStatusChanged(const QString &unitId,
	                       laserapp::TransportUnitInfo::Status status);
	void facilityGraphChanged();

private:
	explicit TransportManager(QObject *parent = nullptr);
	~TransportManager() override;
	Q_DISABLE_COPY_MOVE(TransportManager)

	void onUnitPositionUpdated(const QString &unitId, QPointF pos,
	                           double heading);
	void onTaskStateChanged(const QString &taskId,
	                        TransportTask::Status newStatus);
	void onUnitArrived(const QString &taskId);
	void onUnitLoaded(const QString &taskId);
	void onUnitUnloaded(const QString &taskId);
	void onTaskTimeout(const QString &taskId);
	TransportTask *findTask(const QString &taskId);
	int findAvailableRobot(QPointF nearPos) const;
	int findAvailableDrone(QPointF nearPos) const;
	void cleanupTaskConnections(const QString &taskId);

	RobotFleetController *robotFleet_ = nullptr;
	DroneFleetController *droneFleet_ = nullptr;
	FacilityGraph *facilityGraph_ = nullptr;
	AITaskPlanner *planner_ = nullptr;

	bool aiPlannerEnabled_ = false;
	QVector<TransportTask> tasks_;
	QVector<TransportTask> history_;

	// Per-task signal connections (disconnected on task completion/cancel).
	QHash<QString, QVector<QMetaObject::Connection>> taskConnections_;
	// Per-task timeout timers.
	QHash<QString, QTimer *> taskTimeouts_;
	// Last-known unit positions for distance accumulation.
	QHash<QString, QPointF> lastUnitPositions_;

	static constexpr int kTaskTimeoutMs = 120000; // 2 minutes
};

} // namespace laserapp

Q_DECLARE_METATYPE(laserapp::TransportUnitInfo::Status)
Q_DECLARE_METATYPE(laserapp::TransportTask::Status)
