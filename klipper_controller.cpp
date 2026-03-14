// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "klipper_controller.h"

#include <QNetworkAccessManager>
#include <QNetworkRequest>
#include <QNetworkReply>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#ifdef LASERAPP_USE_QT_WEBSOCKETS
#include <QWebSocket>
#endif
#include <QUrlQuery>

namespace laserapp {

// ---------------------------------------------------------------------------
// Construction / destruction
// ---------------------------------------------------------------------------

KlipperController::KlipperController(QObject *parent)
	: LaserController(parent)
{
	nam_ = new QNetworkAccessManager(this);

	pollTimer_.setInterval(pollIntervalMs_);
	connect(&pollTimer_, &QTimer::timeout, this, &KlipperController::onPollTimer);

	reconnectTimer_.setInterval(5000);
	reconnectTimer_.setSingleShot(true);
	connect(&reconnectTimer_, &QTimer::timeout, this, &KlipperController::onReconnectTimer);
}

KlipperController::~KlipperController()
{
	disconnect();
}

// ---------------------------------------------------------------------------
// Capabilities
// ---------------------------------------------------------------------------

ControllerCaps KlipperController::capabilities() const
{
	return ControllerCap::TcpTransport
	     | ControllerCap::WebSocketApi
	     | ControllerCap::GcodeStreaming
	     | ControllerCap::FileUpload
	     | ControllerCap::Homing
	     | ControllerCap::Jogging
	     | ControllerCap::PauseResume
	     | ControllerCap::StatusPolling
	     | ControllerCap::PositionFeedback
	     | ControllerCap::TemperatureCtrl
	     | ControllerCap::MultiAxis;
}

// ---------------------------------------------------------------------------
// Connection state
// ---------------------------------------------------------------------------

void KlipperController::setConnectionState(ConnectionState s)
{
	if (connState_ == s) return;
	connState_ = s;
	status_.connection = s;
	emit connectionStateChanged(s);
}

// ---------------------------------------------------------------------------
// Connection
// ---------------------------------------------------------------------------

QUrl KlipperController::apiUrl(const QString &path) const
{
	QUrl url;
	url.setScheme(QStringLiteral("http"));
	url.setHost(host_);
	url.setPort(port_);
	url.setPath(path);
	return url;
}

QString KlipperController::moonrakerUrl() const
{
	return QStringLiteral("http://%1:%2").arg(host_).arg(port_);
}

bool KlipperController::connectTcp(const QString &host, quint16 port, QString *error)
{
#ifndef LASERAPP_USE_QT_WEBSOCKETS
	Q_UNUSED(host); Q_UNUSED(port);
	if (error) *error = QStringLiteral("WebSocket support not available on this platform");
	return false;
#else
	if (ws_) disconnect();

	host_ = host;
	port_ = port;
	reconnectAttempts_ = 0;

	setConnectionState(ConnectionState::Connecting);
	emit logMessage(QStringLiteral("[Klipper] Connecting to %1:%2...").arg(host).arg(port));

	// First verify Moonraker is reachable with a server info request
	httpGet(QStringLiteral("/api/server/info"),
		[this](const QJsonObject &result) {
			Q_UNUSED(result);
			emit logMessage(QStringLiteral("[Klipper] Moonraker API reachable, opening WebSocket..."));
			connectWebSocket();
		},
		[this, error](const QString &msg) {
			emit logMessage(QStringLiteral("[Klipper] Failed to reach Moonraker: %1").arg(msg));
			if (error) {
				// error is only valid during the synchronous part, this is async
				Q_UNUSED(error);
			}
			setConnectionState(ConnectionState::Error);
		}
	);

	return true; // Connection is asynchronous
#endif // LASERAPP_USE_QT_WEBSOCKETS
}

void KlipperController::disconnect()
{
	pollTimer_.stop();
	reconnectTimer_.stop();

	if (jobActive_)
		emit jobFinished(false, QStringLiteral("Disconnected"));

	jobActive_ = false;
	jobPaused_ = false;

#ifdef LASERAPP_USE_QT_WEBSOCKETS
	if (ws_) {
		ws_->close();
		ws_->deleteLater();
		ws_ = nullptr;
	}
#endif

	setConnectionState(ConnectionState::Disconnected);
}

// ---------------------------------------------------------------------------
// WebSocket management (private, called after HTTP check)
// ---------------------------------------------------------------------------

#ifdef LASERAPP_USE_QT_WEBSOCKETS

void KlipperController::connectWebSocket()
{
	if (ws_) {
		ws_->close();
		ws_->deleteLater();
	}

	ws_ = new QWebSocket(QString(), QWebSocketProtocol::VersionLatest, this);

	connect(ws_, &QWebSocket::connected,
	        this, &KlipperController::onWebSocketConnected);
	connect(ws_, &QWebSocket::disconnected,
	        this, &KlipperController::onWebSocketDisconnected);
	connect(ws_, &QWebSocket::textMessageReceived,
	        this, &KlipperController::onWebSocketTextReceived);
	connect(ws_, QOverload<QAbstractSocket::SocketError>::of(&QWebSocket::errorOccurred),
	        this, &KlipperController::onWebSocketError);

	QUrl wsUrl;
	wsUrl.setScheme(QStringLiteral("ws"));
	wsUrl.setHost(host_);
	wsUrl.setPort(port_);
	wsUrl.setPath(QStringLiteral("/websocket"));

	ws_->open(wsUrl);
}

void KlipperController::onWebSocketConnected()
{
	setConnectionState(ConnectionState::Connected);
	reconnectAttempts_ = 0;
	emit logMessage(QStringLiteral("[Klipper] WebSocket connected"));

	// Subscribe to real-time status updates
	wsSubscribeStatus();

	// Start periodic polling as a fallback
	pollTimer_.start();

	// Request initial status
	requestStatusReport();
}

void KlipperController::onWebSocketDisconnected()
{
	emit logMessage(QStringLiteral("[Klipper] WebSocket disconnected"));
	pollTimer_.stop();

	if (autoReconnect_ && reconnectAttempts_ < 10) {
		setConnectionState(ConnectionState::Reconnecting);
		reconnectTimer_.start();
	} else {
		setConnectionState(ConnectionState::Disconnected);
	}
}

void KlipperController::onWebSocketError()
{
	if (ws_)
		emit logMessage(QStringLiteral("[Klipper] WebSocket error: %1").arg(ws_->errorString()));
}

void KlipperController::onWebSocketTextReceived(const QString &message)
{
	const QJsonDocument doc = QJsonDocument::fromJson(message.toUtf8());
	if (!doc.isObject()) return;

	const QJsonObject root = doc.object();
	const QString method = root.value(QStringLiteral("method")).toString();

	if (method == QStringLiteral("notify_status_update")) {
		const QJsonArray params = root.value(QStringLiteral("params")).toArray();
		if (!params.isEmpty())
			handleStatusUpdate(params[0].toObject());
	} else if (method == QStringLiteral("notify_klippy_ready")) {
		emit logMessage(QStringLiteral("[Klipper] Klippy ready"));
		requestStatusReport();
	} else if (method == QStringLiteral("notify_klippy_shutdown")) {
		emit logMessage(QStringLiteral("[Klipper] Klippy shutdown"));
		status_.stateString = QStringLiteral("shutdown");
		emit statusUpdated(status_);
	} else if (method == QStringLiteral("notify_klippy_disconnected")) {
		emit logMessage(QStringLiteral("[Klipper] Klippy disconnected from MCU"));
	} else if (root.contains(QStringLiteral("result"))) {
		// Response to a request we sent
		const QJsonObject result = root.value(QStringLiteral("result")).toObject();
		if (result.contains(QStringLiteral("status")))
			handleStatusUpdate(result.value(QStringLiteral("status")).toObject());
	}
}

#endif // LASERAPP_USE_QT_WEBSOCKETS

void KlipperController::onReconnectTimer()
{
#ifdef LASERAPP_USE_QT_WEBSOCKETS
	if (connState_ == ConnectionState::Disconnected) return;
	reconnectAttempts_++;
	emit logMessage(QStringLiteral("[Klipper] Reconnect attempt %1...").arg(reconnectAttempts_));
	connectWebSocket();
#endif
}

// ---------------------------------------------------------------------------
// Status
// ---------------------------------------------------------------------------

void KlipperController::requestStatusReport()
{
	if (!isConnected()) return;

	// Query printer objects for status
	QJsonObject params;
	QJsonObject objects;
	objects[QStringLiteral("extruder")] = QJsonValue();
	objects[QStringLiteral("heater_bed")] = QJsonValue();
	objects[QStringLiteral("toolhead")] = QJsonValue();
	objects[QStringLiteral("print_stats")] = QJsonValue();
	objects[QStringLiteral("fan")] = QJsonValue();
	params[QStringLiteral("objects")] = objects;

#ifdef LASERAPP_USE_QT_WEBSOCKETS
	wsSendJsonRpc(QStringLiteral("printer.objects.query"), params);
#endif
}

#ifdef LASERAPP_USE_QT_WEBSOCKETS

void KlipperController::wsSubscribeStatus()
{
	QJsonObject params;
	QJsonObject objects;
	// Subscribe to changes in these printer objects
	objects[QStringLiteral("extruder")] = QJsonValue();
	objects[QStringLiteral("heater_bed")] = QJsonValue();
	objects[QStringLiteral("toolhead")] = QJsonValue();
	objects[QStringLiteral("print_stats")] = QJsonValue();
	objects[QStringLiteral("fan")] = QJsonValue();
	objects[QStringLiteral("gcode_move")] = QJsonValue();
	params[QStringLiteral("objects")] = objects;

	wsSendJsonRpc(QStringLiteral("printer.objects.subscribe"), params);
}

void KlipperController::wsSendJsonRpc(const QString &method, const QJsonObject &params)
{
	if (!ws_ || ws_->state() != QAbstractSocket::ConnectedState) return;

	QJsonObject msg;
	msg[QStringLiteral("jsonrpc")] = QStringLiteral("2.0");
	msg[QStringLiteral("method")] = method;
	msg[QStringLiteral("id")] = wsRequestId_++;
	if (!params.isEmpty())
		msg[QStringLiteral("params")] = params;

	ws_->sendTextMessage(QString::fromUtf8(QJsonDocument(msg).toJson(QJsonDocument::Compact)));
}

#endif // LASERAPP_USE_QT_WEBSOCKETS

// ---------------------------------------------------------------------------
// HTTP API helpers
// ---------------------------------------------------------------------------

void KlipperController::httpGet(const QString &path,
                                std::function<void(const QJsonObject &)> onSuccess,
                                std::function<void(const QString &)> onError)
{
	QNetworkRequest req(apiUrl(path));
	req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));

	QNetworkReply *reply = nam_->get(req);
	connect(reply, &QNetworkReply::finished, this, [reply, onSuccess, onError]() {
		reply->deleteLater();
		if (reply->error() != QNetworkReply::NoError) {
			if (onError) onError(reply->errorString());
			return;
		}
		const QJsonDocument doc = QJsonDocument::fromJson(reply->readAll());
		if (onSuccess) onSuccess(doc.object());
	});
}

