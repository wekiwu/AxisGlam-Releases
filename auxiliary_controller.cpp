// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "auxiliary_controller.h"

namespace laserapp {

AuxiliaryController::AuxiliaryController(QObject *parent)
	: QObject(parent) {}

AuxiliaryController::~AuxiliaryController() = default;

bool AuxiliaryController::digitalWrite(int pin, int value) {
	const QString resp = sendCommand(QStringLiteral("DIGITAL_WRITE %1 %2").arg(pin).arg(value));
	return resp.startsWith(QStringLiteral("OK"), Qt::CaseInsensitive);
}

int AuxiliaryController::digitalRead(int pin) {
	const QString resp = sendCommand(QStringLiteral("DIGITAL_READ %1").arg(pin));
	if (resp.startsWith(QStringLiteral("OK"), Qt::CaseInsensitive)) {
		// Response: "OK value"
		const QStringList parts = resp.split(' ', Qt::SkipEmptyParts);
		if (parts.size() >= 2) {
			bool ok = false;
			const int val = parts[1].toInt(&ok);
			return ok ? val : -1;
		}
	}
	return -1;
}

int AuxiliaryController::analogRead(int pin) {
	const QString resp = sendCommand(QStringLiteral("ANALOG_READ %1").arg(pin));
	if (resp.startsWith(QStringLiteral("OK"), Qt::CaseInsensitive)) {
		const QStringList parts = resp.split(' ', Qt::SkipEmptyParts);
		if (parts.size() >= 2) {
			bool ok = false;
			const int val = parts[1].toInt(&ok);
			return ok ? val : -1;
		}
	}
	return -1;
}

bool AuxiliaryController::setPwm(int pin, int value) {
	const QString resp = sendCommand(QStringLiteral("PWM %1 %2").arg(pin).arg(value));
	return resp.startsWith(QStringLiteral("OK"), Qt::CaseInsensitive);
}

bool AuxiliaryController::setServo(int pin, int angle) {
	const QString resp = sendCommand(QStringLiteral("SERVO %1 %2").arg(pin).arg(angle));
	return resp.startsWith(QStringLiteral("OK"), Qt::CaseInsensitive);
}

void AuxiliaryController::watchPin(int pin) {
	sendCommandAsync(QStringLiteral("WATCH %1").arg(pin));
}

void AuxiliaryController::unwatchPin(int pin) {
	sendCommandAsync(QStringLiteral("UNWATCH %1").arg(pin));
}

bool AuxiliaryController::queryDeviceInfo() {
	const QString resp = sendCommand(QStringLiteral("INFO"));
	if (!resp.startsWith(QStringLiteral("OK"), Qt::CaseInsensitive)) {
		return false;
	}
	// Parse: "OK name=MyDevice type=Arduino version=1.0"
	QString name, type, version;
	const QStringList tokens = resp.mid(3).split(' ', Qt::SkipEmptyParts);
	for (const QString &tok : tokens) {
		const int eq = tok.indexOf('=');
		if (eq < 0) continue;
		const QString key = tok.left(eq).toLower();
		const QString val = tok.mid(eq + 1);
		if (key == QStringLiteral("name")) name = val;
		else if (key == QStringLiteral("type")) type = val;
		else if (key == QStringLiteral("version")) version = val;
	}
	emit deviceInfoReceived(name, type, version);
	return true;
}

} // namespace laserapp
