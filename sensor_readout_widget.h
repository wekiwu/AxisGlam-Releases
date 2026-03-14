// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include "sensor_source.h"

#include <QWidget>

class QLabel;
class QProgressBar;

/// Compact widget showing live distance readings from a sensor.
/// Displays current distance (mm), signal quality, and min/max range.
class SensorReadoutWidget : public QWidget {
	Q_OBJECT
public:
	explicit SensorReadoutWidget(QWidget *parent = nullptr);

	/// Update with a new sensor reading.
	void setReading(const laserapp::SensorReading &reading);

	/// Reset min/max tracking.
	void resetMinMax();

private:
	QLabel *distanceLabel_ = nullptr;
	QLabel *minMaxLabel_ = nullptr;
	QProgressBar *signalBar_ = nullptr;

	double minMm_ = 1e9;
	double maxMm_ = -1e9;
};