void KlipperController::httpPost(const QString &path,
                                 const QJsonObject &body,
                                 std::function<void(const QJsonObject &)> onSuccess,
                                 std::function<void(const QString &)> onError)
{
	QNetworkRequest req(apiUrl(path));
	req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));

	const QByteArray data = QJsonDocument(body).toJson(QJsonDocument::Compact);
	QNetworkReply *reply = nam_->post(req, data);
	connect(reply, &QNetworkReply::finished, this, [reply, onSuccess, onError]() {
		reply->deleteLater();
		if (reply->error() != QNetworkReply::NoError) {
			if (onError) onError(reply->errorString());
			return;
		}
		const QJsonDocument doc = QJsonDocument::fromJson(reply->readAll());
		if (onSuccess) onSuccess(doc.object());
	});
}

// ---------------------------------------------------------------------------
// Response parsing
// ---------------------------------------------------------------------------

void KlipperController::handleStatusUpdate(const QJsonObject &result)
{
	if (result.contains(QStringLiteral("extruder")))
		parseTemperatures(result);
	if (result.contains(QStringLiteral("heater_bed")))
		parseTemperatures(result);
	if (result.contains(QStringLiteral("toolhead")))
		parsePosition(result.value(QStringLiteral("toolhead")).toObject());
	if (result.contains(QStringLiteral("gcode_move")))
		parsePosition(result.value(QStringLiteral("gcode_move")).toObject());
	if (result.contains(QStringLiteral("print_stats")))
		parsePrintStats(result.value(QStringLiteral("print_stats")).toObject());

	emit statusUpdated(status_);
}

