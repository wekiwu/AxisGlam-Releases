// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "height_map_compartment.h"
#include "height_map.h"
#include "height_map_scanner.h"
#include "height_map_overlay.h"
#include "sensor_manager.h"
#include "sensor_readout_widget.h"
#include "bed_level_indicator.h"
#include "svg_view.h"

#include <QCheckBox>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QProgressBar>
#include <QPushButton>
#include <QSlider>
#include <QSpinBox>

// ─── Construction ────────────────────────────────────────────────────────────

HeightMapCompartment::HeightMapCompartment(QWidget *parent)
	: CanvasCompartment(parent)
{
	createContent();
	setCompartmentStyle("HEIGHT MAP", QColor(0, 180, 220), 280, 700);
}

void HeightMapCompartment::setContext(laserapp::HeightMapScanner *scanner,
                                      laserapp::SensorManager *sensorMgr,
                                      SvgView *view,
                                      laserapp::HeightMap *map) {
	scanner_ = scanner;
	sensorMgr_ = sensorMgr;
	view_ = view;
	map_ = map;

	if (scanner_) {
		connect(scanner_, &laserapp::HeightMapScanner::scanProgress,
		        this, &HeightMapCompartment::onScanProgress);
		connect(scanner_, &laserapp::HeightMapScanner::scanCompleted,
		        this, [this](const laserapp::HeightMap &) { onScanFinished(); });
		connect(scanner_, &laserapp::HeightMapScanner::scanError,
		        this, [this](const QString &) { onScanFinished(); });
	}

	// Forward primary sensor readings to the readout widget
	if (sensorMgr_ && sensorReadout_) {
		connect(sensorMgr_, &laserapp::SensorManager::readingReady,
		        this, [this](const QString &id, const laserapp::SensorReading &r) {
			if (id == sensorMgr_->primarySensorId())
				sensorReadout_->setReading(r);
		});
	}

	updateStats();
}

void HeightMapCompartment::setOverlayItem(HeightMapOverlayItem *item) {
	overlayItem_ = item;
}

// ─── Content creation ────────────────────────────────────────────────────────

void HeightMapCompartment::createContent() {
	auto *layout = contentLayout();
	layout->setSpacing(6);

	createScanConfigSection();
	createScanControlSection();
	createVisualizationSection();
	createStatsSection();
	createFileSection();

	layout->addStretch();
}

// ── Scan configuration ──

