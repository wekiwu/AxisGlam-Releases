// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "dust_collection_controller.h"
#include "auxiliary_controller.h"

namespace laserapp {

DustCollectionController::DustCollectionController(AuxiliaryController *device, QObject *parent)
	: QObject(parent)
	, device_(device)
{
	spinDownTimer_.setSingleShot(true);
	connect(&spinDownTimer_, &QTimer::timeout, this, &DustCollectionController::spinDownTimeout);

	pressureTimer_.setInterval(1000); // Check pressure every second
	connect(&pressureTimer_, &QTimer::timeout, this, &DustCollectionController::checkPressure);
}

void DustCollectionController::setConfig(const DustCollectionConfig &config)
{
	config_ = config;
	spinDownTimer_.setInterval(config_.spinDownDelayMs);
}

bool DustCollectionController::start()
{
	if (!device_ || !device_->isConnected()) return false;
	const QString resp = device_->sendCommand(QStringLiteral("DUST ON"));
	if (resp.startsWith(QStringLiteral("OK"), Qt::CaseInsensitive)) {
		running_ = true;
		spinDownTimer_.stop();
		if (config_.pressureSensorPin >= 0)
			pressureTimer_.start();
		emit stateChanged();
		return true;
	}
	return false;
}

bool DustCollectionController::stop()
{
	if (!device_ || !device_->isConnected()) return false;
	const QString resp = device_->sendCommand(QStringLiteral("DUST OFF"));
	if (resp.startsWith(QStringLiteral("OK"), Qt::CaseInsensitive)) {
		running_ = false;
		pressureTimer_.stop();
		if (clogged_) {
			clogged_ = false;
			emit clogCleared();
		}
		emit stateChanged();
		return true;
	}
	return false;
}

void DustCollectionController::onJobStarted()
{
	spinDownTimer_.stop();
	if (config_.autoStartOnJob && !running_)
		start();
}

void DustCollectionController::onJobFinished()
{
	if (running_ && config_.spinDownDelayMs > 0) {
		spinDownTimer_.start(config_.spinDownDelayMs);
	} else if (running_ && config_.autoStartOnJob) {
		stop();
	}
}

void DustCollectionController::spinDownTimeout()
{
	if (running_ && config_.autoStartOnJob)
		stop();
}

void DustCollectionController::checkPressure()
{
	if (!device_ || !device_->isConnected() || !running_) return;
	if (config_.pressureSensorPin < 0) return;

	const int rawValue = device_->analogRead(config_.pressureSensorPin);
	currentPressure_ = (rawValue / 1023.0) * 100.0;
	emit pressureUpdated(currentPressure_);

	const bool wasClogged = clogged_;
	clogged_ = (currentPressure_ >= config_.clogThreshold);

	if (clogged_ && !wasClogged)
		emit clogDetected(currentPressure_);
	else if (!clogged_ && wasClogged)
		emit clogCleared();
}

} // namespace laserapp
