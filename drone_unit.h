// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include "mavlink_parser.h"
#include "transport_manager.h"

#include <QObject>
#include <QPointF>
#include <QString>

class QUdpSocket;
class QTimer;

namespace laserapp {

/// A single drone transport unit communicating via MAVLink v2 over UDP.
class DroneUnit : public QObject {
	Q_OBJECT
public:
	explicit DroneUnit(const TransportUnitInfo &config,
	                   QObject *parent = nullptr);
	~DroneUnit() override;

	// Connection
	bool connectDevice(QString *error = nullptr);
	void disconnectDevice();
	bool isConnected() const;

	// Commands
	void arm();
	void disarm();
	void takeoff(double altitudeM);
	void land();
	void returnToLaunch();
	void navigateTo(QPointF target, double altitudeM);
	void emergencyStop();

	// Configuration
	void setMaxAltitude(double meters);
	double maxAltitude() const;

	// State
	const TransportUnitInfo &info() const;
	bool isArmed() const;
	bool isFlying() const;

signals:
	void connected();
	void disconnected();
	void positionUpdated(QPointF pos, double altitude, double heading);
	void batteryUpdated(int percent, double voltageV);
	void armed();
	void disarmed();
	void arrivedAtTarget();
	void landed();
	void statusChanged(TransportUnitInfo::Status status);
	void statusMessage(int severity, const QString &text);
	void errorOccurred(const QString &msg);

private:
	void onDatagramReady();
	void processMessage(const mavlink::MavlinkMessage &msg);
	void sendHeartbeat();
	void checkArrival();
	void sendSetModeGuided();
	void setStatus(TransportUnitInfo::Status s);
	void sendBytes(const QByteArray &data);

	TransportUnitInfo info_;
	QUdpSocket *socket_ = nullptr;
	QHostAddress remoteHost_;
	quint16 remotePort_ = 14550;
	mavlink::MavlinkParser parser_;
	QTimer *heartbeatTimer_ = nullptr;
	QTimer *arrivalTimer_ = nullptr;
	QTimer *staleHeartbeatTimer_ = nullptr;
	static constexpr int kHeartbeatTimeoutMs = 10000; // 10 seconds
	QPointF targetPos_;
	double targetAlt_ = 2.0;
	double maxAltitude_ = 3.0;
	double altitude_ = 0.0;
	bool armed_ = false;
	bool flying_ = false;
	bool hasTarget_ = false;
};

} // namespace laserapp