void HeightMapCompartment::createScanConfigSection() {
	auto *group = new QGroupBox("Scan Config", getContentWidget());
	group->setStyleSheet(
		"QGroupBox { color: #8b949e; font-size: 10px; font-weight: 600; "
		"border: 1px solid rgba(100,110,120,0.3); border-radius: 4px; "
		"margin-top: 10px; padding-top: 14px; } "
		"QGroupBox::title { subcontrol-origin: margin; left: 8px; padding: 0 4px; }");

	auto *form = new QFormLayout(group);
	form->setContentsMargins(6, 4, 6, 4);
	form->setSpacing(3);

	const QString spinStyle =
		"QDoubleSpinBox, QSpinBox { background: rgba(20,24,32,180); color: #c9d1d9; "
		"border: 1px solid rgba(100,110,120,0.3); border-radius: 3px; padding: 1px 4px; "
		"font-size: 10px; } "
		"QDoubleSpinBox::up-button, QDoubleSpinBox::down-button, "
		"QSpinBox::up-button, QSpinBox::down-button { width: 12px; }";

	auto makeDSpin = [&](double min, double max, double val, int dec, const QString &suf) {
		auto *s = new QDoubleSpinBox(group);
		s->setRange(min, max);
		s->setValue(val);
		s->setDecimals(dec);
		s->setSuffix(suf);
		s->setStyleSheet(spinStyle);
		s->setFixedHeight(22);
		return s;
	};
	auto makeISpin = [&](int min, int max, int val) {
		auto *s = new QSpinBox(group);
		s->setRange(min, max);
		s->setValue(val);
		s->setStyleSheet(spinStyle);
		s->setFixedHeight(22);
		return s;
	};

	const QString labelStyle =
		"QLabel { color: rgba(180,190,200,0.7); font-size: 10px; background: transparent; border: none; }";

	auto makeLabel = [&](const QString &text) {
		auto *l = new QLabel(text, group);
		l->setStyleSheet(labelStyle);
		return l;
	};

	// Area origin
	auto *originRow = new QHBoxLayout;
	originRow->setSpacing(4);
	areaXSpin_ = makeDSpin(0, 2000, 0, 1, " mm");
	areaYSpin_ = makeDSpin(0, 2000, 0, 1, " mm");
	originRow->addWidget(areaXSpin_);
	originRow->addWidget(areaYSpin_);
	form->addRow(makeLabel("Origin X,Y"), originRow);

	// Area size
	auto *sizeRow = new QHBoxLayout;
	sizeRow->setSpacing(4);
	areaWSpin_ = makeDSpin(10, 2000, 200, 1, " mm");
	areaHSpin_ = makeDSpin(10, 2000, 200, 1, " mm");
	sizeRow->addWidget(areaWSpin_);
	sizeRow->addWidget(areaHSpin_);
	form->addRow(makeLabel("Size W,H"), sizeRow);

	// Grid density
	auto *gridRow = new QHBoxLayout;
	gridRow->setSpacing(4);
	colsSpin_ = makeISpin(2, 50, 5);
	rowsSpin_ = makeISpin(2, 50, 5);
	gridRow->addWidget(colsSpin_);
	gridRow->addWidget(rowsSpin_);
	form->addRow(makeLabel("Grid C,R"), gridRow);

	feedSpin_ = makeDSpin(100, 10000, 1000, 0, " mm/min");
	form->addRow(makeLabel("Feed"), feedSpin_);

	safeZSpin_ = makeDSpin(1, 100, 10, 1, " mm");
	form->addRow(makeLabel("Safe Z"), safeZSpin_);

	settleSpin_ = makeDSpin(50, 5000, 200, 0, " ms");
	form->addRow(makeLabel("Settle"), settleSpin_);

	avgCountSpin_ = makeISpin(1, 20, 3);
	form->addRow(makeLabel("Average"), avgCountSpin_);

	contentLayout()->addWidget(group);
}

// ── Scan control ──

void HeightMapCompartment::createScanControlSection() {
	auto *group = new QGroupBox("Scan Control", getContentWidget());
	group->setStyleSheet(
		"QGroupBox { color: #8b949e; font-size: 10px; font-weight: 600; "
		"border: 1px solid rgba(100,110,120,0.3); border-radius: 4px; "
		"margin-top: 10px; padding-top: 14px; } "
		"QGroupBox::title { subcontrol-origin: margin; left: 8px; padding: 0 4px; }");

	auto *vbox = new QVBoxLayout(group);
	vbox->setContentsMargins(6, 4, 6, 4);
	vbox->setSpacing(4);

	const QString btnStyle =
		"QPushButton { background: rgba(30,35,45,200); color: #c9d1d9; "
		"border: 1px solid rgba(100,110,120,0.4); border-radius: 3px; "
		"padding: 3px 10px; font-size: 10px; } "
		"QPushButton:hover { background: rgba(50,60,75,200); } "
		"QPushButton:disabled { color: rgba(120,130,140,0.4); }";

	auto *btnRow = new QHBoxLayout;
	btnRow->setSpacing(4);

	startBtn_ = new QPushButton("Start Scan", group);
	startBtn_->setStyleSheet(btnStyle);
	connect(startBtn_, &QPushButton::clicked, this, &HeightMapCompartment::onStartScan);
	btnRow->addWidget(startBtn_);

	pauseBtn_ = new QPushButton("Pause", group);
	pauseBtn_->setStyleSheet(btnStyle);
	pauseBtn_->setEnabled(false);
	connect(pauseBtn_, &QPushButton::clicked, this, &HeightMapCompartment::scanPauseToggled);
	btnRow->addWidget(pauseBtn_);

	cancelBtn_ = new QPushButton("Cancel", group);
	cancelBtn_->setStyleSheet(btnStyle);
	cancelBtn_->setEnabled(false);
	connect(cancelBtn_, &QPushButton::clicked, this, &HeightMapCompartment::scanCancelled);
	btnRow->addWidget(cancelBtn_);

	vbox->addLayout(btnRow);

	progressBar_ = new QProgressBar(group);
	progressBar_->setRange(0, 100);
	progressBar_->setValue(0);
	progressBar_->setFixedHeight(14);
	progressBar_->setStyleSheet(
		"QProgressBar { background: rgba(20,24,32,180); border: 1px solid rgba(100,110,120,0.3); "
		"border-radius: 3px; text-align: center; color: #8b949e; font-size: 9px; } "
		"QProgressBar::chunk { background: rgba(0,180,220,0.6); border-radius: 2px; }");
	vbox->addWidget(progressBar_);

	progressLabel_ = new QLabel("Ready", group);
	progressLabel_->setStyleSheet(
		"QLabel { color: rgba(180,190,200,0.6); font-size: 9px; background: transparent; border: none; }");
	progressLabel_->setAlignment(Qt::AlignCenter);
	vbox->addWidget(progressLabel_);

	contentLayout()->addWidget(group);
}

