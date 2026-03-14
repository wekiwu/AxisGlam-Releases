// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "ruler_scale_overlay.h"
#include "mainwindow.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QFont>
#include <QPainterPath>

static constexpr double kMmPerInch = 25.4;

RulerScaleOverlay::RulerScaleOverlay(GeneratorOverlayHost *host,
									  QWidget *canvasContainer,
									  QWidget *parent)
	: GeneratorOverlay(host, canvasContainer, parent) {}

void RulerScaleOverlay::buildForm(QFormLayout *form) {
	lengthSpin_ = new QDoubleSpinBox(this);
	lengthSpin_->setRange(50.0, 1000.0);
	lengthSpin_->setDecimals(1);
	lengthSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Length:"), lengthSpin_);

	widthSpin_ = new QDoubleSpinBox(this);
	widthSpin_->setRange(10.0, 60.0);
	widthSpin_->setDecimals(1);
	widthSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Width:"), widthSpin_);

	unitsCombo_ = new QComboBox(this);
	unitsCombo_->addItem(QStringLiteral("Millimeters"));
	unitsCombo_->addItem(QStringLiteral("Inches"));
	unitsCombo_->addItem(QStringLiteral("Both"));
	form->addRow(QStringLiteral("Units:"), unitsCombo_);

	tickStyleCombo_ = new QComboBox(this);
	tickStyleCombo_->addItem(QStringLiteral("Full"));
	tickStyleCombo_->addItem(QStringLiteral("Half only"));
	tickStyleCombo_->addItem(QStringLiteral("Major only"));
	form->addRow(QStringLiteral("Tick style:"), tickStyleCombo_);

	mountingHoleCheck_ = new QCheckBox(QStringLiteral("Add mounting holes"), this);
	form->addRow(QString(), mountingHoleCheck_);

	holeDiaSpin_ = new QDoubleSpinBox(this);
	holeDiaSpin_->setRange(2.0, 10.0);
	holeDiaSpin_->setDecimals(1);
	holeDiaSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Hole diameter:"), holeDiaSpin_);

	showNumbersCheck_ = new QCheckBox(QStringLiteral("Show numbers"), this);
	form->addRow(QString(), showNumbersCheck_);

	connect(lengthSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(widthSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(unitsCombo_, qOverload<int>(&QComboBox::currentIndexChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(tickStyleCombo_, qOverload<int>(&QComboBox::currentIndexChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(mountingHoleCheck_, &QCheckBox::toggled,
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(holeDiaSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(showNumbersCheck_, &QCheckBox::toggled,
			this, &GeneratorOverlay::schedulePreviewUpdate);
}

void RulerScaleOverlay::loadSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	lengthSpin_->setValue(s.value(kb + QStringLiteral("lengthMm"), 200.0).toDouble());
	widthSpin_->setValue(s.value(kb + QStringLiteral("widthMm"), 25.0).toDouble());
	unitsCombo_->setCurrentIndex(std::clamp(s.value(kb + QStringLiteral("units"), 0).toInt(), 0, 2));
	tickStyleCombo_->setCurrentIndex(std::clamp(s.value(kb + QStringLiteral("tickStyle"), 0).toInt(), 0, 2));
	mountingHoleCheck_->setChecked(s.value(kb + QStringLiteral("mountingHoles"), false).toBool());
	holeDiaSpin_->setValue(s.value(kb + QStringLiteral("holeDiaMm"), 4.0).toDouble());
	showNumbersCheck_->setChecked(s.value(kb + QStringLiteral("showNumbers"), true).toBool());
}

void RulerScaleOverlay::saveSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	s.setValue(kb + QStringLiteral("lengthMm"), lengthSpin_->value());
	s.setValue(kb + QStringLiteral("widthMm"), widthSpin_->value());
	s.setValue(kb + QStringLiteral("units"), unitsCombo_->currentIndex());
	s.setValue(kb + QStringLiteral("tickStyle"), tickStyleCombo_->currentIndex());
	s.setValue(kb + QStringLiteral("mountingHoles"), mountingHoleCheck_->isChecked());
	s.setValue(kb + QStringLiteral("holeDiaMm"), holeDiaSpin_->value());
	s.setValue(kb + QStringLiteral("showNumbers"), showNumbersCheck_->isChecked());
}

// ---------- Tick generation helpers ----------

/// Add mm-scale ticks along the bottom edge (ticks grow upward from y = width).
static void addMmTicks(QPainterPath &ticks, QPainterPath &numbers,
					   double length, double width, int tickStyle, bool showNumbers)
{
	const double smallH  = width * 0.12;
	const double mediumH = width * 0.22;
	const double largeH  = width * 0.35;
	const double bottom  = width;

	const QFont font(QStringLiteral("Arial"), 2);

	const int mmCount = static_cast<int>(length);
	for (int i = 0; i <= mmCount; ++i) {
		const double x = static_cast<double>(i);
		if (x > length) break;

		double h = 0.0;
		if (i % 10 == 0) {
			h = largeH;
		} else if (i % 5 == 0) {
			if (tickStyle >= 2) continue;        // "Major only" skips 5mm
			h = mediumH;
		} else {
			if (tickStyle >= 1) continue;        // "Half only" / "Major only" skip 1mm
			h = smallH;
		}

		ticks.moveTo(x, bottom);
		ticks.lineTo(x, bottom - h);

		if (showNumbers && i % 10 == 0) {
			numbers.addText(x + 0.3, bottom - largeH - 0.5, font, QString::number(i));
		}
	}
}

/// Add inch-scale ticks along an edge.  When fromTop is false ticks grow
/// upward from the bottom edge; when true they grow downward from the top.
static void addInchTicks(QPainterPath &ticks, QPainterPath &numbers,
						 double length, double width, int tickStyle, bool showNumbers,
						 bool fromTop)
{
	const double tinyH   = width * 0.08;
	const double smallH  = width * 0.12;
	const double mediumH = width * 0.18;
	const double largeH  = width * 0.30;

	const double lengthInches = length / kMmPerInch;
	// Work in 1/8" increments
	const int eighths = static_cast<int>(lengthInches * 8.0);

	const QFont font(QStringLiteral("Arial"), 2);

	for (int i = 0; i <= eighths; ++i) {
		const double x = (static_cast<double>(i) / 8.0) * kMmPerInch;
		if (x > length) break;

		double h = 0.0;
		if (i % 8 == 0) {
			h = largeH; // every 1"
		} else if (i % 4 == 0) {
			if (tickStyle >= 2) continue;        // "Major only"
			h = mediumH; // every 1/2"
		} else if (i % 2 == 0) {
			if (tickStyle >= 1) continue;        // "Half only" / "Major only"
			h = smallH; // every 1/4"
		} else {
			if (tickStyle >= 1) continue;        // "Half only" / "Major only"
			h = tinyH; // every 1/8"
		}

		if (fromTop) {
			ticks.moveTo(x, 0.0);
			ticks.lineTo(x, h);
		} else {
			ticks.moveTo(x, width);
			ticks.lineTo(x, width - h);
		}

		if (showNumbers && (i % 8 == 0)) {
			const int inchNum = i / 8;
			if (fromTop) {
				numbers.addText(x + 0.3, largeH + 2.5, font, QString::number(inchNum));
			} else {
				numbers.addText(x + 0.3, width - largeH - 0.5, font, QString::number(inchNum));
			}
		}
	}
}

QVector<QPainterPath> RulerScaleOverlay::generatePreviewPaths() {
	const double length   = lengthSpin_->value();
	const double width    = widthSpin_->value();
	const int    units    = unitsCombo_->currentIndex();    // 0=mm, 1=in, 2=both
	const int    tickStyle = tickStyleCombo_->currentIndex(); // 0=Full, 1=Half only, 2=Major only
	const bool   holes    = mountingHoleCheck_->isChecked();
	const double holeDia  = holeDiaSpin_->value();
	const bool   showNums = showNumbersCheck_->isChecked();

	// 1. Body rectangle
	QPainterPath body;
	body.addRect(0.0, 0.0, length, width);

	// 2. Tick marks + number labels
	QPainterPath ticks;
	QPainterPath numbers;

	if (units == 0) {
		// Millimeters only -- ticks along the bottom edge
		addMmTicks(ticks, numbers, length, width, tickStyle, showNums);
	} else if (units == 1) {
		// Inches only -- ticks along the bottom edge
		addInchTicks(ticks, numbers, length, width, tickStyle, showNums, /*fromTop=*/false);
	} else {
		// Both: mm on bottom edge, inches on top edge
		addMmTicks(ticks, numbers, length, width, tickStyle, showNums);
		addInchTicks(ticks, numbers, length, width, tickStyle, showNums, /*fromTop=*/true);
	}

	// 3. Mounting holes
	QPainterPath holePaths;
	if (holes) {
		const double r = holeDia / 2.0;
		const double cx1 = holeDia;
		const double cx2 = length - holeDia;
		const double cy  = width / 2.0;
		holePaths.addEllipse(QPointF(cx1, cy), r, r);
		holePaths.addEllipse(QPointF(cx2, cy), r, r);
	}

	// Combine everything for the preview
	QPainterPath combined;
	combined.addPath(body);
	combined.addPath(ticks);
	combined.addPath(numbers);
	combined.addPath(holePaths);

	if (combined.isEmpty()) return {};
	return {centerInWorkArea(combined)};
}

void RulerScaleOverlay::commitToCanvas() {
	auto *h = host();
	if (!h->hasStructuredDoc()) return;

	const double length   = lengthSpin_->value();
	const double width    = widthSpin_->value();
	const int    units    = unitsCombo_->currentIndex();
	const int    tickStyle = tickStyleCombo_->currentIndex();
	const bool   holes    = mountingHoleCheck_->isChecked();
	const double holeDia  = holeDiaSpin_->value();
	const bool   showNums = showNumbersCheck_->isChecked();

	// Build cut path: body outline + mounting holes
	QPainterPath cutPath;
	cutPath.addRect(0.0, 0.0, length, width);
	if (holes) {
		const double r   = holeDia / 2.0;
		const double cx1 = holeDia;
		const double cx2 = length - holeDia;
		const double cy  = width / 2.0;
		cutPath.addEllipse(QPointF(cx1, cy), r, r);
		cutPath.addEllipse(QPointF(cx2, cy), r, r);
	}

	// Build engrave path: tick marks + number labels
	QPainterPath engravePath;
	QPainterPath numbers;

	if (units == 0) {
		addMmTicks(engravePath, numbers, length, width, tickStyle, showNums);
	} else if (units == 1) {
		addInchTicks(engravePath, numbers, length, width, tickStyle, showNums, /*fromTop=*/false);
	} else {
		addMmTicks(engravePath, numbers, length, width, tickStyle, showNums);
		addInchTicks(engravePath, numbers, length, width, tickStyle, showNums, /*fromTop=*/true);
	}
	engravePath.addPath(numbers);

	// Center in work area
	QPainterPath allPaths;
	allPaths.addPath(cutPath);
	allPaths.addPath(engravePath);
	const QRectF wa = h->hostWorkAreaRect();
	const QRectF b  = allPaths.boundingRect();
	const QPointF delta(wa.center().x() - b.center().x(),
						wa.center().y() - b.center().y());

	laserapp::SvgDocument before = h->currentDocument();
	laserapp::SvgDocument after  = h->makeGeneratorBaseDoc();
	auto layers = h->ensureGenLayers(after, 2, QStringLiteral("Ruler"));

	QVector<int> newIndices;

	// Layer 0 = cut (body outline + holes)
	{
		laserapp::SvgShape s;
		s.type       = laserapp::SvgShapeType::Path;
		s.layerIndex = layers[0];
		s.path       = cutPath;
		s.translate  = delta;
		s.style.stroke     = after.layers[layers[0]].color;
		s.style.strokeWidth = 1.0;
		s.style.fillNone   = true;
		s.outputEnabled    = true;
		newIndices.push_back(after.shapes.size());
		after.shapes.push_back(std::move(s));
	}

	// Layer 1 = engrave (tick marks + numbers)
	if (!engravePath.isEmpty()) {
		laserapp::SvgShape s;
		s.type       = laserapp::SvgShapeType::Path;
		s.layerIndex = layers[1];
		s.path       = engravePath;
		s.translate  = delta;
		s.style.stroke     = after.layers[layers[1]].color;
		s.style.strokeWidth = 1.0;
		s.style.fillNone   = true;
		s.outputEnabled    = true;
		newIndices.push_back(after.shapes.size());
		after.shapes.push_back(std::move(s));
	}

	h->pushGeneratorCommand(QStringLiteral("Generate Ruler"), before, after, newIndices);
	h->showStatusMessage(QStringLiteral("Ruler created: %1 mm \u00d7 %2 mm (%3)")
		.arg(length, 0, 'f', 1)
		.arg(width, 0, 'f', 1)
		.arg(unitsCombo_->currentText()), 3000);
}
