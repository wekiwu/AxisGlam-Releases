// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include "sensor_source.h"

class QTimer;

namespace laserapp {

class McuBridge;  // forward — shared serial transport for auxiliary MCU

/// ToF distance sensor bridged via an auxiliary microcontroller.
///
/// Protocol (text-based, shared serial line with other MCU commands):
///   Request:  TOF_READ [channel]\n
///   Response: TOF <channel> <distanceMm> <status>\n
///
///   Request:  TOF_START <intervalMs> [channel]\n
///   Response: OK\n  (then periodic TOF responses)
///
///   Request:  TOF_STOP [channel]\n
///   Response: OK\n
class McuBridgeSensor : public SensorSource {
	Q_OBJECT
public:
	explicit McuBridgeSensor(QObject *parent = nullptr);
	~McuBridgeSensor() override;

	// SensorSource interface
	QString sensorType() const override { return QStringLiteral("mcu_bridge"); }
	SensorSourceInfo info() const override { return info_; }
	void setInfo(const SensorSourceInfo &info) override { info_ = info; }
	State state() const override { return state_; }
	bool connectSensor() override;
	void disconnectSensor() override;
	SensorReading lastReading() const override { return lastReading_; }
	bool requestSingleReading() override;
	bool startContinuous(int intervalMs = 50) override;
	void stopContinuous() override;

	/// Set the MCU bridge for serial transport.
	void setMcuBridge(McuBridge *bridge) { bridge_ = bridge; }

	/// Sensor channel on the MCU (0-based, for boards with multiple ToF sensors).
	void setChannel(int ch) { channel_ = ch; }
	int channel() const { return channel_; }

private slots:
	void onPollTimer();

private:
	void sendCommand(const QString &cmd);

	SensorSourceInfo info_;
	State state_ = State::Disconnected;

	McuBridge *bridge_ = nullptr;
	int channel_ = 0;
	QTimer *pollTimer_ = nullptr;
	SensorReading lastReading_;
};

} // namespace laserapp
