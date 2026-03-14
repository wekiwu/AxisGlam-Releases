// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once
// remote_monitor_server.h — WebSocket server for remote machine monitoring.
//
// Broadcasts real-time status, progress, and thermal data as JSON to
// connected WebSocket clients.  Clients can also send commands
// (pause, resume, cancel) back to the controller.
//
// Fleet extension: when a FleetManager is set, clients can list machines,
// select a machine, and receive fleet-wide status updates.

#include "laser_controller.h"
#include "thermal_state.h"
#include "job_history.h"

#include <QObject>
#include <QJsonObject>
#include <QTimer>
#include <QSet>
#include <QHash>

#if __has_include(<QWebSocketServer>) && __has_include(<QWebSocket>)
#define LASERAPP_HAS_QT_WEBSOCKETS 1
#include <QWebSocketServer>
#include <QWebSocket>
#else
#define LASERAPP_HAS_QT_WEBSOCKETS 0
class QWebSocketServer;
class QWebSocket;
#endif

namespace laserapp {

class FleetManager;

class RemoteMonitorServer : public QObject {
	Q_OBJECT

public:
	explicit RemoteMonitorServer(QObject *parent = nullptr);
	~RemoteMonitorServer() override;

	/// Start listening on the given port.
	bool start(quint16 port = 8765);

	/// Stop the server and disconnect all clients.
	void stop();

	/// Whether the server is currently listening.
	bool isListening() const;

	/// Current listening port (0 if not listening).
	quint16 port() const;

	/// Number of connected clients.
	int clientCount() const;

	/// List of connected client addresses.
	QStringList clientAddresses() const;

	/// Set the controller for command routing (single-machine mode).
	void setController(LaserController *ctrl);

	/// Set the fleet manager for multi-machine mode.
	void setFleetManager(FleetManager *fleet);

	// ---------- Push updates ------------------------------------------------

	/// Push a controller status update to all clients.
	void broadcastStatus(const ControllerStatus &status);

	/// Push a session-specific status update (includes sessionId + machineName).
	void broadcastSessionStatus(const QString &sessionId,
	                            const ControllerStatus &status);

	/// Push job progress to all clients.
	void broadcastProgress(int sentLines, int totalLines, const QString &jobId);

	/// Push thermal state to all clients.
	void broadcastThermal(const ThermalState &state);

	/// Push a log/console message to all clients.
	void broadcastLog(const QString &message);

	/// Push fleet-wide status summary to all clients.
	void broadcastFleetStatus();

signals:
	void started(quint16 port);
	void stopped();
	void clientConnected(const QString &address);
	void clientDisconnected(const QString &address);
	void clientCountChanged(int count);
	void commandReceived(const QString &command, const QJsonObject &params);

private slots:
	void onNewConnection();
	void onTextMessage(const QString &message);
	void onClientDisconnected();

private:
	void sendToAll(const QJsonObject &msg);
	void sendToClient(QWebSocket *client, const QJsonObject &msg);
	void handleClientCommand(QWebSocket *client, const QJsonObject &msg);
	LaserController *controllerForClient(QWebSocket *client) const;

	QWebSocketServer *server_ = nullptr;
	QSet<QWebSocket *> clients_;
	LaserController *controller_ = nullptr;
	FleetManager *fleet_ = nullptr;

	// Per-client selected session (empty = active session / legacy mode)
	QHash<QWebSocket *, QString> clientSessionMap_;
};

} // namespace laserapp
