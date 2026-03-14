// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "drone_unit.h"

#include <QLineF>
#include <QTimer>
#include <QUdpSocket>
#include <QUuid>
#include <cmath>

namespace laserapp {

// ---------------------------------------------------------------------------
// Construction
// ---------------------------------------------------------------------------

DroneUnit::DroneUnit(const TransportUnitInfo &config, QObject *parent)
	: QObject(parent)
	, info_(config)
{
	if (info_.id.isEmpty())
		info_.id = QUuid::createUuid().toString(QUuid::WithoutBraces);

	info_.type = TransportUnitInfo::Type::Drone;

	if (info_.maxAltitudeM > 0.0)
		maxAltitude_ = info_.maxAltitudeM;

	heartbeatTimer_ = new QTimer(this);
	heartbeatTimer_->setInterval(1000);
	connect(heartbeatTimer_, &QTimer::timeout, this, &DroneUnit::sendHeartbeat);

	arrivalTimer_ = new QTimer(this);
	arrivalTimer_->setInterval(250);
	connect(arrivalTimer_, &QTimer::timeout, this, &DroneUnit::checkArrival);

	staleHeartbeatTimer_ = new QTimer(this);
	staleHeartbeatTimer_->setSingleShot(true);
	connect(staleHeartbeatTimer_, &QTimer::timeout, this, [this]() {
		if (info_.status != TransportUnitInfo::Status::Offline) {
			setStatus(TransportUnitInfo::Status::Error);
			emit errorOccurred(QStringLiteral("Heartbeat timeout — no response from drone"));
		}
	});
}

DroneUnit::~DroneUnit()
{
	disconnectDevice();
}

// ---------------------------------------------------------------------------
// Connection
// ---------------------------------------------------------------------------

bool DroneUnit::connectDevice(QString *error)
{
	if (isConnected()) {
		if (error)
			*error = QStringLiteral("Already connected");
		return false;
	}

	// Parse address as "host:port".
	QString host = QStringLiteral("127.0.0.1");
	quint16 port = 14550;

	int colonIdx = info_.address.lastIndexOf(QLatin1Char(':'));
	if (colonIdx > 0) {
		host = info_.address.left(colonIdx);
		port = static_cast<quint16>(
		    info_.address.mid(colonIdx + 1).toUShort());
	} else if (!info_.address.isEmpty()) {
		host = info_.address;
	}

	remoteHost_ = QHostAddress(host);
	remotePort_ = port;

	socket_ = new QUdpSocket(this);

	// Bind to a local port to receive datagrams.
	// Use port 0 to let the OS pick an available port.
	if (!socket_->bind(QHostAddress::AnyIPv4, 0)) {
		QString msg = QStringLiteral("Failed to bind UDP socket: %1")
		                  .arg(socket_->errorString());
		if (error)
			*error = msg;
		delete socket_;
		socket_ = nullptr;
		setStatus(TransportUnitInfo::Status::Error);
		return false;
	}

	connect(socket_, &QUdpSocket::readyRead, this, &DroneUnit::onDatagramReady);

	setStatus(TransportUnitInfo::Status::Idle);
	heartbeatTimer_->start();
	staleHeartbeatTimer_->start(kHeartbeatTimeoutMs);
	sendHeartbeat(); // send first heartbeat immediately

	emit connected();
	return true;
}

void DroneUnit::disconnectDevice()
{
	heartbeatTimer_->stop();
	arrivalTimer_->stop();
	staleHeartbeatTimer_->stop();

	if (socket_) {
		socket_->close();
		delete socket_;
		socket_ = nullptr;
	}

	armed_ = false;
	flying_ = false;
	hasTarget_ = false;

	if (info_.status != TransportUnitInfo::Status::Offline) {
		setStatus(TransportUnitInfo::Status::Offline);
		emit disconnected();
	}
}

bool DroneUnit::isConnected() const
{
	return socket_ != nullptr && socket_->state() != QAbstractSocket::UnconnectedState;
}

// ---------------------------------------------------------------------------
// Commands
// ---------------------------------------------------------------------------

void DroneUnit::arm()
{
	if (!isConnected())
		return;

	QByteArray frame = parser_.buildCommandLong(
	    1, 1, mavlink::MAV_CMD_COMPONENT_ARM_DISARM, 1.0f);
	sendBytes(frame);
}

void DroneUnit::disarm()
{
	if (!isConnected())
		return;

	QByteArray frame = parser_.buildCommandLong(
	    1, 1, mavlink::MAV_CMD_COMPONENT_ARM_DISARM, 0.0f);
	sendBytes(frame);
}

void DroneUnit::takeoff(double altitudeM)
{
	if (!isConnected())
		return;

	double alt = qMin(altitudeM, maxAltitude_);

	QByteArray frame = parser_.buildCommandLong(
	    1, 1, mavlink::MAV_CMD_NAV_TAKEOFF,
	    0, 0, 0, 0, 0, 0, static_cast<float>(alt));
	sendBytes(frame);

	flying_ = true;
}

void DroneUnit::land()
{
	if (!isConnected())
		return;

	QByteArray frame = parser_.buildCommandLong(
	    1, 1, mavlink::MAV_CMD_NAV_LAND);
	sendBytes(frame);
}

void DroneUnit::returnToLaunch()
{
	if (!isConnected())
		return;

	QByteArray frame = parser_.buildCommandLong(
	    1, 1, mavlink::MAV_CMD_NAV_RETURN_TO_LAUNCH);
	sendBytes(frame);
}

void DroneUnit::navigateTo(QPointF target, double altitudeM)
{
	if (!isConnected())
		return;

	sendSetModeGuided();

	double alt = qMin(altitudeM, maxAltitude_);
	targetPos_ = target;
	targetAlt_ = alt;
	hasTarget_ = true;

	// NED frame: z is negative-up.
	QByteArray frame = parser_.buildSetPositionTargetLocalNed(
	    1, 1,
	    static_cast<float>(target.x()),
	    static_cast<float>(target.y()),
	    static_cast<float>(-alt));
	sendBytes(frame);

	setStatus(TransportUnitInfo::Status::Moving);
	arrivalTimer_->start();
}

void DroneUnit::emergencyStop()
{
	if (!isConnected())
		return;

	// Immediate land command.
	land();
	hasTarget_ = false;
	arrivalTimer_->stop();
}

// ---------------------------------------------------------------------------
// Configuration
// ---------------------------------------------------------------------------

void DroneUnit::setMaxAltitude(double meters)
{
	maxAltitude_ = qMax(0.5, meters);
}

double DroneUnit::maxAltitude() const
{
	return maxAltitude_;
}

// ---------------------------------------------------------------------------
// State
// ---------------------------------------------------------------------------

const TransportUnitInfo &DroneUnit::info() const
{
	return info_;
}

bool DroneUnit::isArmed() const
{
	return armed_;
}

bool DroneUnit::isFlying() const
{
	return flying_;
}

// ---------------------------------------------------------------------------
// Data handling
// ---------------------------------------------------------------------------

void DroneUnit::onDatagramReady()
{
	while (socket_ && socket_->hasPendingDatagrams()) {
		QByteArray datagram;
		datagram.resize(static_cast<int>(socket_->pendingDatagramSize()));
		QHostAddress sender;
		quint16 senderPort = 0;
		socket_->readDatagram(datagram.data(), datagram.size(),
		                      &sender, &senderPort);

		// Update remote endpoint from first received datagram if needed.
		if (remoteHost_.isNull() || remoteHost_ == QHostAddress::Any) {
			remoteHost_ = sender;
			remotePort_ = senderPort;
		}

		auto messages = parser_.parse(datagram);
		for (const auto &msg : messages)
			processMessage(msg);
	}
}

void DroneUnit::processMessage(const mavlink::MavlinkMessage &msg)
{
	switch (msg.msgId) {
	case mavlink::MSG_HEARTBEAT: {
		staleHeartbeatTimer_->start(kHeartbeatTimeoutMs);
		auto hb = mavlink::MavlinkParser::decodeHeartbeat(msg.payload);

		bool wasArmed = armed_;
		armed_ = (hb.baseMode & mavlink::MAV_MODE_FLAG_SAFETY_ARMED) != 0;

		if (armed_ && !wasArmed) {
			emit armed();
		} else if (!armed_ && wasArmed) {
			flying_ = false;
			emit disarmed();
		}

		// Update status based on system_status.
		if (hb.systemStatus == 3) { // MAV_STATE_STANDBY
			if (info_.status == TransportUnitInfo::Status::Offline)
				setStatus(TransportUnitInfo::Status::Idle);
		} else if (hb.systemStatus == 6) { // MAV_STATE_CRITICAL
			setStatus(TransportUnitInfo::Status::Error);
		}
		break;
	}

	case mavlink::MSG_SYS_STATUS: {
		auto ss = mavlink::MavlinkParser::decodeSysStatus(msg.payload);
		int percent = static_cast<int>(ss.batteryRemaining);
		double voltageV = ss.voltageBattery / 1000.0;

		info_.batteryPercent = percent;
		emit batteryUpdated(percent, voltageV);
		break;
	}

	case mavlink::MSG_LOCAL_POSITION_NED: {
		auto lp = mavlink::MavlinkParser::decodeLocalPositionNed(msg.payload);

		// Convert NED to position: x=north, y=east, z negative=up.
		QPointF pos(static_cast<double>(lp.x), static_cast<double>(lp.y));
		double altitude = static_cast<double>(-lp.z);

		// Compute heading from velocity.
		double heading = 0.0;
		if (std::abs(lp.vx) > 0.01 || std::abs(lp.vy) > 0.01)
			heading = std::atan2(static_cast<double>(lp.vy),
			                     static_cast<double>(lp.vx))
			          * 180.0 / M_PI;

		info_.position = pos;
		info_.heading = heading;
		altitude_ = altitude;
		emit positionUpdated(pos, altitude, heading);

		// Detect landing.
		if (flying_ && altitude < 0.1 && !hasTarget_) {
			flying_ = false;
			setStatus(TransportUnitInfo::Status::Idle);
			emit landed();
		}
		break;
	}

	case mavlink::MSG_COMMAND_ACK: {
		auto ack = mavlink::MavlinkParser::decodeCommandAck(msg.payload);
		if (ack.result != mavlink::MAV_RESULT_ACCEPTED) {
			emit errorOccurred(
			    QStringLiteral("Command %1 rejected (result=%2)")
			        .arg(ack.command)
			        .arg(ack.result));
		}
		break;
	}

	case mavlink::MSG_STATUSTEXT: {
		auto st = mavlink::MavlinkParser::decodeStatusText(msg.payload);
		QString text = QString::fromUtf8(st.text).trimmed();
		emit statusMessage(static_cast<int>(st.severity), text);
		break;
	}

	default:
		break;
	}
}

// ---------------------------------------------------------------------------
// Heartbeat / arrival
// ---------------------------------------------------------------------------

void DroneUnit::sendHeartbeat()
{
	if (!isConnected())
		return;
	sendBytes(parser_.buildHeartbeat());
}

void DroneUnit::checkArrival()
{
	if (!hasTarget_)
		return;

	double xyDist = QLineF(info_.position, targetPos_).length();
	double altDiff = std::abs(altitude_ - targetAlt_);
	constexpr double kXYThreshold = 2.0;   // meters
	constexpr double kAltThreshold = 1.0;  // meters
	if (xyDist < kXYThreshold && altDiff < kAltThreshold) {
		hasTarget_ = false;
		arrivalTimer_->stop();
		setStatus(TransportUnitInfo::Status::Idle);
		emit arrivedAtTarget();
	}
}

// ---------------------------------------------------------------------------
// Helpers
// ---------------------------------------------------------------------------

void DroneUnit::sendSetModeGuided()
{
	// SET_MODE with custom_mode = 4 (ArduPilot GUIDED),
	// base_mode = 1 (MAV_MODE_FLAG_CUSTOM_MODE_ENABLED).
	sendBytes(parser_.buildSetMode(1, 1, 4));
}

void DroneUnit::setStatus(TransportUnitInfo::Status s)
{
	if (info_.status == s)
		return;
	info_.status = s;
	emit statusChanged(s);
}

void DroneUnit::sendBytes(const QByteArray &data)
{
	if (socket_)
		socket_->writeDatagram(data, remoteHost_, remotePort_);
}

} // namespace laserapp
