// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once
// fleet_manager.h -- Central manager for all machine sessions.
//
// Singleton that owns N MachineSession instances, replaces the legacy
// grblSessions_ + singleton controller pattern in MainWindow.
// Provides an "active session" concept for backward compatibility with
// the single-machine UI, plus fleet-wide relay signals for multi-machine
// monitoring.

#include "machine_session.h"

#include <QObject>
#include <QSettings>

namespace laserapp {

class FleetManager : public QObject {
	Q_OBJECT
public:
	static FleetManager &instance();

	// -- Session lifecycle --------------------------------------------------

	/// Create a new session from config.  Returns the created session.
	MachineSession *createSession(const MachineSessionConfig &config);

	/// Remove and destroy a session by ID.
	void removeSession(const QString &sessionId);

	/// Look up a session by ID (returns nullptr if not found).
	MachineSession *session(const QString &id) const;

	/// Look up a session by user-visible label.
	MachineSession *sessionByLabel(const QString &label) const;

	/// All sessions.
	QVector<MachineSession *> allSessions() const;

	/// Number of sessions.
	int sessionCount() const;

	// -- Active session (backward-compat focused machine) -------------------

	/// The session the UI is currently focused on.
	MachineSession *activeSession() const;

	/// Switch the active session.
	void setActiveSession(const QString &id);

	/// ID of the active session.
	QString activeSessionId() const;

	/// Convenience: the active session's controller (may be nullptr).
	LaserController *activeController() const;

	// -- Bulk operations ----------------------------------------------------

	void connectAll();
	void disconnectAll();

	// -- Fleet status snapshot ----------------------------------------------

	struct FleetStatus {
		int totalMachines = 0;
		int connectedMachines = 0;
		int busyMachines = 0;
		int idleMachines = 0;
		int errorMachines = 0;
	};
	FleetStatus fleetStatus() const;

	// -- Persistence --------------------------------------------------------

	void saveToSettings(QSettings &s) const;
	void loadFromSettings(QSettings &s);

signals:
	void sessionAdded(const QString &sessionId);
	void sessionRemoved(const QString &sessionId);
	void activeSessionChanged(const QString &oldId, const QString &newId);
	void fleetStatusChanged(const laserapp::FleetManager::FleetStatus &status);

	// Relay signals from all sessions for fleet-wide monitoring
	void anySessionStatusUpdated(const QString &sessionId,
	                             const laserapp::ControllerStatus &status);
	void anySessionJobProgress(const QString &sessionId,
	                           int sent, int total);
	void anySessionJobFinished(const QString &sessionId,
	                           bool success, const QString &message);
	void anySessionConnectionChanged(const QString &sessionId,
	                                 bool connected);

private:
	FleetManager();
	~FleetManager() override;

	void connectSessionSignals(MachineSession *session);
	void emitFleetStatus();

	QVector<MachineSession *> sessions_;
	QString activeSessionId_;
};

} // namespace laserapp

Q_DECLARE_METATYPE(laserapp::FleetManager::FleetStatus)
