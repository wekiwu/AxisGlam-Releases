#include "pch.h"
#include "remote_monitor_server.h"

#include <QJsonDocument>
#include <QJsonArray>
#include <QDateTime>

namespace laserapp {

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

		// Send welcome message
		QJsonObject welcome;
		welcome[QStringLiteral("type")] = QStringLiteral("welcome");
		welcome[QStringLiteral("server")] = QStringLiteral("LaserApp Monitor");
		welcome[QStringLiteral("version")] = QStringLiteral("1.0");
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

	// Route known commands to the controller
	if (controller_) {
		if (cmd == QStringLiteral("pause")) {
			controller_->pause();
		} else if (cmd == QStringLiteral("resume")) {
			controller_->resume();
		} else if (cmd == QStringLiteral("cancel") || cmd == QStringLiteral("stop")) {
			controller_->cancelJob();
		} else if (cmd == QStringLiteral("home")) {
			controller_->home();
		} else if (cmd == QStringLiteral("gcode")) {
			const QString gcode = msg.value(QStringLiteral("line")).toString();
			if (!gcode.isEmpty())
				controller_->sendCommand(gcode);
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

} // namespace laserapp