void KlipperController::parseTemperatures(const QJsonObject &obj)
{
	thermal_.readings.clear();

	// Extruder(s)
	for (int i = 0; i < 8; ++i) {
		const QString key = (i == 0) ? QStringLiteral("extruder")
		                             : QStringLiteral("extruder%1").arg(i);
		if (!obj.contains(key)) {
			if (i > 0) break;
			continue;
		}
		const QJsonObject ext = obj.value(key).toObject();
		ThermalReading tr;
		tr.type = ThermalReading::HeaterType::Extruder;
		tr.index = i;
		tr.current = ext.value(QStringLiteral("temperature")).toDouble();
		tr.target = ext.value(QStringLiteral("target")).toDouble();
		tr.power = ext.value(QStringLiteral("power")).toDouble();
		tr.label = QStringLiteral("Extruder %1").arg(i);
		thermal_.readings.append(tr);
	}

	// Heated bed
	if (obj.contains(QStringLiteral("heater_bed"))) {
		const QJsonObject bed = obj.value(QStringLiteral("heater_bed")).toObject();
		ThermalReading tr;
		tr.type = ThermalReading::HeaterType::Bed;
		tr.index = 0;
		tr.current = bed.value(QStringLiteral("temperature")).toDouble();
		tr.target = bed.value(QStringLiteral("target")).toDouble();
		tr.power = bed.value(QStringLiteral("power")).toDouble();
		tr.label = QStringLiteral("Bed");
		thermal_.readings.append(tr);
	}

	status_.thermals = thermal_.readings;
	emit thermalStateUpdated(thermal_);
}

