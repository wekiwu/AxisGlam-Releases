// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once
// machine_session.h -- Universal session wrapper for any machine controller.
//
// Each MachineSession owns a LaserController instance (created from the
// ControllerRegistry or via GrblControllerAdapter), a per-session job queue,
// an optional AuxiliaryManager for accessories, and connection/auto-reconnect
// state.  FleetManager holds N MachineSession instances.

#include "laser_controller.h"
#include "machine_category.h"

#include <QObject>
#include <QJsonObject>
#include <QTimer>
#include <QUuid>
#include <QVector>
#include <memory>

namespace laserapp {

class AuxiliaryManager;
class ConveyorController;
class PlasmaThcController;
class VacuumTableController;
class DustCollectionController;
class EnclosureController;
class VariableAirAssistController;

// ---------------------------------------------------------------------------
// Serializable session configuration.
// ---------------------------------------------------------------------------

struct MachineSessionConfig {
	QString id;                        // UUID, persistent across restarts
	QString label;                     // User-visible name, e.g. "CNC Mill #2"
	MachineType machineType = MachineType::GrblLaser;
	MachineCategory category = MachineCategory::LaserEngraver;
	QString controllerId;              // ControllerRegistry key: "grbl", "smoothie", etc.

	// Connection
	QString serialPort;
	int baudRate = 115200;
	QString tcpHost;
	quint16 tcpPort = 0;

	// Behavior
	bool autoReconnectEnabled = true;
	int autoReconnectMaxAttempts = 5;
	bool logEnabled = false;
	QString logPath;

	// Firmware
	QString firmwareProfile;           // e.g. "GrblLike", "Marlin", "Smoothieware"

	// Extension data
	QJsonObject extras;

	QJsonObject toJson() const;
	static MachineSessionConfig fromJson(const QJsonObject &obj);
};

// ---------------------------------------------------------------------------
// A queued job waiting to run on this machine.
// ---------------------------------------------------------------------------

struct QueuedJob {
	QString id;                        // UUID
	QString name;                      // Display name
	QString gcode;                     // G-code text payload
	int totalLines = 0;
	int resumeLine = 0;                // Resume from checkpoint
};

// ---------------------------------------------------------------------------
// MachineSession — wraps one controller + queue + accessories.
// ---------------------------------------------------------------------------

class MachineSession : public QObject {
	Q_OBJECT
public:
	enum class State { Offline, Connecting, Online, Error };

	explicit MachineSession(const MachineSessionConfig &config,
	                        QObject *parent = nullptr);
	~MachineSession() override;

	// -- Identity -----------------------------------------------------------
	QString id() const;
	QString label() const;
	void setLabel(const QString &label);
	MachineSessionConfig config() const;
	void setConfig(const MachineSessionConfig &config);
	MachineCategory category() const;
	MachineType machineType() const;

	// -- Controller ---------------------------------------------------------
	LaserController *controller() const;

	/// Create the controller from the registry if not already created.
	void ensureControllerCreated();

	/// Destroy the controller (disconnects first).
	void destroyController();

	// -- State --------------------------------------------------------------
	State state() const;
	ControllerStatus lastStatus() const;

	// -- Connection ---------------------------------------------------------
	bool connectMachine(QString *error = nullptr);
	void disconnectMachine();
	bool isConnected() const;

	// -- Auto-reconnect -----------------------------------------------------
	void setAutoReconnect(bool enabled);
	bool autoReconnect() const;

	// -- Job queue ----------------------------------------------------------
	int queueLength() const;
	void enqueueJob(const QueuedJob &job);
	void removeJob(int index);
	void clearQueue();
	QueuedJob jobAt(int index) const;
	const QVector<QueuedJob> &queue() const;
	int activeJobIndex() const;
	bool isQueueRunning() const;
	bool startQueue();
	void stopQueue();

	// -- Per-machine accessories --------------------------------------------
	AuxiliaryManager *auxiliaryManager();
	void setAuxiliaryManager(AuxiliaryManager *mgr);

	// Typed accessory shortcuts (delegate to AuxiliaryManager)
	ConveyorController *conveyor() const;
	PlasmaThcController *plasmaTHC() const;
	VacuumTableController *vacuumTable() const;
	DustCollectionController *dustCollection() const;
	EnclosureController *enclosure() const;
	VariableAirAssistController *airAssist() const;

	// -- Logging ------------------------------------------------------------
	void setLogEnabled(bool enabled);
	bool logEnabled() const;

signals:
	void stateChanged(laserapp::MachineSession::State newState);
	void statusUpdated(const laserapp::ControllerStatus &status);
	void jobProgress(int sentLines, int totalLines);
	void jobFinished(bool success, const QString &message);
	void connectionChanged(bool connected);
	void logMessage(const QString &line);
	void alarmRaised(const laserapp::ControllerAlarm &alarm);
	void queueChanged();

private:
	void connectControllerSignals();
	void disconnectControllerSignals();
	void setState(State s);
	void startNextJob();

	MachineSessionConfig config_;
	std::unique_ptr<LaserController> controller_;
	AuxiliaryManager *auxManager_ = nullptr;
	State state_ = State::Offline;
	ControllerStatus lastStatus_;

	QVector<QueuedJob> queue_;
	int activeJobIndex_ = -1;
	bool queueRunning_ = false;
};

} // namespace laserapp

Q_DECLARE_METATYPE(laserapp::MachineSession::State)