// ── Visualization toggles ──

void HeightMapCompartment::createVisualizationSection() {
	auto *group = new QGroupBox("Visualization", getContentWidget());
	group->setStyleSheet(
		"QGroupBox { color: #8b949e; font-size: 10px; font-weight: 600; "
		"border: 1px solid rgba(100,110,120,0.3); border-radius: 4px; "
		"margin-top: 10px; padding-top: 14px; } "
		"QGroupBox::title { subcontrol-origin: margin; left: 8px; padding: 0 4px; }");

	auto *vbox = new QVBoxLayout(group);
	vbox->setContentsMargins(6, 4, 6, 4);
	vbox->setSpacing(4);

	const QString checkStyle =
		"QCheckBox { color: rgba(180,190,200,0.8); font-size: 10px; spacing: 4px; }";

	heatmapCheck_ = new QCheckBox("Heatmap overlay", group);
	heatmapCheck_->setStyleSheet(checkStyle);
	heatmapCheck_->setChecked(true);
	connect(heatmapCheck_, &QCheckBox::toggled, this, [this](bool on) {
		if (overlayItem_) {
			overlayItem_->setOverlayEnabled(on);
			overlayItem_->update();
		}
	});
	vbox->addWidget(heatmapCheck_);

	contourCheck_ = new QCheckBox("Contour lines", group);
	contourCheck_->setStyleSheet(checkStyle);
	connect(contourCheck_, &QCheckBox::toggled, this, [this](bool on) {
		if (overlayItem_) {
			overlayItem_->setContourInterval(on ? (contourIntervalSpin_ ? contourIntervalSpin_->value() : 0.1) : 0.0);
			overlayItem_->update();
		}
	});
	vbox->addWidget(contourCheck_);

	auto *contourRow = new QHBoxLayout;
	contourRow->setSpacing(4);
	auto *contourLabel = new QLabel("Interval:", group);
	contourLabel->setStyleSheet(
		"QLabel { color: rgba(180,190,200,0.6); font-size: 10px; background: transparent; border: none; }");
	contourIntervalSpin_ = new QDoubleSpinBox(group);
	contourIntervalSpin_->setRange(0.01, 10.0);
	contourIntervalSpin_->setValue(0.1);
	contourIntervalSpin_->setDecimals(2);
	contourIntervalSpin_->setSuffix(" mm");
	contourIntervalSpin_->setFixedHeight(22);
	contourIntervalSpin_->setStyleSheet(
		"QDoubleSpinBox { background: rgba(20,24,32,180); color: #c9d1d9; "
		"border: 1px solid rgba(100,110,120,0.3); border-radius: 3px; padding: 1px 4px; "
		"font-size: 10px; } "
		"QDoubleSpinBox::up-button, QDoubleSpinBox::down-button { width: 12px; }");
	connect(contourIntervalSpin_, QOverload<double>::of(&QDoubleSpinBox::valueChanged),
	        this, [this](double val) {
		if (overlayItem_ && contourCheck_->isChecked()) {
			overlayItem_->setContourInterval(val);
			overlayItem_->update();
		}
	});
	contourRow->addWidget(contourLabel);
	contourRow->addWidget(contourIntervalSpin_);
	vbox->addLayout(contourRow);

	labelsCheck_ = new QCheckBox("Z labels", group);
	labelsCheck_->setStyleSheet(checkStyle);
	connect(labelsCheck_, &QCheckBox::toggled, this, [this](bool on) {
		if (overlayItem_) {
			overlayItem_->setShowLabels(on);
			overlayItem_->update();
		}
	});
	vbox->addWidget(labelsCheck_);

	// Opacity slider
	auto *opacityRow = new QHBoxLayout;
	opacityRow->setSpacing(4);
	auto *opacityLabel = new QLabel("Opacity:", group);
	opacityLabel->setStyleSheet(
		"QLabel { color: rgba(180,190,200,0.6); font-size: 10px; background: transparent; border: none; }");
	opacitySlider_ = new QSlider(Qt::Horizontal, group);
	opacitySlider_->setRange(10, 100);
	opacitySlider_->setValue(40);
	opacitySlider_->setFixedHeight(16);
	connect(opacitySlider_, &QSlider::valueChanged, this, [this](int val) {
		if (overlayItem_) {
			overlayItem_->setOverlayOpacity(val / 100.0);
			overlayItem_->update();
		}
	});
	opacityRow->addWidget(opacityLabel);
	opacityRow->addWidget(opacitySlider_);
	vbox->addLayout(opacityRow);

	contentLayout()->addWidget(group);
}