void KlipperController::parsePosition(const QJsonObject &obj)
{
	// toolhead: {"position": [x, y, z, e], "homed_axes": "xyz"}
	if (obj.contains(QStringLiteral("position"))) {
		const QJsonArray pos = obj.value(QStringLiteral("position")).toArray();
		if (pos.size() >= 3) {
			status_.machineX = pos[0].toDouble();
			status_.machineY = pos[1].toDouble();
			status_.machineZ = pos[2].toDouble();
			status_.workX = status_.machineX;
			status_.workY = status_.machineY;
			status_.workZ = status_.machineZ;
			emit positionUpdated(status_.machineX, status_.machineY, status_.machineZ);
		}
	}

	// gcode_move: {"gcode_position": [x, y, z, e], "speed": f, "speed_factor": sf}
	if (obj.contains(QStringLiteral("gcode_position"))) {
		const QJsonArray gpos = obj.value(QStringLiteral("gcode_position")).toArray();
		if (gpos.size() >= 3) {
			status_.workX = gpos[0].toDouble();
			status_.workY = gpos[1].toDouble();
			status_.workZ = gpos[2].toDouble();
		}
	}

	if (obj.contains(QStringLiteral("speed")))
		status_.feedRate = obj.value(QStringLiteral("speed")).toDouble();
}

