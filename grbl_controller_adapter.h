// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once
// grbl_controller_adapter.h -- Adapter wrapping the legacy GrblController
// (std::function callbacks) into the LaserController interface (Qt signals).
//
// This allows MachineSession and FleetManager to treat GRBL machines
// uniformly alongside Smoothie, Ruida, Galvo, Industrial, etc.

#include "laser_controller.h"
#include "grbl_controller.h"

#include <QSharedPointer>

namespace laserapp {

class GrblControllerAdapter : public LaserController {
	Q_OBJECT
public:
	explicit GrblControllerAdapter(QObject *parent = nullptr);
	~GrblControllerAdapter() override;

	/// Access the underlying GrblController for legacy code paths.
	GrblController *grbl();
	const GrblController *grbl() const;

	// -- LaserController interface -------------------------------------------

	QString name() const override;
	QString displayName() const override;
	ControllerFamily family() const override;
	ControllerCaps capabilities() const override;
	ConnectionState connectionState() const override;
	QStringList availablePorts() const override;

	bool connectSerial(const QString &port, int baudRate, QString *error = nullptr) override;
	bool connectTcp(const QString &host, quint16 port, QString *error = nullptr) override;
	bool autoDetect(QString *error = nullptr) override;
	void disconnect() override;

	void setAutoReconnect(bool enabled) override;
	bool autoReconnect() const override;

	ControllerStatus status() const override;
	void requestStatusReport() override;

	bool sendProgram(const QString &programText, int startLine = 0) override;
	void cancelJob() override;
	bool pause() override;
	bool resume() override;
	bool isSending() const override;
	bool isPaused() const override;

	bool sendCommand(const QString &line) override;
	bool sendCommands(const QStringList &lines) override;

	bool jog(double dx, double dy, double dz = 0, double feedRate = 1000) override;
	bool jogCancel() override;

	bool home() override;
	bool setOrigin() override;
	bool goToOrigin() override;
	bool unlock() override;

	bool frame(const QRectF &boundingBox, double feedRate = 1000) override;
	bool testFire(double powerPercent, int durationMs) override;

	bool overrideFeedRate(int percent) override;
	bool overrideLaserPower(int percent) override;
	bool overrideRapidRate(int percent) override;

	bool setSpindleSpeed(double rpm) override;
	bool spindleOn(bool clockwise = true) override;
	bool spindleOff() override;
	bool setCoolant(bool mist, bool flood) override;

	bool probe(int axis, double feedRate, double maxDist) override;
	bool setWorkOffset(int index) override;
	bool saveWorkOffset(int index) override;

	void setLogFilePath(const QString &path) override;

	QStringList firmwareProfiles() const override;
	QString activeFirmwareProfile() const override;
	bool setFirmwareProfile(const QString &profile) override;

private:
	/// Installs std::function callbacks on the GrblController that emit
	/// the corresponding LaserController Qt signals.
	void installCallbacks();

	QSharedPointer<GrblController> grbl_;
	ControllerStatus cachedStatus_;
};

} // namespace laserapp