// ── Statistics ──

void HeightMapCompartment::createStatsSection() {
	auto *group = new QGroupBox("Statistics", getContentWidget());
	group->setStyleSheet(
		"QGroupBox { color: #8b949e; font-size: 10px; font-weight: 600; "
		"border: 1px solid rgba(100,110,120,0.3); border-radius: 4px; "
		"margin-top: 10px; padding-top: 14px; } "
		"QGroupBox::title { subcontrol-origin: margin; left: 8px; padding: 0 4px; }");

	auto *vbox = new QVBoxLayout(group);
	vbox->setContentsMargins(6, 4, 6, 4);
	vbox->setSpacing(3);

	const QString statStyle =
		"QLabel { color: rgba(180,190,200,0.8); font-size: 10px; background: transparent; border: none; }";

	minLabel_ = new QLabel("Min: --", group);
	minLabel_->setStyleSheet(statStyle);
	vbox->addWidget(minLabel_);

	maxLabel_ = new QLabel("Max: --", group);
	maxLabel_->setStyleSheet(statStyle);
	vbox->addWidget(maxLabel_);

	rangeLabel_ = new QLabel("Range: --", group);
	rangeLabel_->setStyleSheet(statStyle);
	vbox->addWidget(rangeLabel_);

	tiltLabel_ = new QLabel("Tilt: --", group);
	tiltLabel_->setStyleSheet(statStyle);
	vbox->addWidget(tiltLabel_);

	coverageLabel_ = new QLabel("Coverage: --", group);
	coverageLabel_->setStyleSheet(statStyle);
	vbox->addWidget(coverageLabel_);

	// Bed level indicator
	levelIndicator_ = new BedLevelIndicator(group);
	levelIndicator_->setFixedSize(80, 96);
	vbox->addWidget(levelIndicator_, 0, Qt::AlignCenter);

	// Sensor readout
	sensorReadout_ = new SensorReadoutWidget(group);
	vbox->addWidget(sensorReadout_);

	contentLayout()->addWidget(group);
}