void KlipperController::parsePrintStats(const QJsonObject &obj)
{
	const QString state = obj.value(QStringLiteral("state")).toString();
	status_.stateString = state;

	if (state == QStringLiteral("printing")) {
		if (!jobActive_) {
			jobActive_ = true;
			jobPaused_ = false;
		}
		status_.job = JobState::Sending;
	} else if (state == QStringLiteral("paused")) {
		jobPaused_ = true;
		status_.job = JobState::Paused;
	} else if (state == QStringLiteral("complete")) {
		if (jobActive_) {
			jobActive_ = false;
			jobPaused_ = false;
			status_.job = JobState::Completed;
			emit jobFinished(true, QStringLiteral("Print complete"));
		}
	} else if (state == QStringLiteral("error") || state == QStringLiteral("cancelled")) {
		if (jobActive_) {
			jobActive_ = false;
			jobPaused_ = false;
			status_.job = JobState::Error;
			const QString msg = obj.value(QStringLiteral("message")).toString(state);
			emit jobFinished(false, msg);
		}
	} else if (state == QStringLiteral("standby")) {
		jobActive_ = false;
		jobPaused_ = false;
		status_.job = JobState::Idle;
	}

	if (obj.contains(QStringLiteral("filename")))
		activeJobFile_ = obj.value(QStringLiteral("filename")).toString();

	if (obj.contains(QStringLiteral("total_duration"))) {
		// Could be used for ETA calculations
	}
}

// ---------------------------------------------------------------------------
// Job control
// ---------------------------------------------------------------------------

bool KlipperController::sendProgram(const QString &programText, int startLine)
{
	Q_UNUSED(startLine);
	if (!isConnected()) return false;

	// Upload as a temp file and start printing
	const QString fileName = QStringLiteral("laserapp_job.gcode");
	const QByteArray data = programText.toUtf8();
	return uploadJobFile(data, fileName);
}

bool KlipperController::uploadJobFile(const QByteArray &data, const QString &fileName)
{
	if (!isConnected()) return false;

	// Moonraker file upload: POST /server/files/upload (multipart/form-data)
	QUrl url = apiUrl(QStringLiteral("/server/files/upload"));
	QNetworkRequest req(url);

	// Build multipart form data
	const QByteArray boundary = "----LaserAppBoundary" + QByteArray::number(QDateTime::currentMSecsSinceEpoch());
	req.setHeader(QNetworkRequest::ContentTypeHeader,
	              QStringLiteral("multipart/form-data; boundary=%1").arg(QString::fromUtf8(boundary)));

	QByteArray body;
	body.append("--" + boundary + "\r\n");
	body.append("Content-Disposition: form-data; name=\"file\"; filename=\"" +
	            fileName.toUtf8() + "\"\r\n");
	body.append("Content-Type: application/octet-stream\r\n\r\n");
	body.append(data);
	body.append("\r\n--" + boundary + "\r\n");
	body.append("Content-Disposition: form-data; name=\"print\"\r\n\r\n");
	body.append("true\r\n");
	body.append("--" + boundary + "--\r\n");

	QNetworkReply *reply = nam_->post(req, body);
	connect(reply, &QNetworkReply::finished, this, [this, reply, fileName]() {
		reply->deleteLater();
		if (reply->error() != QNetworkReply::NoError) {
			emit logMessage(QStringLiteral("[Klipper] Upload failed: %1").arg(reply->errorString()));
			emit jobFinished(false, reply->errorString());
			return;
		}
		jobActive_ = true;
		jobPaused_ = false;
		activeJobFile_ = fileName;
		status_.job = JobState::Sending;
		emit statusUpdated(status_);
		emit logMessage(QStringLiteral("[Klipper] File uploaded and printing: %1").arg(fileName));
	});

	return true;
}

void KlipperController::cancelJob()
{
	if (!isConnected()) return;
	sendGcodeViaApi(QStringLiteral("CANCEL_PRINT"));
	emit logMessage(QStringLiteral("[Klipper] Cancel requested"));
}

bool KlipperController::pause()
{
	if (!isConnected() || !jobActive_ || jobPaused_) return false;
	sendGcodeViaApi(QStringLiteral("PAUSE"));
	emit logMessage(QStringLiteral("[Klipper] Pause requested"));
	return true;
}

