// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "remote_monitor_server.h"
#include "fleet_manager.h"

#include <QJsonDocument>
#include <QJsonArray>
#include <QDateTime>

namespace laserapp {

#if LASERAPP_HAS_QT_WEBSOCKETS

// ---------------------------------------------------------------------------
// Construction / destruction
// ---------------------------------------------------------------------------

RemoteMonitorServer::RemoteMonitorServer(QObject *parent)
	: QObject(parent)
{
}

RemoteMonitorServer::~RemoteMonitorServer()
{
	stop();
}

// ---------------------------------------------------------------------------
// Server lifecycle
// ---------------------------------------------------------------------------

bool RemoteMonitorServer::start(quint16 port)
{
	if (server_ && server_->isListening())
		return true;

	server_ = new QWebSocketServer(
		QStringLiteral("LaserApp Monitor"),
		QWebSocketServer::NonSecureMode, this);

	if (!server_->listen(QHostAddress::Any, port)) {
		delete server_;
		server_ = nullptr;
		return false;
	}

	connect(server_, &QWebSocketServer::newConnection,
	        this, &RemoteMonitorServer::onNewConnection);

	emit started(server_->serverPort());
	return true;
}

void RemoteMonitorServer::stop()
{
	if (!server_)
		return;

	// Close all client connections
	for (auto *client : std::as_const(clients_)) {
		client->close();
		client->deleteLater();
	}
	clients_.clear();
	clientSessionMap_.clear();

	server_->close();
	delete server_;
	server_ = nullptr;

	emit stopped();
	emit clientCountChanged(0);
}

bool RemoteMonitorServer::isListening() const
{
	return server_ && server_->isListening();
}

quint16 RemoteMonitorServer::port() const
{
	return server_ ? server_->serverPort() : 0;
}

int RemoteMonitorServer::clientCount() const
{
	return clients_.size();
}

QStringList RemoteMonitorServer::clientAddresses() const
{
	QStringList list;
	for (const auto *client : clients_)
		list.append(QStringLiteral("%1:%2")
			.arg(client->peerAddress().toString())
			.arg(client->peerPort()));
	return list;
}

void RemoteMonitorServer::setController(LaserController *ctrl)
{
	controller_ = ctrl;
}

void RemoteMonitorServer::setFleetManager(FleetManager *fleet)
{
	fleet_ = fleet;
}

// ---------------------------------------------------------------------------
// Broadcast methods
// ---------------------------------------------------------------------------

void RemoteMonitorServer::broadcastStatus(const ControllerStatus &status)
{
	QJsonObject msg;
	msg[QStringLiteral("type")] = QStringLiteral("status");
	msg[QStringLiteral("timestamp")] = QDateTime::currentDateTimeUtc().toString(Qt::ISODate);

	// Connection & job state
	msg[QStringLiteral("connection")] = static_cast<int>(status.connection);
	msg[QStringLiteral("jobState")] = static_cast<int>(status.job);
	msg[QStringLiteral("stateString")] = status.stateString;

	// Positions
	QJsonArray axesArray;
	if (!status.axes.isEmpty()) {
		for (const auto &a : status.axes) {
			QJsonObject axObj;
			axObj[QStringLiteral("label")] = QString(QChar(a.label));
			axObj[QStringLiteral("machine")] = a.machine;
			axObj[QStringLiteral("work")] = a.work;
			axesArray.append(axObj);
		}
	} else {
		// Backward compat: fixed 3-axis
		for (const auto &[label, mach, work] : {
			std::make_tuple('X', status.machineX, status.workX),
			std::make_tuple('Y', status.machineY, status.workY),
			std::make_tuple('Z', status.machineZ, status.workZ)
		}) {
			QJsonObject axObj;
			axObj[QStringLiteral("label")] = QString(QChar(label));
			axObj[QStringLiteral("machine")] = mach;
			axObj[QStringLiteral("work")] = work;
			axesArray.append(axObj);
		}
	}
	msg[QStringLiteral("axes")] = axesArray;

	msg[QStringLiteral("feedRate")] = status.feedRate;
	msg[QStringLiteral("spindleSpeed")] = status.spindleSpeed;
	msg[QStringLiteral("activeTool")] = status.activeTool;
	msg[QStringLiteral("workOffset")] = status.activeWorkOffset;

	sendToAll(msg);
}

void RemoteMonitorServer::broadcastSessionStatus(const QString &sessionId,
                                                  const ControllerStatus &status)
{
	if (!fleet_) return;

	auto *session = fleet_->session(sessionId);
	const QString machineName = session ? session->label() : sessionId;

	QJsonObject msg;
	msg[QStringLiteral("type")] = QStringLiteral("status");
	msg[QStringLiteral("sessionId")] = sessionId;
	msg[QStringLiteral("machineName")] = machineName;
	msg[QStringLiteral("timestamp")] = QDateTime::currentDateTimeUtc().toString(Qt::ISODate);

	msg[QStringLiteral("connection")] = static_cast<int>(status.connection);
	msg[QStringLiteral("jobState")] = static_cast<int>(status.job);
	msg[QStringLiteral("stateString")] = status.stateString;

	QJsonArray axesArray;
	if (!status.axes.isEmpty()) {
		for (const auto &a : status.axes) {
			QJsonObject axObj;
			axObj[QStringLiteral("label")] = QString(QChar(a.label));
			axObj[QStringLiteral("machine")] = a.machine;
			axObj[QStringLiteral("work")] = a.work;
			axesArray.append(axObj);
		}
	} else {
		for (const auto &[label, mach, work] : {
			std::make_tuple('X', status.machineX, status.workX),
			std::make_tuple('Y', status.machineY, status.workY),
			std::make_tuple('Z', status.machineZ, status.workZ)
		}) {
			QJsonObject axObj;
			axObj[QStringLiteral("label")] = QString(QChar(label));
			axObj[QStringLiteral("machine")] = mach;
			axObj[QStringLiteral("work")] = work;
			axesArray.append(axObj);
		}
	}
	msg[QStringLiteral("axes")] = axesArray;

	msg[QStringLiteral("feedRate")] = status.feedRate;
	msg[QStringLiteral("spindleSpeed")] = status.spindleSpeed;
	msg[QStringLiteral("activeTool")] = status.activeTool;
	msg[QStringLiteral("workOffset")] = status.activeWorkOffset;

	sendToAll(msg);
}

void RemoteMonitorServer::broadcastProgress(int sentLines, int totalLines,
                                             const QString &jobId)
{
	QJsonObject msg;
	msg[QStringLiteral("type")] = QStringLiteral("progress");
	msg[QStringLiteral("timestamp")] = QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
	msg[QStringLiteral("jobId")] = jobId;
	msg[QStringLiteral("sentLines")] = sentLines;
	msg[QStringLiteral("totalLines")] = totalLines;
	if (totalLines > 0)
		msg[QStringLiteral("percent")] = static_cast<int>(100.0 * sentLines / totalLines);

	sendToAll(msg);
}

void RemoteMonitorServer::broadcastThermal(const ThermalState &state)
{
	QJsonObject msg;
	msg[QStringLiteral("type")] = QStringLiteral("thermal");
	msg[QStringLiteral("timestamp")] = QDateTime::currentDateTimeUtc().toString(Qt::ISODate);

	QJsonArray readings;
	for (const auto &r : state.readings) {
		QJsonObject rObj;
		rObj[QStringLiteral("heaterType")] = static_cast<int>(r.type);
		rObj[QStringLiteral("index")] = r.index;
		rObj[QStringLiteral("current")] = r.current;
		rObj[QStringLiteral("target")] = r.target;
		rObj[QStringLiteral("power")] = r.power;
		rObj[QStringLiteral("label")] = r.label;
		readings.append(rObj);
	}
	msg[QStringLiteral("readings")] = readings;

	sendToAll(msg);
}

void RemoteMonitorServer::broadcastLog(const QString &message)
{
	QJsonObject msg;
	msg[QStringLiteral("type")] = QStringLiteral("log");
	msg[QStringLiteral("timestamp")] = QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
	msg[QStringLiteral("message")] = message;

	sendToAll(msg);
}

void RemoteMonitorServer::broadcastFleetStatus()
{
	if (!fleet_) return;

	QJsonObject msg;
	msg[QStringLiteral("type")] = QStringLiteral("fleet");
	msg[QStringLiteral("timestamp")] = QDateTime::currentDateTimeUtc().toString(Qt::ISODate);

	const auto status = fleet_->fleetStatus();
	QJsonObject summary;
	summary[QStringLiteral("total")] = status.totalMachines;
	summary[QStringLiteral("connected")] = status.connectedMachines;
	summary[QStringLiteral("busy")] = status.busyMachines;
	summary[QStringLiteral("idle")] = status.idleMachines;
	summary[QStringLiteral("error")] = status.errorMachines;
	msg[QStringLiteral("summary")] = summary;

	QJsonArray machines;
	for (auto *session : fleet_->allSessions()) {
		QJsonObject m;
		m[QStringLiteral("sessionId")] = session->id();
		m[QStringLiteral("label")] = session->label();
		m[QStringLiteral("state")] = static_cast<int>(session->state());
		m[QStringLiteral("connected")] = session->isConnected();
		m[QStringLiteral("category")] = static_cast<int>(session->category());
		m[QStringLiteral("queueLength")] = session->queueLength();

		const auto &st = session->lastStatus();
		m[QStringLiteral("stateString")] = st.stateString;
		m[QStringLiteral("workX")] = st.workX;
		m[QStringLiteral("workY")] = st.workY;
		m[QStringLiteral("workZ")] = st.workZ;
		m[QStringLiteral("feedRate")] = st.feedRate;

		machines.append(m);
	}
	msg[QStringLiteral("machines")] = machines;

	const QString activeId = fleet_->activeSessionId();
	if (!activeId.isEmpty())
		msg[QStringLiteral("activeSessionId")] = activeId;

	sendToAll(msg);
}

// ---------------------------------------------------------------------------
// Connection handling
// ---------------------------------------------------------------------------

void RemoteMonitorServer::onNewConnection()
{
	while (server_->hasPendingConnections()) {
		auto *client = server_->nextPendingConnection();
		if (!client)
			continue;

		connect(client, &QWebSocket::textMessageReceived,
		        this, &RemoteMonitorServer::onTextMessage);
		connect(client, &QWebSocket::disconnected,
		        this, &RemoteMonitorServer::onClientDisconnected);

		clients_.insert(client);

		const QString addr = QStringLiteral("%1:%2")
			.arg(client->peerAddress().toString())
			.arg(client->peerPort());
		emit clientConnected(addr);
		emit clientCountChanged(clients_.size());

		// Send welcome message with fleet info
		QJsonObject welcome;
		welcome[QStringLiteral("type")] = QStringLiteral("welcome");
		welcome[QStringLiteral("server")] = QStringLiteral("LaserApp Monitor");
		welcome[QStringLiteral("version")] = QStringLiteral("2.0");
		welcome[QStringLiteral("fleetEnabled")] = (fleet_ != nullptr);
		if (fleet_)
			welcome[QStringLiteral("machineCount")] = fleet_->sessionCount();
		sendToClient(client, welcome);
	}
}

void RemoteMonitorServer::onTextMessage(const QString &message)
{
	auto *client = qobject_cast<QWebSocket *>(sender());
	if (!client)
		return;

	const QJsonDocument doc = QJsonDocument::fromJson(message.toUtf8());
	if (!doc.isObject())
		return;

	handleClientCommand(client, doc.object());
}

void RemoteMonitorServer::onClientDisconnected()
{
	auto *client = qobject_cast<QWebSocket *>(sender());
	if (!client)
		return;

	const QString addr = QStringLiteral("%1:%2")
		.arg(client->peerAddress().toString())
		.arg(client->peerPort());

	clients_.remove(client);
	clientSessionMap_.remove(client);
	client->deleteLater();

	emit clientDisconnected(addr);
	emit clientCountChanged(clients_.size());
}

// ---------------------------------------------------------------------------
// Command handling
// ---------------------------------------------------------------------------

void RemoteMonitorServer::handleClientCommand(QWebSocket *client,
                                               const QJsonObject &msg)
{
	const QString cmd = msg.value(QStringLiteral("command")).toString();
	if (cmd.isEmpty())
		return;

	// Fleet-specific commands
	if (fleet_) {
		if (cmd == QStringLiteral("listMachines")) {
			// Send fleet status directly to the requesting client
			QJsonObject reply;
			reply[QStringLiteral("type")] = QStringLiteral("fleet");
			reply[QStringLiteral("timestamp")] = QDateTime::currentDateTimeUtc().toString(Qt::ISODate);

			QJsonArray machines;
			for (auto *session : fleet_->allSessions()) {
				QJsonObject m;
				m[QStringLiteral("sessionId")] = session->id();
				m[QStringLiteral("label")] = session->label();
				m[QStringLiteral("state")] = static_cast<int>(session->state());
				m[QStringLiteral("connected")] = session->isConnected();
				m[QStringLiteral("category")] = static_cast<int>(session->category());
				machines.append(m);
			}
			reply[QStringLiteral("machines")] = machines;
			sendToClient(client, reply);

			QJsonObject ack;
			ack[QStringLiteral("type")] = QStringLiteral("ack");
			ack[QStringLiteral("command")] = cmd;
			sendToClient(client, ack);
			emit commandReceived(cmd, msg);
			return;
		}

		if (cmd == QStringLiteral("selectMachine")) {
			const QString sessionId = msg.value(QStringLiteral("sessionId")).toString();
			if (sessionId.isEmpty() || !fleet_->session(sessionId)) {
				QJsonObject err;
				err[QStringLiteral("type")] = QStringLiteral("error");
				err[QStringLiteral("message")] = QStringLiteral("Unknown session ID");
				sendToClient(client, err);
			} else {
				clientSessionMap_[client] = sessionId;
				QJsonObject ack;
				ack[QStringLiteral("type")] = QStringLiteral("ack");
				ack[QStringLiteral("command")] = cmd;
				ack[QStringLiteral("sessionId")] = sessionId;
				sendToClient(client, ack);
			}
			emit commandReceived(cmd, msg);
			return;
		}

		if (cmd == QStringLiteral("getFleetStatus")) {
			broadcastFleetStatus();
			QJsonObject ack;
			ack[QStringLiteral("type")] = QStringLiteral("ack");
			ack[QStringLiteral("command")] = cmd;
			sendToClient(client, ack);
			emit commandReceived(cmd, msg);
			return;
		}
	}

	// Route commands to the appropriate controller
	auto *ctrl = controllerForClient(client);
	if (ctrl) {
		if (cmd == QStringLiteral("pause")) {
			ctrl->pause();
		} else if (cmd == QStringLiteral("resume")) {
			ctrl->resume();
		} else if (cmd == QStringLiteral("cancel") || cmd == QStringLiteral("stop")) {
			ctrl->cancelJob();
		} else if (cmd == QStringLiteral("home")) {
			ctrl->home();
		} else if (cmd == QStringLiteral("gcode")) {
			const QString gcode = msg.value(QStringLiteral("line")).toString();
			if (!gcode.isEmpty())
				ctrl->sendCommand(gcode);
		}
	}

	// Acknowledge the command
	QJsonObject ack;
	ack[QStringLiteral("type")] = QStringLiteral("ack");
	ack[QStringLiteral("command")] = cmd;
	sendToClient(client, ack);

	emit commandReceived(cmd, msg);
}

// ---------------------------------------------------------------------------
// Internal helpers
// ---------------------------------------------------------------------------

LaserController *RemoteMonitorServer::controllerForClient(QWebSocket *client) const
{
	// If client has selected a specific session, use that session's controller
	if (fleet_ && clientSessionMap_.contains(client)) {
		auto *session = fleet_->session(clientSessionMap_.value(client));
		return session ? session->controller() : nullptr;
	}

	// If fleet mode with no client selection, use active session
	if (fleet_) {
		auto *session = fleet_->activeSession();
		return session ? session->controller() : nullptr;
	}

	// Legacy single-controller mode
	return controller_;
}

void RemoteMonitorServer::sendToAll(const QJsonObject &msg)
{
	if (clients_.isEmpty())
		return;

	const QByteArray data = QJsonDocument(msg).toJson(QJsonDocument::Compact);
	const QString text = QString::fromUtf8(data);

	for (auto *client : std::as_const(clients_))
		client->sendTextMessage(text);
}

void RemoteMonitorServer::sendToClient(QWebSocket *client, const QJsonObject &msg)
{
	const QByteArray data = QJsonDocument(msg).toJson(QJsonDocument::Compact);
	client->sendTextMessage(QString::fromUtf8(data));
}

#else

RemoteMonitorServer::RemoteMonitorServer(QObject *parent)
	: QObject(parent)
{
}

RemoteMonitorServer::~RemoteMonitorServer() = default;

bool RemoteMonitorServer::start(quint16)
{
	return false;
}

void RemoteMonitorServer::stop()
{
}

bool RemoteMonitorServer::isListening() const
{
	return false;
}

quint16 RemoteMonitorServer::port() const
{
	return 0;
}

int RemoteMonitorServer::clientCount() const
{
	return 0;
}

QStringList RemoteMonitorServer::clientAddresses() const
{
	return {};
}

void RemoteMonitorServer::setController(LaserController *ctrl)
{
	controller_ = ctrl;
}

void RemoteMonitorServer::setFleetManager(FleetManager *fleet)
{
	fleet_ = fleet;
}

void RemoteMonitorServer::broadcastStatus(const ControllerStatus &)
{
}

void RemoteMonitorServer::broadcastSessionStatus(const QString &, const ControllerStatus &)
{
}

void RemoteMonitorServer::broadcastProgress(int, int, const QString &)
{
}

void RemoteMonitorServer::broadcastThermal(const ThermalState &)
{
}

void RemoteMonitorServer::broadcastLog(const QString &)
{
}

void RemoteMonitorServer::broadcastFleetStatus()
{
}

void RemoteMonitorServer::onNewConnection()
{
}

void RemoteMonitorServer::onTextMessage(const QString &)
{
}

void RemoteMonitorServer::onClientDisconnected()
{
}

void RemoteMonitorServer::sendToAll(const QJsonObject &)
{
}

void RemoteMonitorServer::sendToClient(QWebSocket *, const QJsonObject &)
{
}

void RemoteMonitorServer::handleClientCommand(QWebSocket *, const QJsonObject &)
{
}

LaserController *RemoteMonitorServer::controllerForClient(QWebSocket *) const
{
	return controller_;
}

#endif

} // namespace laserapp
