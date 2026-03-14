// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "aux_script_engine.h"
#include "auxiliary_manager.h"
#include "auxiliary_controller.h"

#if defined(LASERAPP_USE_QT_QML)
	#include <QJSEngine>
	#include <QJSValue>
#endif

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QTimer>

// ─── AuxScriptBridge ────────────────────────────────────────────────────────

AuxScriptBridge::AuxScriptBridge(laserapp::AuxiliaryManager *mgr, int deviceIndex, QObject *parent)
	: QObject(parent)
	, manager_(mgr)
	, deviceIndex_(deviceIndex) {}

static laserapp::AuxiliaryController *getDevice(laserapp::AuxiliaryManager *mgr, int idx) {
	auto *dev = mgr->deviceAt(idx);
	if (!dev || !dev->isConnected()) return nullptr;
	return dev;
}

bool AuxScriptBridge::digitalWrite(int pin, int value) {
	auto *dev = getDevice(manager_, deviceIndex_);
	return dev ? dev->digitalWrite(pin, value) : false;
}

int AuxScriptBridge::digitalRead(int pin) {
	auto *dev = getDevice(manager_, deviceIndex_);
	return dev ? dev->digitalRead(pin) : -1;
}

int AuxScriptBridge::analogRead(int pin) {
	auto *dev = getDevice(manager_, deviceIndex_);
	return dev ? dev->analogRead(pin) : -1;
}

bool AuxScriptBridge::setPwm(int pin, int value) {
	auto *dev = getDevice(manager_, deviceIndex_);
	return dev ? dev->setPwm(pin, value) : false;
}

bool AuxScriptBridge::setServo(int pin, int angle) {
	auto *dev = getDevice(manager_, deviceIndex_);
	return dev ? dev->setServo(pin, angle) : false;
}

QString AuxScriptBridge::sendCommand(const QString &cmd) {
	auto *dev = getDevice(manager_, deviceIndex_);
	return dev ? dev->sendCommand(cmd) : QString();
}

void AuxScriptBridge::delay(int ms) {
	if (!running_ || ms <= 0) return;
	const int capped = qMin(ms, 30000);

	QElapsedTimer elapsed;
	elapsed.start();
	while (running_ && elapsed.elapsed() < capped) {
		const int remaining = capped - static_cast<int>(elapsed.elapsed());
		if (remaining <= 0) break;
		QEventLoop loop;
		QTimer::singleShot(qMin(remaining, 50), &loop, &QEventLoop::quit);
		loop.exec();
	}
}

void AuxScriptBridge::print(const QString &msg) {
	emit outputLine(msg);
}

bool AuxScriptBridge::conveyorStart() {
	auto *dev = getDevice(manager_, deviceIndex_);
	if (!dev) return false;
	return dev->sendCommand(QStringLiteral("CONVEYOR START"))
		.startsWith(QStringLiteral("OK"), Qt::CaseInsensitive);
}

bool AuxScriptBridge::conveyorStop() {
	auto *dev = getDevice(manager_, deviceIndex_);
	if (!dev) return false;
	return dev->sendCommand(QStringLiteral("CONVEYOR STOP"))
		.startsWith(QStringLiteral("OK"), Qt::CaseInsensitive);
}

bool AuxScriptBridge::conveyorSpeed(int speed) {
	auto *dev = getDevice(manager_, deviceIndex_);
	if (!dev) return false;
	return dev->sendCommand(QStringLiteral("CONVEYOR SPEED %1").arg(speed))
		.startsWith(QStringLiteral("OK"), Qt::CaseInsensitive);
}

bool AuxScriptBridge::conveyorDir(int dir) {
	auto *dev = getDevice(manager_, deviceIndex_);
	if (!dev) return false;
	return dev->sendCommand(QStringLiteral("CONVEYOR DIR %1").arg(dir))
		.startsWith(QStringLiteral("OK"), Qt::CaseInsensitive);
}

bool AuxScriptBridge::isRunning() const {
	return running_;
}

void AuxScriptBridge::requestStop() {
	running_ = false;
}

// ─── AuxScriptEngine ───────────────────────────────────────────────────────

AuxScriptEngine::AuxScriptEngine(laserapp::AuxiliaryManager *mgr, QObject *parent)
	: QObject(parent)
	, manager_(mgr) {}

void AuxScriptEngine::setScript(const QString &script) {
	script_ = script;
}

QString AuxScriptEngine::script() const {
	return script_;
}

bool AuxScriptEngine::isRunning() const {
	return bridge_ != nullptr;
}

void AuxScriptEngine::stopScript() {
	if (bridge_) {
		bridge_->requestStop();
	}
}

void AuxScriptEngine::runScript(const QString &script, int deviceIndex, const QString &eventName) {
#if !defined(LASERAPP_USE_QT_QML)
	Q_UNUSED(script);
	Q_UNUSED(deviceIndex);
	Q_UNUSED(eventName);
	emit scriptFinished(false, QStringLiteral("QJSEngine not available (Qt Qml module missing)"));
	return;
#else
	if (bridge_) {
		emit outputLine(QStringLiteral("[Script already running]"));
		return;
	}

	emit scriptStarted();

	QJSEngine engine;
	bridge_ = new AuxScriptBridge(manager_, deviceIndex);
	connect(bridge_, &AuxScriptBridge::outputLine, this, &AuxScriptEngine::outputLine);

	// Inject bridge as "aux" global
	QJSValue auxObj = engine.newQObject(bridge_);
	engine.globalObject().setProperty(QStringLiteral("aux"), auxObj);

	// Set up global aliases so users can call e.g. digitalWrite(13, 1) directly
	static const char *aliases[] = {
		"digitalWrite", "digitalRead", "analogRead", "setPwm", "setServo",
		"sendCommand", "delay", "print",
		"conveyorStart", "conveyorStop", "conveyorSpeed", "conveyorDir",
		nullptr
	};
	QString aliasSetup;
	for (int i = 0; aliases[i]; ++i) {
		aliasSetup += QStringLiteral("var %1 = aux.%1.bind(aux);\n")
			.arg(QLatin1String(aliases[i]));
	}
	engine.evaluate(aliasSetup);

	// Set event name if triggered by an event
	if (!eventName.isEmpty()) {
		engine.globalObject().setProperty(QStringLiteral("event"), eventName);
	} else {
		engine.globalObject().setProperty(QStringLiteral("event"), QStringLiteral(""));
	}

	// Inject job context globals
	const auto &ctx = manager_->jobContext();
	engine.globalObject().setProperty(QStringLiteral("jobName"), ctx.fileName);
	engine.globalObject().setProperty(QStringLiteral("layerCount"), ctx.layerCount);
	engine.globalObject().setProperty(QStringLiteral("totalLines"), ctx.totalLines);

	// Execute the script
	emit outputLine(QStringLiteral("[Script started]"));
	QJSValue result = engine.evaluate(script);

	bool success = true;
	QString error;
	if (result.isError()) {
		success = false;
		error = QStringLiteral("Line %1: %2")
			.arg(result.property(QStringLiteral("lineNumber")).toInt())
			.arg(result.toString());
		emit outputLine(QStringLiteral("[Error] %1").arg(error));
	} else if (!bridge_->isRunning()) {
		emit outputLine(QStringLiteral("[Script stopped by user]"));
	} else {
		emit outputLine(QStringLiteral("[Script finished]"));
	}

	// Cleanup
	delete bridge_;
	bridge_ = nullptr;

	emit scriptFinished(success, error);
#endif
}