bool KlipperController::resume()
{
	if (!isConnected() || !jobActive_ || !jobPaused_) return false;
	sendGcodeViaApi(QStringLiteral("RESUME"));
	emit logMessage(QStringLiteral("[Klipper] Resume requested"));
	return true;
}

// ---------------------------------------------------------------------------
// Immediate commands
// ---------------------------------------------------------------------------

bool KlipperController::sendCommand(const QString &line)
{
	if (!isConnected()) return false;
	sendGcodeViaApi(line.trimmed());
	return true;
}

void KlipperController::sendGcodeViaApi(const QString &gcode)
{
	// Use Moonraker's gcode API
	const QString encoded = QUrl::toPercentEncoding(gcode);
	httpPost(QStringLiteral("/api/printer/command"),
		QJsonObject{{QStringLiteral("command"), gcode}},
		[](const QJsonObject &) {},
		[this, gcode](const QString &err) {
			emit logMessage(QStringLiteral("[Klipper] G-code error (%1): %2").arg(gcode, err));
		}
	);
	emit logMessage(QStringLiteral("> %1").arg(gcode));
}

// ---------------------------------------------------------------------------
// Motion
// ---------------------------------------------------------------------------

bool KlipperController::jog(double dx, double dy, double dz, double feedRate)
{
	if (!isConnected()) return false;

	// Use SET_KINEMATIC_POSITION if not homed, or regular G91/G0/G90
	QString cmd;
	cmd += QStringLiteral("G91\n");
	cmd += QStringLiteral("G0");
	if (dx != 0) cmd += QStringLiteral(" X%1").arg(dx, 0, 'f', 3);
	if (dy != 0) cmd += QStringLiteral(" Y%1").arg(dy, 0, 'f', 3);
	if (dz != 0) cmd += QStringLiteral(" Z%1").arg(dz, 0, 'f', 3);
	cmd += QStringLiteral(" F%1").arg(feedRate, 0, 'f', 0);
	cmd += QStringLiteral("\nG90");

	sendGcodeViaApi(cmd);
	return true;
}

bool KlipperController::jogCancel()
{
	if (!isConnected()) return false;
	sendGcodeViaApi(QStringLiteral("M112")); // Emergency stop, then restart
	return true;
}

bool KlipperController::home()
{
	if (!isConnected()) return false;
	sendGcodeViaApi(QStringLiteral("G28"));
	return true;
}

bool KlipperController::setOrigin()
{
	if (!isConnected()) return false;
	sendGcodeViaApi(QStringLiteral("G92 X0 Y0 Z0"));
	return true;
}

bool KlipperController::emergencyStop()
{
	if (!isConnected()) return false;
	sendGcodeViaApi(QStringLiteral("M112"));
	httpPost(QStringLiteral("/api/printer/emergency_stop"), QJsonObject());
	return true;
}

// ---------------------------------------------------------------------------
// Temperature
// ---------------------------------------------------------------------------

bool KlipperController::setExtruderTemp(int index, double celsius)
{
	if (!isConnected()) return false;
	if (index == 0)
		sendGcodeViaApi(QStringLiteral("M104 S%1").arg(celsius, 0, 'f', 1));
	else
		sendGcodeViaApi(QStringLiteral("M104 T%1 S%2").arg(index).arg(celsius, 0, 'f', 1));
	return true;
}

bool KlipperController::setBedTemp(double celsius)
{
	if (!isConnected()) return false;
	sendGcodeViaApi(QStringLiteral("M140 S%1").arg(celsius, 0, 'f', 1));
	return true;
}

bool KlipperController::setFanSpeed(int index, int speed0to255)
{
	if (!isConnected()) return false;
	if (index == 0)
		sendGcodeViaApi(QStringLiteral("M106 S%1").arg(speed0to255));
	else
		sendGcodeViaApi(QStringLiteral("M106 P%1 S%2").arg(index).arg(speed0to255));
	return true;
}

// ---------------------------------------------------------------------------
// Poll timer
// ---------------------------------------------------------------------------

void KlipperController::onPollTimer()
{
	if (!isConnected()) return;
	requestStatusReport();
}

} // namespace laserapp
