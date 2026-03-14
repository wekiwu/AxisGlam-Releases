// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "dovetail_joint_overlay.h"
#include "mainwindow.h"

#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QSpinBox>

#include <cmath>

DovetailJointOverlay::DovetailJointOverlay(GeneratorOverlayHost *host,
											 QWidget *canvasContainer,
											 QWidget *parent)
	: GeneratorOverlay(host, canvasContainer, parent) {}

QVector<QColor> DovetailJointOverlay::previewColors() const {
	return {QColor(180, 120, 60, 220), QColor(120, 80, 40, 220)};
}

void DovetailJointOverlay::buildForm(QFormLayout *form) {
	boardWidthSpin_ = new QDoubleSpinBox(this);
	boardWidthSpin_->setRange(20.0, 500.0);
	boardWidthSpin_->setDecimals(1);
	boardWidthSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Board width:"), boardWidthSpin_);

	thicknessSpin_ = new QDoubleSpinBox(this);
	thicknessSpin_->setRange(1.0, 30.0);
	thicknessSpin_->setDecimals(1);
	thicknessSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Thickness:"), thicknessSpin_);

	pinCountSpin_ = new QSpinBox(this);
	pinCountSpin_->setRange(1, 20);
	form->addRow(QStringLiteral("Pin count:"), pinCountSpin_);

	pinAngleSpin_ = new QDoubleSpinBox(this);
	pinAngleSpin_->setRange(5.0, 30.0);
	pinAngleSpin_->setDecimals(1);
	pinAngleSpin_->setSuffix(QStringLiteral("°"));
	pinAngleSpin_->setToolTip(QStringLiteral("Angle of the dovetail taper"));
	form->addRow(QStringLiteral("Pin angle:"), pinAngleSpin_);

	tailRatioSpin_ = new QDoubleSpinBox(this);
	tailRatioSpin_->setRange(0.3, 3.0);
	tailRatioSpin_->setDecimals(2);
	tailRatioSpin_->setSingleStep(0.1);
	tailRatioSpin_->setToolTip(QStringLiteral("Ratio of tail width to pin width"));
	form->addRow(QStringLiteral("Tail ratio:"), tailRatioSpin_);

	kerfSpin_ = new QDoubleSpinBox(this);
	kerfSpin_->setRange(0.0, 1.0);
	kerfSpin_->setDecimals(2);
	kerfSpin_->setSingleStep(0.05);
	kerfSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Kerf comp:"), kerfSpin_);

	connect(boardWidthSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(thicknessSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(pinCountSpin_, qOverload<int>(&QSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(pinAngleSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(tailRatioSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(kerfSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
}

void DovetailJointOverlay::loadSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	boardWidthSpin_->setValue(s.value(kb + QStringLiteral("boardWidth"), 150.0).toDouble());
	thicknessSpin_->setValue(s.value(kb + QStringLiteral("thickness"), 3.0).toDouble());
	pinCountSpin_->setValue(std::clamp(s.value(kb + QStringLiteral("pinCount"), 5).toInt(), 1, 20));
	pinAngleSpin_->setValue(s.value(kb + QStringLiteral("pinAngle"), 14.0).toDouble());
	tailRatioSpin_->setValue(s.value(kb + QStringLiteral("tailRatio"), 1.0).toDouble());
	kerfSpin_->setValue(s.value(kb + QStringLiteral("kerf"), 0.1).toDouble());
}

void DovetailJointOverlay::saveSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	s.setValue(kb + QStringLiteral("boardWidth"), boardWidthSpin_->value());
	s.setValue(kb + QStringLiteral("thickness"), thicknessSpin_->value());
	s.setValue(kb + QStringLiteral("pinCount"), pinCountSpin_->value());
	s.setValue(kb + QStringLiteral("pinAngle"), pinAngleSpin_->value());
	s.setValue(kb + QStringLiteral("tailRatio"), tailRatioSpin_->value());
	s.setValue(kb + QStringLiteral("kerf"), kerfSpin_->value());
}

void DovetailJointOverlay::buildJointPaths(QPainterPath &pinBoard, QPainterPath &tailBoard) const {
	const double boardW = boardWidthSpin_->value();
	const double thick = thicknessSpin_->value();
	const int pinCount = pinCountSpin_->value();
	const double angleDeg = pinAngleSpin_->value();
	const double tailRatio = tailRatioSpin_->value();
	const double kerf = kerfSpin_->value();
	const double halfKerf = kerf * 0.5;

	const double angleRad = angleDeg * M_PI / 180.0;
	const double tanAngle = std::tan(angleRad);

	// Layout: pins and tails alternate. Start and end with half-pins.
	// Total segments: pinCount pins + (pinCount-1) tails + 2 half-pins
	// Simplified: divide width into (2*pinCount+1) segments, odd = pin, even = tail
	// With ratio applied: pin_unit = 1, tail_unit = tailRatio
	const int totalUnits = pinCount + 1; // half-pins at ends count as 1 full pin
	const double totalRatio = totalUnits + (pinCount - 1) * tailRatio + tailRatio; // 2 half-pins = 1 pin
	// Actually: half-pin + [tail + pin]*(pinCount-1) + tail + half-pin
	// = 1*pin + (pinCount-1)*pin + pinCount*tail = pinCount*pin + pinCount*tail
	// units: pinCount * (1 + tailRatio)
	const double unitWidth = boardW / (pinCount * (1.0 + tailRatio));
	const double pinW = unitWidth;
	const double tailW = unitWidth * tailRatio;

	// Taper offset: how much wider the face is than the neck
	const double taper = thick * tanAngle;

	// --- Pin board: rectangle with dovetail cutouts on the top edge ---
	pinBoard = QPainterPath();
	pinBoard.moveTo(0, thick); // bottom-left

	double x = 0;
	// Start with a half-pin
	const double halfPinW = pinW * 0.5;
	pinBoard.lineTo(0, 0); // up to top-left

	x = halfPinW + taper - halfKerf;
	pinBoard.lineTo(x, 0); // top of half-pin face
	// Angle down into tail slot
	pinBoard.lineTo(halfPinW - halfKerf, thick); // neck of first slot

	// Now alternate: tail slot then pin
	for (int i = 0; i < pinCount - 1; ++i) {
		// Tail slot bottom
		const double slotStart = halfPinW + i * (pinW + tailW) - halfKerf;
		const double slotEnd = slotStart + tailW + 2 * halfKerf;
		pinBoard.lineTo(slotEnd, thick); // bottom of tail slot
		// Pin rise
		pinBoard.lineTo(slotEnd - taper + halfKerf, 0); // neck to face
		pinBoard.lineTo(slotEnd + pinW + taper - halfKerf, 0); // pin face top
		// Next slope
		pinBoard.lineTo(slotEnd + pinW - halfKerf, thick);
	}

	// Last tail slot and half-pin
	const double lastSlotStart = halfPinW + (pinCount - 1) * (pinW + tailW) - halfKerf;
	pinBoard.lineTo(lastSlotStart + tailW + 2 * halfKerf, thick);
	pinBoard.lineTo(lastSlotStart + tailW + 2 * halfKerf - taper + halfKerf, 0);
	pinBoard.lineTo(boardW, 0);
	pinBoard.lineTo(boardW, thick);
	pinBoard.closeSubpath();

	// --- Tail board: rectangle with dovetail protrusions on bottom edge ---
	tailBoard = QPainterPath();
	const double tailBoardY = thick + 5.0; // offset below pin board

	tailBoard.moveTo(0, tailBoardY); // top-left
	tailBoard.lineTo(0, tailBoardY + thick); // bottom-left

	x = halfPinW + halfKerf;
	tailBoard.lineTo(x - taper, tailBoardY + thick); // to face of first tail
	tailBoard.lineTo(x, tailBoardY); // up to neck

	for (int i = 0; i < pinCount - 1; ++i) {
		const double tailStart = halfPinW + i * (pinW + tailW) + halfKerf;
		const double tailEnd = tailStart + tailW - 2 * halfKerf;
		tailBoard.lineTo(tailEnd, tailBoardY); // neck top
		tailBoard.lineTo(tailEnd + taper, tailBoardY + thick); // face
		// Pin gap (flat along bottom)
		const double nextTailStart = halfPinW + (i + 1) * (pinW + tailW) + halfKerf;
		tailBoard.lineTo(nextTailStart - taper, tailBoardY + thick);
		tailBoard.lineTo(nextTailStart, tailBoardY);
	}

	// Last tail
	const double lastTailEnd = halfPinW + (pinCount - 1) * (pinW + tailW) + tailW - halfKerf;
	tailBoard.lineTo(lastTailEnd, tailBoardY);
	tailBoard.lineTo(lastTailEnd + taper, tailBoardY + thick);
	tailBoard.lineTo(boardW, tailBoardY + thick);
	tailBoard.lineTo(boardW, tailBoardY);
	tailBoard.closeSubpath();
}

QVector<QPainterPath> DovetailJointOverlay::generatePreviewPaths() {
	QPainterPath pinBoard, tailBoard;
	buildJointPaths(pinBoard, tailBoard);

	if (pinBoard.isEmpty()) return {};
	return {centerInWorkArea(pinBoard), centerInWorkArea(tailBoard)};
}

void DovetailJointOverlay::commitToCanvas() {
	auto *h = host();
	if (!h->hasStructuredDoc()) return;

	QPainterPath pinBoard, tailBoard;
	buildJointPaths(pinBoard, tailBoard);
	if (pinBoard.isEmpty()) return;

	laserapp::SvgDocument before = h->currentDocument();
	laserapp::SvgDocument after = h->makeGeneratorBaseDoc();
	const QVector<int> layers = h->ensureGenLayers(after, 2, QStringLiteral("Dovetail"));
	const int pinLayer = layers.size() > 0 ? layers[0] : 0;
	const int tailLayer = layers.size() > 1 ? layers[1] : 0;

	const QRectF wa = h->hostWorkAreaRect();
	QVector<int> newIndices;

	// Pin board
	{
		const QRectF b = pinBoard.boundingRect();
		const QPointF delta(wa.center().x() - b.center().x(),
							 wa.center().y() - b.height() - 5 - b.top());
		laserapp::SvgShape shape;
		shape.type = laserapp::SvgShapeType::Path;
		shape.path = pinBoard;
		shape.translate = delta;
		shape.layerIndex = pinLayer;
		shape.style.stroke = after.layers[pinLayer].color;
		shape.style.strokeWidth = 1.0;
		shape.style.fillNone = true;
		shape.outputEnabled = true;
		newIndices.push_back(after.shapes.size());
		after.shapes.push_back(std::move(shape));
	}

	// Tail board
	{
		const QRectF b = tailBoard.boundingRect();
		const QPointF delta(wa.center().x() - b.center().x(),
							 wa.center().y() + 5 - b.top());
		laserapp::SvgShape shape;
		shape.type = laserapp::SvgShapeType::Path;
		shape.path = tailBoard;
		shape.translate = delta;
		shape.layerIndex = tailLayer;
		shape.style.stroke = after.layers[tailLayer].color;
		shape.style.strokeWidth = 1.0;
		shape.style.fillNone = true;
		shape.outputEnabled = true;
		newIndices.push_back(after.shapes.size());
		after.shapes.push_back(std::move(shape));
	}

	h->pushGeneratorCommand(QStringLiteral("Generate Dovetail Joint"), before, after, newIndices);
	h->showStatusMessage(QStringLiteral("Dovetail joint created: %1 pins, %2mm wide")
		.arg(pinCountSpin_->value())
		.arg(boardWidthSpin_->value(), 0, 'f', 1), 3000);
}
