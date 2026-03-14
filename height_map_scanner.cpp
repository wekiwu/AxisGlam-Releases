// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "height_map_scanner.h"
#include "laser_controller.h"

#include <algorithm>

namespace laserapp {

HeightMapScanner::HeightMapScanner(QObject *parent)
	: QObject(parent) {
	settleTimer_.setSingleShot(true);
	connect(&settleTimer_, &QTimer::timeout,
	        this, &HeightMapScanner::onSettleTimeout);
}

// ─── Public API ─────────────────────────────────────────────────────────────

bool HeightMapScanner::startScan(const HeightMapScanConfig &config,
                                 LaserController *controller,
                                 SensorSource *sensor) {
	if (state_ == ScanState::Running) return false;
	if (!controller || !sensor) return false;

	config_ = config;
	config_.cols = std::max(2, config_.cols);
	config_.rows = std::max(2, config_.rows);

	controller_ = controller;
	sensor_ = sensor;

	// Build the height map grid
	map_.setGrid(config_.areaMm, config_.cols, config_.rows);

	totalPoints_ = config_.cols * config_.rows;
	currentLinearIdx_ = 0;

	state_ = ScanState::Running;
	emit scanStateChanged(state_);

	// Connect sensor readings
	connect(sensor_, &SensorSource::readingReady,
	        this, &HeightMapScanner::onSensorReading);

	// Move to first point
	moveToCurrentPoint();
	return true;
}

void HeightMapScanner::pauseScan() {
	if (state_ != ScanState::Running) return;
	state_ = ScanState::Paused;
	settleTimer_.stop();
	emit scanStateChanged(state_);
}

void HeightMapScanner::resumeScan() {
	if (state_ != ScanState::Paused) return;
	state_ = ScanState::Running;
	emit scanStateChanged(state_);
	moveToCurrentPoint();
}

void HeightMapScanner::cancelScan() {
	if (state_ == ScanState::Idle || state_ == ScanState::Completed) return;
	finishScan(false);
}

double HeightMapScanner::progress() const {
	if (totalPoints_ <= 0) return 0.0;
	return double(currentLinearIdx_) / totalPoints_;
}

// ─── Point navigation ──────────────────────────────────────────────────────

void HeightMapScanner::linearToColRow(int linearIdx, int &col, int &row) const {
	// Serpentine: even rows go left-to-right, odd rows go right-to-left
	row = linearIdx / config_.cols;
	const int colInRow = linearIdx % config_.cols;
	col = (row % 2 == 0) ? colInRow : (config_.cols - 1 - colInRow);
}

void HeightMapScanner::moveToCurrentPoint() {
	if (state_ != ScanState::Running) return;

	int col, row;
	linearToColRow(currentLinearIdx_, col, row);

	const double x = map_.gridX(col);
	const double y = map_.gridY(row);

	// Send move command via controller
	const QString cmd = QStringLiteral("G0 X%1 Y%2 F%3")
		.arg(x, 0, 'f', 3)
		.arg(y, 0, 'f', 3)
		.arg(config_.probeFeedMmPerMin, 0, 'f', 0);
	controller_->sendCommand(cmd);

	// Wait for settle time before taking measurement.
	// In a production system we'd wait for the positionUpdated() signal,
	// but settle time provides a reasonable delay for most setups.
	settleTimer_.start(int(config_.settleTimeMs));
}

void HeightMapScanner::onSettleTimeout() {
	if (state_ != ScanState::Running) return;
	startMeasurement();
}

void HeightMapScanner::startMeasurement() {
	readingAccum_.clear();
	readingsRemaining_ = std::max(1, config_.averagingCount);

	// Request first reading
	sensor_->requestSingleReading();
}

void HeightMapScanner::onSensorReading(const SensorReading &reading) {
	if (state_ != ScanState::Running) return;
	if (readingsRemaining_ <= 0) return;

	if (reading.valid)
		readingAccum_.append(reading.distanceMm);

	--readingsRemaining_;

	if (readingsRemaining_ > 0) {
		// Request next averaged reading after a short delay
		QTimer::singleShot(config_.averagingIntervalMs, this, [this]() {
			if (state_ == ScanState::Running)
				sensor_->requestSingleReading();
		});
	} else {
		finalizeMeasurement();
	}
}

void HeightMapScanner::finalizeMeasurement() {
	int col, row;
	linearToColRow(currentLinearIdx_, col, row);

	if (!readingAccum_.isEmpty()) {
		// Average the valid readings
		double sum = 0;
		for (double v : readingAccum_) sum += v;
		const double avg = sum / readingAccum_.size();

		map_.setPoint(col, row, avg, true);
		emit pointMeasured(col, row, avg);
	} else {
		// No valid readings for this point
		map_.setPoint(col, row, 0, false);
		emit pointMeasured(col, row, 0);
	}

	emit scanProgress(currentLinearIdx_ + 1, totalPoints_);

	advanceToNextPoint();
}

void HeightMapScanner::advanceToNextPoint() {
	++currentLinearIdx_;

	if (currentLinearIdx_ >= totalPoints_) {
		finishScan(true);
		return;
	}

	moveToCurrentPoint();
}

void HeightMapScanner::finishScan(bool success) {
	settleTimer_.stop();

	if (sensor_)
		disconnect(sensor_, &SensorSource::readingReady,
		           this, &HeightMapScanner::onSensorReading);

	if (success) {
		state_ = ScanState::Completed;
		emit scanStateChanged(state_);
		emit scanCompleted(map_);
	} else {
		state_ = ScanState::Idle;
		emit scanStateChanged(state_);
	}

	controller_ = nullptr;
	sensor_ = nullptr;
}

} // namespace laserapp
