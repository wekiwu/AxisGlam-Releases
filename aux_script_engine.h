// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include <QObject>
#include <QString>

namespace laserapp { class AuxiliaryManager; }

/// Bridge object injected into the QJSEngine as "aux".  All methods are
/// Q_INVOKABLE so they can be called from JavaScript.  Global aliases
/// (e.g. `var digitalWrite = aux.digitalWrite.bind(aux)`) are set up by
/// AuxScriptEngine so scripts can call functions directly.
class AuxScriptBridge : public QObject {
	Q_OBJECT
public:
	explicit AuxScriptBridge(laserapp::AuxiliaryManager *mgr, int deviceIndex, QObject *parent = nullptr);

	// Digital I/O
	Q_INVOKABLE bool digitalWrite(int pin, int value);
	Q_INVOKABLE int  digitalRead(int pin);

	// Analog
	Q_INVOKABLE int  analogRead(int pin);
	Q_INVOKABLE bool setPwm(int pin, int value);

	// Servo
	Q_INVOKABLE bool setServo(int pin, int angle);

	// Raw command
	Q_INVOKABLE QString sendCommand(const QString &cmd);

	// Timing
	Q_INVOKABLE void delay(int ms);

	// Output
	Q_INVOKABLE void print(const QString &msg);

	// Conveyor shortcuts
	Q_INVOKABLE bool conveyorStart();
	Q_INVOKABLE bool conveyorStop();
	Q_INVOKABLE bool conveyorSpeed(int speed);
	Q_INVOKABLE bool conveyorDir(int dir);

	bool isRunning() const;
	void requestStop();

signals:
	void outputLine(const QString &text);

private:
	laserapp::AuxiliaryManager *manager_;
	int deviceIndex_;
	bool running_ = true;
};

/// Manages a QJSEngine instance, injects AuxScriptBridge, and evaluates
/// user scripts.  A fresh engine is created per execution to avoid stale
/// state.  The script text is stored for persistence (saved/loaded by
/// AuxiliaryManager).
class AuxScriptEngine : public QObject {
	Q_OBJECT
public:
	explicit AuxScriptEngine(laserapp::AuxiliaryManager *mgr, QObject *parent = nullptr);

	void runScript(const QString &script, int deviceIndex, const QString &eventName = {});
	void stopScript();
	bool isRunning() const;

	// Script storage
	void setScript(const QString &script);
	QString script() const;

signals:
	void outputLine(const QString &text);
	void scriptStarted();
	void scriptFinished(bool success, const QString &error);

private:
	laserapp::AuxiliaryManager *manager_;
	AuxScriptBridge *bridge_ = nullptr;
	QString script_;
};
