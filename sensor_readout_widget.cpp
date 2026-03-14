// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "sensor_readout_widget.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QProgressBar>

SensorReadoutWidget::SensorReadoutWidget(QWidget *parent)
	: QWidget(parent)
{
	auto *layout = new QHBoxLayout(this);
	layout->setContentsMargins(4, 2, 4, 2);
	layout->setSpacing(6);

	distanceLabel_ = new QLabel(QStringLiteral("--- mm"), this);
	distanceLabel_->setStyleSheet(
		QStringLiteral("QLabel { color: #fff; font-weight: bold; font-size: 12px; }"));
	layout->addWidget(distanceLabel_);

	signalBar_ = new QProgressBar(this);
	signalBar_->setRange(0, 100);
	signalBar_->setValue(0);
	signalBar_->setMaximumWidth(50);
	signalBar_->setMaximumHeight(12);
	signalBar_->setTextVisible(false);
	layout->addWidget(signalBar_);

	minMaxLabel_ = new QLabel(QStringLiteral("min/max: ---"), this);
	minMaxLabel_->setStyleSheet(
		QStringLiteral("QLabel { color: #aaa; font-size: 9px; }"));
	layout->addWidget(minMaxLabel_);
}

void SensorReadoutWidget::setReading(const laserapp::SensorReading &reading) {
	if (reading.valid) {
		distanceLabel_->setText(QString::number(reading.distanceMm, 'f', 1)
							   + QStringLiteral(" mm"));
		if (reading.distanceMm < minMm_) minMm_ = reading.distanceMm;
		if (reading.distanceMm > maxMm_) maxMm_ = reading.distanceMm;
		minMaxLabel_->setText(
			QStringLiteral("min/max: %1 / %2")
			.arg(minMm_, 0, 'f', 1)
			.arg(maxMm_, 0, 'f', 1));
	} else {
		distanceLabel_->setText(QStringLiteral("--- mm"));
	}

	const int sig = qBound(0, static_cast<int>(reading.signalStrength * 100), 100);
	signalBar_->setValue(sig);
}

void SensorReadoutWidget::resetMinMax() {
	minMm_ = 1e9;
	maxMm_ = -1e9;
	minMaxLabel_->setText(QStringLiteral("min/max: ---"));
}