// ── File save/load ──

void HeightMapCompartment::createFileSection() {
	auto *row = new QHBoxLayout;
	row->setSpacing(6);

	const QString btnStyle =
		"QPushButton { background: rgba(30,35,45,200); color: #c9d1d9; "
		"border: 1px solid rgba(100,110,120,0.4); border-radius: 3px; "
		"padding: 3px 10px; font-size: 10px; } "
		"QPushButton:hover { background: rgba(50,60,75,200); }";

	saveBtn_ = new QPushButton("Save Map...", getContentWidget());
	saveBtn_->setStyleSheet(btnStyle);
	connect(saveBtn_, &QPushButton::clicked, this, &HeightMapCompartment::saveRequested);
	row->addWidget(saveBtn_);

	loadBtn_ = new QPushButton("Load Map...", getContentWidget());
	loadBtn_->setStyleSheet(btnStyle);
	connect(loadBtn_, &QPushButton::clicked, this, &HeightMapCompartment::loadRequested);
	row->addWidget(loadBtn_);

	contentLayout()->addLayout(row);
}

// ─── Slots ───────────────────────────────────────────────────────────────────

void HeightMapCompartment::onStartScan() {
	if (!scanner_) return;

	const QRectF area(areaXSpin_->value(), areaYSpin_->value(),
	                  areaWSpin_->value(), areaHSpin_->value());

	startBtn_->setEnabled(false);
	pauseBtn_->setEnabled(true);
	cancelBtn_->setEnabled(true);
	progressBar_->setValue(0);
	progressLabel_->setText("Scanning...");

	emit scanRequested(area,
	                   colsSpin_->value(), rowsSpin_->value(),
	                   feedSpin_->value(), safeZSpin_->value(),
	                   settleSpin_->value(), avgCountSpin_->value());
}

void HeightMapCompartment::onScanProgress(int done, int total) {
	if (total > 0) {
		progressBar_->setMaximum(total);
		progressBar_->setValue(done);
		progressLabel_->setText(
			QString("%1 / %2 points").arg(done).arg(total));
	}
	updateStats();
}

void HeightMapCompartment::onScanFinished() {
	startBtn_->setEnabled(true);
	pauseBtn_->setEnabled(false);
	cancelBtn_->setEnabled(false);
	progressLabel_->setText("Scan complete");
	updateStats();
}

// ─── Stats update ────────────────────────────────────────────────────────────

void HeightMapCompartment::updateStats() {
	if (!map_ || map_->isEmpty()) {
		minLabel_->setText("Min: --");
		maxLabel_->setText("Max: --");
		rangeLabel_->setText("Range: --");
		tiltLabel_->setText("Tilt: --");
		coverageLabel_->setText("Coverage: --");
		if (levelIndicator_) levelIndicator_->setHeightMap(nullptr);
		return;
	}

	minLabel_->setText(QString("Min: %1 mm").arg(map_->minZ(), 0, 'f', 3));
	maxLabel_->setText(QString("Max: %1 mm").arg(map_->maxZ(), 0, 'f', 3));
	rangeLabel_->setText(QString("Range: %1 mm").arg(map_->rangeZ(), 0, 'f', 3));
	tiltLabel_->setText(QString("Tilt: %1 deg").arg(map_->tiltDeg(), 0, 'f', 2));
	coverageLabel_->setText(QString("Coverage: %1%").arg(map_->coverage() * 100.0, 0, 'f', 0));

	if (levelIndicator_)
		levelIndicator_->setHeightMap(map_);

	// Update overlay item
	if (overlayItem_) {
		overlayItem_->setHeightMap(map_);
		overlayItem_->setAreaRect(map_->areaMm());
		overlayItem_->invalidate();
	}
}
