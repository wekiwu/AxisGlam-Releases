// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "living_hinge_overlay.h"
#include "mainwindow.h"
#include "living_hinge.h"

#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QLabel>

LivingHingeOverlay::LivingHingeOverlay(GeneratorOverlayHost *host,
										QWidget *canvasContainer,
										QWidget *parent)
	: GeneratorOverlay(host, canvasContainer, parent) {}

void LivingHingeOverlay::buildForm(QFormLayout *form) {
	auto *note = new QLabel(QStringLiteral(
		"Create a living hinge \u2014 a cut pattern that makes rigid\n"
		"materials (wood, acrylic) bendable."), this);
	note->setWordWrap(true);
	note->setStyleSheet(QStringLiteral("color: rgba(255,255,255,0.6); font-size: 10px;"));
	form->addRow(note);

	patternCombo_ = new QComboBox(this);
	patternCombo_->addItem(QStringLiteral("Straight (parallel slits)"), 0);
	patternCombo_->addItem(QStringLiteral("Lattice (X pattern)"), 1);
	patternCombo_->addItem(QStringLiteral("Wavy (sinusoidal)"), 2);
	patternCombo_->addItem(QStringLiteral("Honeycomb (hex cells)"), 3);
	patternCombo_->addItem(QStringLiteral("Diamond"), 4);
	patternCombo_->addItem(QStringLiteral("Cross (+)"), 5);
	form->addRow(QStringLiteral("Pattern:"), patternCombo_);

	widthSpin_ = new QDoubleSpinBox(this);
	widthSpin_->setRange(5.0, 1000.0);
	widthSpin_->setDecimals(1);
	widthSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Width:"), widthSpin_);

	heightSpin_ = new QDoubleSpinBox(this);
	heightSpin_->setRange(5.0, 1000.0);
	heightSpin_->setDecimals(1);
	heightSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Height:"), heightSpin_);

	cellWSpin_ = new QDoubleSpinBox(this);
	cellWSpin_->setRange(0.5, 50.0);
	cellWSpin_->setDecimals(1);
	cellWSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Cell width:"), cellWSpin_);

	cellHSpin_ = new QDoubleSpinBox(this);
	cellHSpin_->setRange(0.5, 50.0);
	cellHSpin_->setDecimals(1);
	cellHSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Cell height:"), cellHSpin_);

	cutLenSpin_ = new QDoubleSpinBox(this);
	cutLenSpin_->setRange(0.5, 50.0);
	cutLenSpin_->setDecimals(1);
	cutLenSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Cut length:"), cutLenSpin_);

	cutGapSpin_ = new QDoubleSpinBox(this);
	cutGapSpin_->setRange(0.1, 20.0);
	cutGapSpin_->setDecimals(1);
	cutGapSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Cut gap:"), cutGapSpin_);

	connect(patternCombo_, qOverload<int>(&QComboBox::currentIndexChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(widthSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(heightSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(cellWSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(cellHSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(cutLenSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(cutGapSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
}

void LivingHingeOverlay::loadSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	patternCombo_->setCurrentIndex(std::clamp(s.value(kb + QStringLiteral("pattern"), 0).toInt(), 0, 5));
	widthSpin_->setValue(s.value(kb + QStringLiteral("width"), 100.0).toDouble());
	heightSpin_->setValue(s.value(kb + QStringLiteral("height"), 30.0).toDouble());
	cellWSpin_->setValue(s.value(kb + QStringLiteral("cellW"), 4.0).toDouble());
	cellHSpin_->setValue(s.value(kb + QStringLiteral("cellH"), 4.0).toDouble());
	cutLenSpin_->setValue(s.value(kb + QStringLiteral("cutLen"), 3.0).toDouble());
	cutGapSpin_->setValue(s.value(kb + QStringLiteral("cutGap"), 1.0).toDouble());
}

void LivingHingeOverlay::saveSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	s.setValue(kb + QStringLiteral("pattern"), patternCombo_->currentIndex());
	s.setValue(kb + QStringLiteral("width"), widthSpin_->value());
	s.setValue(kb + QStringLiteral("height"), heightSpin_->value());
	s.setValue(kb + QStringLiteral("cellW"), cellWSpin_->value());
	s.setValue(kb + QStringLiteral("cellH"), cellHSpin_->value());
	s.setValue(kb + QStringLiteral("cutLen"), cutLenSpin_->value());
	s.setValue(kb + QStringLiteral("cutGap"), cutGapSpin_->value());
}

QVector<QPainterPath> LivingHingeOverlay::generatePreviewPaths() {
	laserapp::LivingHingeParams params;
	params.pattern = static_cast<laserapp::LivingHingePattern>(patternCombo_->currentIndex());
	params.width = widthSpin_->value();
	params.height = heightSpin_->value();
	params.cellWidth = cellWSpin_->value();
	params.cellHeight = cellHSpin_->value();
	params.cutLength = cutLenSpin_->value();
	params.cutGap = cutGapSpin_->value();

	QPainterPath hingePath = laserapp::generateLivingHinge(params);
	if (hingePath.isEmpty()) return {};

	return {centerInWorkArea(hingePath)};
}

void LivingHingeOverlay::commitToCanvas() {
	auto *h = host();
	if (!h->hasStructuredDoc()) return;

	laserapp::LivingHingeParams params;
	params.pattern = static_cast<laserapp::LivingHingePattern>(patternCombo_->currentIndex());
	params.width = widthSpin_->value();
	params.height = heightSpin_->value();
	params.cellWidth = cellWSpin_->value();
	params.cellHeight = cellHSpin_->value();
	params.cutLength = cutLenSpin_->value();
	params.cutGap = cutGapSpin_->value();

	QPainterPath hingePath = laserapp::generateLivingHinge(params);
	if (hingePath.isEmpty()) {
		h->showStatusMessage(QStringLiteral("Living hinge pattern produced no paths."), 3000);
		return;
	}

	laserapp::SvgDocument before = h->currentDocument();
	laserapp::SvgDocument after = h->makeGeneratorBaseDoc();
	const QVector<int> layers = h->ensureGenLayers(after, 1, QStringLiteral("Hinge"));
	const int layerIdx = layers.first();

	const QRectF wa = h->hostWorkAreaRect();
	const QRectF hb = hingePath.boundingRect();
	const QPointF delta(wa.center().x() - hb.center().x(), wa.center().y() - hb.center().y());

	laserapp::SvgShape s;
	s.type = laserapp::SvgShapeType::Path;
	s.layerIndex = layerIdx;
	s.path = hingePath;
	s.translate = delta;
	s.style.stroke = after.layers[layerIdx].color;
	s.style.fillNone = true;
	QVector<int> newIndices;
	newIndices.push_back(after.shapes.size());
	after.shapes.push_back(std::move(s));

	h->pushGeneratorCommand(QStringLiteral("Generate Living Hinge"), before, after, newIndices);
	h->showStatusMessage(QStringLiteral("Generated %1 living hinge pattern (%2\u00d7%3 mm).")
		.arg(patternCombo_->currentText())
		.arg(widthSpin_->value())
		.arg(heightSpin_->value()), 4000);
}
