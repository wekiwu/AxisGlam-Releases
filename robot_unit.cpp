// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "robot_unit.h"

#include <QTcpSocket>
#include <QTimer>
#include <QUuid>

#ifdef LASERAPP_HAS_SERIALPORT
#include <QSerialPort>
#endif

namespace laserapp {

// ---------------------------------------------------------------------------
// Construction
// ---------------------------------------------------------------------------

RobotUnit::RobotUnit(const TransportUnitInfo &config, QObject *parent)
	: QObject(parent)
	, info_(config)
{
	if (info_.id.isEmpty())
		info_.id = QUuid::createUuid().toString(QUuid::WithoutBraces);

	heartbeatTimer_ = new QTimer(this);
	heartbeatTimer_->setInterval(2000);
	connect(heartbeatTimer_, &QTimer::timeout, this, [this]() {
		if (isConnected())
			queryPosition();
	});

	reconnectTimer_ = new QTimer(this);
	reconnectTimer_->setSingleShot(true);
	connect(reconnectTimer_, &QTimer::timeout, this, &RobotUnit::attemptReconnect);
}

RobotUnit::~RobotUnit()
{
	disconnectDevice();
}

// ---------------------------------------------------------------------------
// Connection
// ---------------------------------------------------------------------------

bool RobotUnit::connectDevice(QString *error)
{
	if (isConnected()) {
		if (error)
			*error = QStringLiteral("Already connected");
		return false;
	}

	if (info_.connectionType == QStringLiteral("serial")) {
#ifdef LASERAPP_HAS_SERIALPORT
		serialPort_ = new QSerialPort(this);
		serialPort_->setPortName(info_.address);
		serialPort_->setBaudRate(info_.baudRate);
		if (!serialPort_->open(QIODevice::ReadWrite)) {
			QString msg = QStringLiteral("Failed to open serial port %1: %2")
			                  .arg(info_.address, serialPort_->errorString());
			if (error)
				*error = msg;
			delete serialPort_;
			serialPort_ = nullptr;
			setStatus(TransportUnitInfo::Status::Error);
			return false;
		}
		connect(serialPort_, &QSerialPort::readyRead, this,
		        &RobotUnit::onDataReceived);
#else
		if (error)
			*error = QStringLiteral("Serial port support not available");
		setStatus(TransportUnitInfo::Status::Error);
		return false;
#endif
	} else {
		// TCP connection: address expected as "host:port".
		tcpSocket_ = new QTcpSocket(this);

		QString host;
		quint16 port = 5000;
		int colonIdx = info_.address.lastIndexOf(QLatin1Char(':'));
		if (colonIdx > 0) {
			host = info_.address.left(colonIdx);
			port = static_cast<quint16>(
			    info_.address.mid(colonIdx + 1).toUShort());
		} else {
			host = info_.address;
		}

		lastHost_ = host;
		lastPort_ = port;
		reconnectAttempts_ = 0;

		connect(tcpSocket_, &QTcpSocket::readyRead, this,
		        &RobotUnit::onDataReceived);
		connect(tcpSocket_, &QTcpSocket::disconnected, this, [this]() {
			stopHeartbeat();
			setStatus(TransportUnitInfo::Status::Offline);
			emit disconnected();
			// Start reconnect timer if we had a valid connection.
			if (!lastHost_.isEmpty() && reconnectAttempts_ < kMaxReconnectAttempts) {
				reconnectTimer_->start(kReconnectIntervalMs);
			}
		});

		// Use async connection instead of blocking waitForConnected.
		connect(tcpSocket_, &QTcpSocket::connected, this, [this]() {
			reconnectAttempts_ = 0;
			reconnectTimer_->stop();
			setStatus(TransportUnitInfo::Status::Idle);
			startHeartbeat();
			emit connected();
		});
		connect(tcpSocket_, &QAbstractSocket::errorOccurred, this,
		        [this](QAbstractSocket::SocketError) {
			        if (info_.status == TransportUnitInfo::Status::Offline) {
				        // Connection attempt failed.
				        QString msg =
				            QStringLiteral("TCP connect to %1 failed: %2")
				                .arg(info_.address, tcpSocket_->errorString());
				        emit errorOccurred(msg);
				        setStatus(TransportUnitInfo::Status::Error);
			        }
		        });

		tcpSocket_->connectToHost(host, port);
	}

	// For serial, we already know we're connected synchronously.
	if (info_.connectionType == QStringLiteral("serial")) {
		setStatus(TransportUnitInfo::Status::Idle);
		startHeartbeat();
		emit connected();
	}
	// For TCP, the connected() signal handler above will set status.
	return true;
}

void RobotUnit::disconnectDevice()
{
	stopHeartbeat();

#ifdef LASERAPP_HAS_SERIALPORT
	if (serialPort_) {
		if (serialPort_->isOpen())
			serialPort_->close();
		delete serialPort_;
		serialPort_ = nullptr;
	}
#endif

	if (tcpSocket_) {
		if (tcpSocket_->state() != QAbstractSocket::UnconnectedState)
			tcpSocket_->disconnectFromHost();
		delete tcpSocket_;
		tcpSocket_ = nullptr;
	}

	if (info_.status != TransportUnitInfo::Status::Offline) {
		setStatus(TransportUnitInfo::Status::Offline);
		emit disconnected();
	}
}

bool RobotUnit::isConnected() const
{
#ifdef LASERAPP_HAS_SERIALPORT
	if (serialPort_ && serialPort_->isOpen())
		return true;
#endif
	if (tcpSocket_ &&
	    tcpSocket_->state() == QAbstractSocket::ConnectedState)
		return true;
	return false;
}

// ---------------------------------------------------------------------------
// Commands
// ---------------------------------------------------------------------------

void RobotUnit::navigateTo(QPointF target)
{
	sendCommand(QStringLiteral("GOTO X%1 Y%2")
	                .arg(target.x(), 0, 'f', 2)
	                .arg(target.y(), 0, 'f', 2));
}

void RobotUnit::pickup()
{
	sendCommand(QStringLiteral("PICKUP"));
}

void RobotUnit::dropoff()
{
	sendCommand(QStringLiteral("DROPOFF"));
}

void RobotUnit::stop()
{
	sendCommand(QStringLiteral("STOP"));
}

void RobotUnit::goHome()
{
	sendCommand(QStringLiteral("HOME"));
}

void RobotUnit::setSpeed(double mps)
{
	sendCommand(QStringLiteral("SPEED %1").arg(mps, 0, 'f', 2));
}

void RobotUnit::queryPosition()
{
	sendCommand(QStringLiteral("POS?"));
}

void RobotUnit::queryBattery()
{
	sendCommand(QStringLiteral("BAT?"));
}

// ---------------------------------------------------------------------------
// Data handling
// ---------------------------------------------------------------------------

void RobotUnit::sendCommand(const QString &cmd)
{
	QByteArray data = cmd.toUtf8() + '\n';

#ifdef LASERAPP_HAS_SERIALPORT
	if (serialPort_ && serialPort_->isOpen()) {
		serialPort_->write(data);
		return;
	}
#endif

	if (tcpSocket_ &&
	    tcpSocket_->state() == QAbstractSocket::ConnectedState) {
		tcpSocket_->write(data);
	}
}

void RobotUnit::onDataReceived()
{
	QByteArray incoming;

#ifdef LASERAPP_HAS_SERIALPORT
	if (serialPort_ && serialPort_->bytesAvailable() > 0) {
		incoming = serialPort_->readAll();
	} else
#endif
	if (tcpSocket_ && tcpSocket_->bytesAvailable() > 0) {
		incoming = tcpSocket_->readAll();
	}

	responseBuffer_ += incoming;

	// Process complete lines.
	while (true) {
		int nlPos = responseBuffer_.indexOf('\n');
		if (nlPos < 0)
			break;
		QByteArray rawLine = responseBuffer_.left(nlPos).trimmed();
		responseBuffer_.remove(0, nlPos + 1);
		if (rawLine.isEmpty())
			continue;
		processLine(QString::fromUtf8(rawLine));
	}
}

void RobotUnit::processLine(const QString &line)
{
	if (line.startsWith(QStringLiteral("OK MOVING"))) {
		setStatus(TransportUnitInfo::Status::Moving);
	} else if (line.startsWith(QStringLiteral("ARRIVED"))) {
		// ARRIVED X123.4 Y567.8
		static const QRegularExpression re(
		    QStringLiteral(R"(ARRIVED\s+X([\-\d.]+)\s+Y([\-\d.]+))"));
		auto m = re.match(line);
		if (m.hasMatch()) {
			double x = m.captured(1).toDouble();
			double y = m.captured(2).toDouble();
			info_.position = QPointF(x, y);
		}
		setStatus(TransportUnitInfo::Status::Idle);
		emit arrived();
	} else if (line.startsWith(QStringLiteral("OK LOADED"))) {
		setStatus(TransportUnitInfo::Status::Idle);
		emit loaded();
	} else if (line.startsWith(QStringLiteral("OK UNLOADED"))) {
		setStatus(TransportUnitInfo::Status::Idle);
		emit unloaded();
	} else if (line.startsWith(QStringLiteral("POS "))) {
		// POS X123.4 Y567.8 H45.0
		static const QRegularExpression re(QStringLiteral(
		    R"(POS\s+X([\-\d.]+)\s+Y([\-\d.]+)\s+H([\-\d.]+))"));
		auto m = re.match(line);
		if (m.hasMatch()) {
			double x = m.captured(1).toDouble();
			double y = m.captured(2).toDouble();
			double h = m.captured(3).toDouble();
			info_.position = QPointF(x, y);
			info_.heading = h;
			emit positionUpdated(info_.position, info_.heading);
		}
	} else if (line.startsWith(QStringLiteral("BAT "))) {
		// BAT 85
		int pct = line.mid(4).trimmed().toInt();
		info_.batteryPercent = pct;
		emit batteryUpdated(pct);
	} else if (line.startsWith(QStringLiteral("ERR "))) {
		QString msg = line.mid(4).trimmed();
		setStatus(TransportUnitInfo::Status::Error);
		emit errorOccurred(msg);
	}
}

// ---------------------------------------------------------------------------
// Status
// ---------------------------------------------------------------------------

void RobotUnit::setStatus(TransportUnitInfo::Status s)
{
	if (info_.status == s)
		return;
	info_.status = s;
	emit statusChanged(s);
}

// ---------------------------------------------------------------------------
// Heartbeat
// ---------------------------------------------------------------------------

void RobotUnit::startHeartbeat()
{
	if (heartbeatTimer_ && !heartbeatTimer_->isActive())
		heartbeatTimer_->start();
}

void RobotUnit::stopHeartbeat()
{
	if (heartbeatTimer_ && heartbeatTimer_->isActive())
		heartbeatTimer_->stop();
}

void RobotUnit::attemptReconnect()
{
	if (reconnectAttempts_ >= kMaxReconnectAttempts) {
		emit errorOccurred(QStringLiteral("Max reconnection attempts reached"));
		return;
	}
	++reconnectAttempts_;
	#ifdef QT_DEBUG
	qDebug() << "RobotUnit: reconnect attempt" << reconnectAttempts_
	         << "of" << kMaxReconnectAttempts;
	#endif
	connectDevice();
}

} // namespace laserapp
