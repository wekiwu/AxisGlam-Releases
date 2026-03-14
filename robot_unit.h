// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include "transport_manager.h"

#include <QObject>
#include <QPointF>
#include <QString>

class QTcpSocket;
class QTimer;

#ifdef LASERAPP_HAS_SERIALPORT
class QSerialPort;
#endif

namespace laserapp {

/// A single wheeled robot transport unit.
///
/// Communicates over serial or TCP using a simple text protocol:
///   GOTO X150.0 Y200.0\n, PICKUP\n, DROPOFF\n, POS?\n, BAT?\n,
///   STOP\n, HOME\n, SPEED 0.5\n
class RobotUnit : public QObject {
	Q_OBJECT
public:
	explicit RobotUnit(const TransportUnitInfo &config,
	                   QObject *parent = nullptr);
	~RobotUnit() override;

	// Connection
	bool connectDevice(QString *error = nullptr);
	void disconnectDevice();
	bool isConnected() const;

	// Commands
	void navigateTo(QPointF target);
	void pickup();
	void dropoff();
	void stop();
	void goHome();
	void setSpeed(double mps);
	void queryPosition();
	void queryBattery();

	// State
	const TransportUnitInfo &info() const { return info_; }

signals:
	void connected();
	void disconnected();
	void positionUpdated(QPointF pos, double heading);
	void batteryUpdated(int percent);
	void arrived();
	void loaded();
	void unloaded();
	void errorOccurred(const QString &msg);
	void statusChanged(laserapp::TransportUnitInfo::Status status);

private:
	void sendCommand(const QString &cmd);
	void onDataReceived();
	void processLine(const QString &line);
	void setStatus(TransportUnitInfo::Status s);
	void startHeartbeat();
	void stopHeartbeat();
	void attemptReconnect();

	TransportUnitInfo info_;
	QByteArray responseBuffer_;
	QTimer *heartbeatTimer_ = nullptr;
	QTimer *reconnectTimer_ = nullptr;
	int reconnectAttempts_ = 0;
	QString lastHost_;
	quint16 lastPort_ = 0;

	static constexpr int kMaxReconnectAttempts = 5;
	static constexpr int kReconnectIntervalMs = 5000;

#ifdef LASERAPP_HAS_SERIALPORT
	QSerialPort *serialPort_ = nullptr;
#endif
	QTcpSocket *tcpSocket_ = nullptr;
};

} // namespace laserapp
