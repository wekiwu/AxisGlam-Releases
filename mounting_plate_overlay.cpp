// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "mounting_plate_overlay.h"
#include "mainwindow.h"
#include "gear_accessories.h"

#include <QComboBox>
#include <QCheckBox>
#include <QDoubleSpinBox>
#include <QSpinBox>
#include <QFormLayout>

MountingPlateOverlay::MountingPlateOverlay(GeneratorOverlayHost *host,
										   QWidget *canvasContainer,
										   QWidget *parent)
	: GeneratorOverlay(host, canvasContainer, parent) {}

void MountingPlateOverlay::buildForm(QFormLayout *form) {
	shapeCombo_ = new QComboBox(this);
	shapeCombo_->addItem(QStringLiteral("Square"));
	shapeCombo_->addItem(QStringLiteral("Round"));
	shapeCombo_->addItem(QStringLiteral("L-Bracket"));
	shapeCombo_->addItem(QStringLiteral("T-Bracket"));
	form->addRow(QStringLiteral("Shape:"), shapeCombo_);

	widthSpin_ = new QDoubleSpinBox(this);
	widthSpin_->setRange(5.0, 500.0);
	widthSpin_->setDecimals(1);
	widthSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Width:"), widthSpin_);

	heightSpin_ = new QDoubleSpinBox(this);
	heightSpin_->setRange(5.0, 500.0);
	heightSpin_->setDecimals(1);
	heightSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Height:"), heightSpin_);

	boreSpin_ = new QDoubleSpinBox(this);
	boreSpin_->setRange(0.0, 200.0);
	boreSpin_->setDecimals(2);
	boreSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Center bore:"), boreSpin_);

	boltDSpin_ = new QDoubleSpinBox(this);
	boltDSpin_->setRange(0.5, 30.0);
	boltDSpin_->setDecimals(2);
	boltDSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Bolt hole dia:"), boltDSpin_);

	boltCountSpin_ = new QSpinBox(this);
	boltCountSpin_->setRange(1, 12);
	form->addRow(QStringLiteral("Bolt holes:"), boltCountSpin_);

	pcdSpin_ = new QDoubleSpinBox(this);
	pcdSpin_->setRange(5.0, 400.0);
	pcdSpin_->setDecimals(1);
	pcdSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Bolt circle (PCD):"), pcdSpin_);

	cornerSpin_ = new QDoubleSpinBox(this);
	cornerSpin_->setRange(0.0, 50.0);
	cornerSpin_->setDecimals(1);
	cornerSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Corner radius:"), cornerSpin_);

	slotCheck_ = new QCheckBox(QStringLiteral("Use slotted holes"), this);
	form->addRow(QString(), slotCheck_);

	connect(shapeCombo_, qOverload<int>(&QComboBox::currentIndexChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(widthSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(heightSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(boreSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(boltDSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(boltCountSpin_, qOverload<int>(&QSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(pcdSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(cornerSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(slotCheck_, &QCheckBox::toggled,
			this, &GeneratorOverlay::schedulePreviewUpdate);
}

void MountingPlateOverlay::loadSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	shapeCombo_->setCurrentIndex(std::clamp(s.value(kb + QStringLiteral("shape"), 0).toInt(), 0, 3));
	widthSpin_->setValue(s.value(kb + QStringLiteral("width"), 40.0).toDouble());
	heightSpin_->setValue(s.value(kb + QStringLiteral("height"), 40.0).toDouble());
	boreSpin_->setValue(s.value(kb + QStringLiteral("bore"), 22.0).toDouble());
	boltDSpin_->setValue(s.value(kb + QStringLiteral("boltD"), 4.0).toDouble());
	boltCountSpin_->setValue(std::clamp(s.value(kb + QStringLiteral("boltCount"), 4).toInt(), 1, 12));
	pcdSpin_->setValue(s.value(kb + QStringLiteral("pcd"), 30.0).toDouble());
	cornerSpin_->setValue(s.value(kb + QStringLiteral("corner"), 3.0).toDouble());
	slotCheck_->setChecked(s.value(kb + QStringLiteral("slots"), false).toBool());
}

void MountingPlateOverlay::saveSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	s.setValue(kb + QStringLiteral("shape"), shapeCombo_->currentIndex());
	s.setValue(kb + QStringLiteral("width"), widthSpin_->value());
	s.setValue(kb + QStringLiteral("height"), heightSpin_->value());
	s.setValue(kb + QStringLiteral("bore"), boreSpin_->value());
	s.setValue(kb + QStringLiteral("boltD"), boltDSpin_->value());
	s.setValue(kb + QStringLiteral("boltCount"), boltCountSpin_->value());
	s.setValue(kb + QStringLiteral("pcd"), pcdSpin_->value());
	s.setValue(kb + QStringLiteral("corner"), cornerSpin_->value());
	s.setValue(kb + QStringLiteral("slots"), slotCheck_->isChecked());
}

QVector<QPainterPath> MountingPlateOverlay::generatePreviewPaths() {
	geargen::MountingParams mp;
	mp.shape = static_cast<geargen::MountingShape>(shapeCombo_->currentIndex());
	mp.width = widthSpin_->value();
	mp.height = heightSpin_->value();
	mp.centerBore = boreSpin_->value();
	mp.boltHoleDiameter = boltDSpin_->value();
	mp.boltHoleCount = boltCountSpin_->value();
	mp.boltCircleDiameter = pcdSpin_->value();
	mp.cornerRadius = cornerSpin_->value();
	mp.addSlottedHoles = slotCheck_->isChecked();

	auto result = geargen::generateMountingPlate(mp);

	QPainterPath combined;
	combined.addPath(result.cutPath);
	combined.addPath(result.engravePath);
	if (combined.isEmpty()) return {};

	return {centerInWorkArea(combined)};
}

void MountingPlateOverlay::commitToCanvas() {
	auto *h = host();
	if (!h->hasStructuredDoc()) return;

	geargen::MountingParams mp;
	mp.shape = static_cast<geargen::MountingShape>(shapeCombo_->currentIndex());
	mp.width = widthSpin_->value();
	mp.height = heightSpin_->value();
	mp.centerBore = boreSpin_->value();
	mp.boltHoleDiameter = boltDSpin_->value();
	mp.boltHoleCount = boltCountSpin_->value();
	mp.boltCircleDiameter = pcdSpin_->value();
	mp.cornerRadius = cornerSpin_->value();
	mp.addSlottedHoles = slotCheck_->isChecked();

	auto result = geargen::generateMountingPlate(mp);

	laserapp::SvgDocument before = h->currentDocument();
	laserapp::SvgDocument after = h->makeGeneratorBaseDoc();
	auto layers = h->ensureGenLayers(after, 2, QStringLiteral("Mount"));
	const QRectF wa = h->hostWorkAreaRect();
	QPointF delta(wa.center());
	QVector<int> newIndices;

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

	h->pushGeneratorCommand(QStringLiteral("Generate Mounting Plate"), before, after, newIndices);
	h->showStatusMessage(QStringLiteral("Generated %1 mounting plate (%2\u00d7%3 mm).")
		.arg(shapeCombo_->currentText())
		.arg(widthSpin_->value())
		.arg(heightSpin_->value()), 4000);
}
