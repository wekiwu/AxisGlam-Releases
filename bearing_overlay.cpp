// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "bearing_overlay.h"
#include "mainwindow.h"
#include "gear_accessories.h"

#include <QComboBox>
#include <QCheckBox>
#include <QDoubleSpinBox>
#include <QSpinBox>
#include <QFormLayout>

BearingOverlay::BearingOverlay(GeneratorOverlayHost *host,
							   QWidget *canvasContainer,
							   QWidget *parent)
	: GeneratorOverlay(host, canvasContainer, parent) {}

void BearingOverlay::buildForm(QFormLayout *form) {
	typeCombo_ = new QComboBox(this);
	typeCombo_->addItem(QStringLiteral("Plain (bushing)"));
	typeCombo_->addItem(QStringLiteral("Ball bearing"));
	typeCombo_->addItem(QStringLiteral("Needle bearing"));
	typeCombo_->addItem(QStringLiteral("Thrust bearing"));
	form->addRow(QStringLiteral("Type:"), typeCombo_);

	boreSpin_ = new QDoubleSpinBox(this);
	boreSpin_->setRange(0.5, 200.0);
	boreSpin_->setDecimals(2);
	boreSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Bore (ID):"), boreSpin_);

	outerSpin_ = new QDoubleSpinBox(this);
	outerSpin_->setRange(1.0, 500.0);
	outerSpin_->setDecimals(2);
	outerSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Outer (OD):"), outerSpin_);

	ballsSpin_ = new QSpinBox(this);
	ballsSpin_->setRange(3, 30);
	form->addRow(QStringLiteral("Ball count:"), ballsSpin_);

	centerCheck_ = new QCheckBox(QStringLiteral("Add center mark"), this);
	form->addRow(QString(), centerCheck_);

	connect(typeCombo_, qOverload<int>(&QComboBox::currentIndexChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(boreSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(outerSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(ballsSpin_, qOverload<int>(&QSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(centerCheck_, &QCheckBox::toggled,
			this, &GeneratorOverlay::schedulePreviewUpdate);
}

void BearingOverlay::loadSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	typeCombo_->setCurrentIndex(std::clamp(s.value(kb + QStringLiteral("type"), 1).toInt(), 0, 3));
	boreSpin_->setValue(s.value(kb + QStringLiteral("bore"), 8.0).toDouble());
	outerSpin_->setValue(s.value(kb + QStringLiteral("outer"), 22.0).toDouble());
	ballsSpin_->setValue(std::clamp(s.value(kb + QStringLiteral("balls"), 8).toInt(), 3, 30));
	centerCheck_->setChecked(s.value(kb + QStringLiteral("centerMark"), true).toBool());
}

void BearingOverlay::saveSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	s.setValue(kb + QStringLiteral("type"), typeCombo_->currentIndex());
	s.setValue(kb + QStringLiteral("bore"), boreSpin_->value());
	s.setValue(kb + QStringLiteral("outer"), outerSpin_->value());
	s.setValue(kb + QStringLiteral("balls"), ballsSpin_->value());
	s.setValue(kb + QStringLiteral("centerMark"), centerCheck_->isChecked());
}

QVector<QPainterPath> BearingOverlay::generatePreviewPaths() {
	geargen::BearingParams bp;
	bp.type = static_cast<geargen::BearingType>(typeCombo_->currentIndex());
	bp.boreDiameter = boreSpin_->value();
	bp.outerDiameter = outerSpin_->value();
	bp.numBalls = ballsSpin_->value();
	bp.addCenterMark = centerCheck_->isChecked();

	auto result = geargen::generateBearing(bp);

	QPainterPath combined;
	combined.addPath(result.cutPath);
	combined.addPath(result.engravePath);
	if (combined.isEmpty()) return {};

	return {centerInWorkArea(combined)};
}

void BearingOverlay::commitToCanvas() {
	auto *h = host();
	if (!h->hasStructuredDoc()) return;

	geargen::BearingParams bp;
	bp.type = static_cast<geargen::BearingType>(typeCombo_->currentIndex());
	bp.boreDiameter = boreSpin_->value();
	bp.outerDiameter = outerSpin_->value();
	bp.numBalls = ballsSpin_->value();
	bp.addCenterMark = centerCheck_->isChecked();

	auto result = geargen::generateBearing(bp);

	laserapp::SvgDocument before = h->currentDocument();
	laserapp::SvgDocument after = h->makeGeneratorBaseDoc();
	auto layers = h->ensureGenLayers(after, 2, QStringLiteral("Bearing"));
	const QRectF wa = h->hostWorkAreaRect();
	QPointF delta(wa.center());
	QVector<int> newIndices;

	// Cut layer
	{
		laserapp::SvgShape s;
		s.type = laserapp::SvgShapeType::Path;
		s.layerIndex = layers[0];
		s.path = result.cutPath;
		s.translate = delta;
		s.style.stroke = after.layers[layers[0]].color;
		s.style.fillNone = true;
		newIndices.push_back(after.shapes.size());
		after.shapes.push_back(std::move(s));
	}
	// Engrave layer
	if (!result.engravePath.isEmpty()) {
		laserapp::SvgShape s;
		s.type = laserapp::SvgShapeType::Path;
		s.layerIndex = layers[1];
		s.path = result.engravePath;
		s.translate = delta;
		s.style.stroke = after.layers[layers[1]].color;
		s.style.fillNone = true;
		newIndices.push_back(after.shapes.size());
		after.shapes.push_back(std::move(s));
	}

	h->pushGeneratorCommand(QStringLiteral("Generate Bearing"), before, after, newIndices);
	h->showStatusMessage(QStringLiteral("Generated %1 bearing (ID %2, OD %3 mm).")
		.arg(typeCombo_->currentText())
		.arg(boreSpin_->value())
		.arg(outerSpin_->value()), 4000);
}
