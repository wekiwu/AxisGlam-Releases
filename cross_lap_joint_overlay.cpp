// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "cross_lap_joint_overlay.h"
#include "mainwindow.h"

#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFormLayout>

CrossLapJointOverlay::CrossLapJointOverlay(GeneratorOverlayHost *host,
										   QWidget *canvasContainer,
										   QWidget *parent)
	: GeneratorOverlay(host, canvasContainer, parent) {}

QVector<QColor> CrossLapJointOverlay::previewColors() const {
	return {QColor(170, 130, 70, 220), QColor(130, 100, 50, 220)};
}

void CrossLapJointOverlay::buildForm(QFormLayout *form) {
	lengthASpin_ = new QDoubleSpinBox(this);
	lengthASpin_->setRange(20.0, 500.0);
	lengthASpin_->setDecimals(1);
	lengthASpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Length A:"), lengthASpin_);

	lengthBSpin_ = new QDoubleSpinBox(this);
	lengthBSpin_->setRange(20.0, 500.0);
	lengthBSpin_->setDecimals(1);
	lengthBSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Length B:"), lengthBSpin_);

	heightSpin_ = new QDoubleSpinBox(this);
	heightSpin_->setRange(10.0, 300.0);
	heightSpin_->setDecimals(1);
	heightSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Height:"), heightSpin_);

	thicknessSpin_ = new QDoubleSpinBox(this);
	thicknessSpin_->setRange(1.0, 30.0);
	thicknessSpin_->setDecimals(1);
	thicknessSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Thickness:"), thicknessSpin_);

	kerfSpin_ = new QDoubleSpinBox(this);
	kerfSpin_->setRange(0.0, 1.0);
	kerfSpin_->setDecimals(2);
	kerfSpin_->setSingleStep(0.05);
	kerfSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Kerf comp:"), kerfSpin_);

	positionCombo_ = new QComboBox(this);
	positionCombo_->addItems({QStringLiteral("Center"),
							  QStringLiteral("1/3rd"),
							  QStringLiteral("1/4th")});
	form->addRow(QStringLiteral("Position:"), positionCombo_);

	connect(lengthASpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(lengthBSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(heightSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(thicknessSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(kerfSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(positionCombo_, qOverload<int>(&QComboBox::currentIndexChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
}

void CrossLapJointOverlay::loadSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	lengthASpin_->setValue(s.value(kb + QStringLiteral("lengthA"), 150.0).toDouble());
	lengthBSpin_->setValue(s.value(kb + QStringLiteral("lengthB"), 150.0).toDouble());
	heightSpin_->setValue(s.value(kb + QStringLiteral("height"), 60.0).toDouble());
	thicknessSpin_->setValue(s.value(kb + QStringLiteral("thickness"), 3.0).toDouble());
	kerfSpin_->setValue(s.value(kb + QStringLiteral("kerf"), 0.1).toDouble());
	positionCombo_->setCurrentIndex(std::clamp(s.value(kb + QStringLiteral("position"), 0).toInt(), 0, 2));
}

void CrossLapJointOverlay::saveSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	s.setValue(kb + QStringLiteral("lengthA"), lengthASpin_->value());
	s.setValue(kb + QStringLiteral("lengthB"), lengthBSpin_->value());
	s.setValue(kb + QStringLiteral("height"), heightSpin_->value());
	s.setValue(kb + QStringLiteral("thickness"), thicknessSpin_->value());
	s.setValue(kb + QStringLiteral("kerf"), kerfSpin_->value());
	s.setValue(kb + QStringLiteral("position"), positionCombo_->currentIndex());
}

void CrossLapJointOverlay::buildJointPaths(QPainterPath &pieceA, QPainterPath &pieceB) const {
	const double lengthA = lengthASpin_->value();
	const double lengthB = lengthBSpin_->value();
	const double height = heightSpin_->value();
	const double thick = thicknessSpin_->value();
	const double kerf = kerfSpin_->value();
	const double halfKerf = kerf * 0.5;

	// Determine slot position fraction from combo
	double posFrac = 0.5; // Center
	switch (positionCombo_->currentIndex()) {
	case 1: posFrac = 1.0 / 3.0; break; // 1/3rd
	case 2: posFrac = 0.25; break;       // 1/4th
	default: break;
	}

	// Slot dimensions with kerf compensation
	const double slotW = thick + kerf; // halfKerf expansion on each side
	const double slotD = height / 2.0 + halfKerf; // slight depth increase for tight fit

	// --- Piece A: rectangle (lengthA x height) with slot cut DOWN from top edge ---
	const double slotLeftA = lengthA * posFrac - slotW / 2.0;
	const double slotRightA = slotLeftA + slotW;

	pieceA = QPainterPath();
	pieceA.moveTo(0, 0);
	pieceA.lineTo(slotLeftA, 0);
	pieceA.lineTo(slotLeftA, slotD);
	pieceA.lineTo(slotRightA, slotD);
	pieceA.lineTo(slotRightA, 0);
	pieceA.lineTo(lengthA, 0);
	pieceA.lineTo(lengthA, height);
	pieceA.lineTo(0, height);
	pieceA.closeSubpath();

	// --- Piece B: rectangle (lengthB x height) with slot cut UP from bottom edge ---
	const double pieceB_Y = height + 10.0; // vertical gap between pieces
	const double slotLeftB = lengthB * posFrac - slotW / 2.0;
	const double slotRightB = slotLeftB + slotW;

	pieceB = QPainterPath();
	pieceB.moveTo(0, pieceB_Y);
	pieceB.lineTo(lengthB, pieceB_Y);
	pieceB.lineTo(lengthB, pieceB_Y + height);
	pieceB.lineTo(slotRightB, pieceB_Y + height);
	pieceB.lineTo(slotRightB, pieceB_Y + height - slotD);
	pieceB.lineTo(slotLeftB, pieceB_Y + height - slotD);
	pieceB.lineTo(slotLeftB, pieceB_Y + height);
	pieceB.lineTo(0, pieceB_Y + height);
	pieceB.closeSubpath();
}

QVector<QPainterPath> CrossLapJointOverlay::generatePreviewPaths() {
	QPainterPath pieceA, pieceB;
	buildJointPaths(pieceA, pieceB);

	if (pieceA.isEmpty()) return {};
	return {centerInWorkArea(pieceA), centerInWorkArea(pieceB)};
}

void CrossLapJointOverlay::commitToCanvas() {
	auto *h = host();
	if (!h->hasStructuredDoc()) return;

	QPainterPath pieceA, pieceB;
	buildJointPaths(pieceA, pieceB);
	if (pieceA.isEmpty()) return;

	laserapp::SvgDocument before = h->currentDocument();
	laserapp::SvgDocument after = h->makeGeneratorBaseDoc();
	const QVector<int> layers = h->ensureGenLayers(after, 2, QStringLiteral("CrossLapJoint"));
	const int layerA = layers.size() > 0 ? layers[0] : 0;
	const int layerB = layers.size() > 1 ? layers[1] : 0;

	const QRectF wa = h->hostWorkAreaRect();
	QVector<int> newIndices;

	// Piece A
	{
		const QRectF b = pieceA.boundingRect();
		const QPointF delta(wa.center().x() - b.center().x(),
							 wa.center().y() - b.height() - 5 - b.top());
		laserapp::SvgShape shape;
		shape.type = laserapp::SvgShapeType::Path;
		shape.path = pieceA;
		shape.translate = delta;
		shape.layerIndex = layerA;
		shape.style.stroke = after.layers[layerA].color;
		shape.style.strokeWidth = 1.0;
		shape.style.fillNone = true;
		shape.outputEnabled = true;
		newIndices.push_back(after.shapes.size());
		after.shapes.push_back(std::move(shape));
	}

	// Piece B
	{
		const QRectF b = pieceB.boundingRect();
		const QPointF delta(wa.center().x() - b.center().x(),
							 wa.center().y() + 5 - b.top());
		laserapp::SvgShape shape;
		shape.type = laserapp::SvgShapeType::Path;
		shape.path = pieceB;
		shape.translate = delta;
		shape.layerIndex = layerB;
		shape.style.stroke = after.layers[layerB].color;
		shape.style.strokeWidth = 1.0;
		shape.style.fillNone = true;
		shape.outputEnabled = true;
		newIndices.push_back(after.shapes.size());
		after.shapes.push_back(std::move(shape));
	}

	h->pushGeneratorCommand(QStringLiteral("Generate Cross-Lap Joint"), before, after, newIndices);
	h->showStatusMessage(QStringLiteral("Cross-lap joint created: %1mm x %2mm, %3mm thick")
		.arg(lengthASpin_->value(), 0, 'f', 1)
		.arg(lengthBSpin_->value(), 0, 'f', 1)
		.arg(thicknessSpin_->value(), 0, 'f', 1), 3000);
}
