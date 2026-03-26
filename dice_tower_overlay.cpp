// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "dice_tower_overlay.h"
#include "main_helpers.h"
#include "mainwindow.h"

#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QSpinBox>
#include <QtMath>

DiceTowerOverlay::DiceTowerOverlay(GeneratorOverlayHost *host,
									 QWidget *canvasContainer,
									 QWidget *parent)
	: GeneratorOverlay(host, canvasContainer, parent) {}

void DiceTowerOverlay::buildForm(QFormLayout *form) {
	towerWidthSpin_ = new QDoubleSpinBox(this);
	towerWidthSpin_->setRange(40.0, 150.0);
	towerWidthSpin_->setDecimals(1);
	towerWidthSpin_->setSuffix(QStringLiteral(" mm"));
	towerWidthSpin_->setToolTip(QStringLiteral("Tower interior width"));
	form->addRow(QStringLiteral("Tower width:"), towerWidthSpin_);

	towerDepthSpin_ = new QDoubleSpinBox(this);
	towerDepthSpin_->setRange(40.0, 150.0);
	towerDepthSpin_->setDecimals(1);
	towerDepthSpin_->setSuffix(QStringLiteral(" mm"));
	towerDepthSpin_->setToolTip(QStringLiteral("Tower interior depth"));
	form->addRow(QStringLiteral("Tower depth:"), towerDepthSpin_);

	towerHeightSpin_ = new QDoubleSpinBox(this);
	towerHeightSpin_->setRange(100.0, 400.0);
	towerHeightSpin_->setDecimals(1);
	towerHeightSpin_->setSuffix(QStringLiteral(" mm"));
	towerHeightSpin_->setToolTip(QStringLiteral("Overall tower height"));
	form->addRow(QStringLiteral("Tower height:"), towerHeightSpin_);

	thicknessSpin_ = new QDoubleSpinBox(this);
	thicknessSpin_->setRange(1.0, 15.0);
	thicknessSpin_->setDecimals(1);
	thicknessSpin_->setSuffix(QStringLiteral(" mm"));
	thicknessSpin_->setToolTip(QStringLiteral("Material thickness"));
	form->addRow(QStringLiteral("Thickness:"), thicknessSpin_);

	baffleCountSpin_ = new QSpinBox(this);
	baffleCountSpin_->setRange(2, 6);
	baffleCountSpin_->setToolTip(QStringLiteral("Number of internal baffles"));
	form->addRow(QStringLiteral("Baffle count:"), baffleCountSpin_);

	exitRampAngleSpin_ = new QDoubleSpinBox(this);
	exitRampAngleSpin_->setRange(20.0, 50.0);
	exitRampAngleSpin_->setDecimals(0);
	exitRampAngleSpin_->setSuffix(QStringLiteral(" deg"));
	exitRampAngleSpin_->setToolTip(QStringLiteral("Exit ramp angle in degrees"));
	form->addRow(QStringLiteral("Exit ramp angle:"), exitRampAngleSpin_);

	kerfSpin_ = new QDoubleSpinBox(this);
	kerfSpin_->setRange(0.0, 1.0);
	kerfSpin_->setDecimals(2);
	kerfSpin_->setSingleStep(0.05);
	kerfSpin_->setSuffix(QStringLiteral(" mm"));
	kerfSpin_->setToolTip(QStringLiteral("Laser kerf compensation"));
	form->addRow(QStringLiteral("Kerf comp:"), kerfSpin_);

	connect(towerWidthSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(towerDepthSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(towerHeightSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(thicknessSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(baffleCountSpin_, qOverload<int>(&QSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(exitRampAngleSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(kerfSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
}

void DiceTowerOverlay::loadSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	towerWidthSpin_->setValue(s.value(kb + QStringLiteral("towerWidth"), 70.0).toDouble());
	towerDepthSpin_->setValue(s.value(kb + QStringLiteral("towerDepth"), 70.0).toDouble());
	towerHeightSpin_->setValue(s.value(kb + QStringLiteral("towerHeight"), 200.0).toDouble());
	thicknessSpin_->setValue(s.value(kb + QStringLiteral("thickness"), 3.0).toDouble());
	baffleCountSpin_->setValue(std::clamp(s.value(kb + QStringLiteral("baffleCount"), 3).toInt(), 2, 6));
	exitRampAngleSpin_->setValue(s.value(kb + QStringLiteral("exitRampAngle"), 30.0).toDouble());
	kerfSpin_->setValue(s.value(kb + QStringLiteral("kerf"), 0.1).toDouble());
}

void DiceTowerOverlay::saveSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	s.setValue(kb + QStringLiteral("towerWidth"), towerWidthSpin_->value());
	s.setValue(kb + QStringLiteral("towerDepth"), towerDepthSpin_->value());
	s.setValue(kb + QStringLiteral("towerHeight"), towerHeightSpin_->value());
	s.setValue(kb + QStringLiteral("thickness"), thicknessSpin_->value());
	s.setValue(kb + QStringLiteral("baffleCount"), baffleCountSpin_->value());
	s.setValue(kb + QStringLiteral("exitRampAngle"), exitRampAngleSpin_->value());
	s.setValue(kb + QStringLiteral("kerf"), kerfSpin_->value());
}

QPainterPath DiceTowerOverlay::buildAllPieces() const {
	const double W = towerWidthSpin_->value();      // interior width (front/back wall width)
	const double D = towerDepthSpin_->value();       // interior depth (side wall width)
	const double H = towerHeightSpin_->value();      // tower height
	const double T = thicknessSpin_->value();        // material thickness
	const int N = baffleCountSpin_->value();         // number of baffles
	const double exitAngle = exitRampAngleSpin_->value();
	const double kerf = kerfSpin_->value();
	const double hk = kerf * 0.5;

	const double gap = 5.0;       // spacing between flat pieces
	const int fingerCount = 5;    // number of finger joints along vertical edges

	// Finger joint dimensions along the height
	const double fingerH = H / (2.0 * fingerCount + 1.0);

	// Baffle slot dimensions
	const double baffleSlotW = T + kerf;   // slot width (kerf-compensated for fit)
	const double baffleDepth = D * 0.7;    // baffles extend 70% of depth
	const double baffleSpacing = H / (N + 2.0); // vertical spacing (leave room at top/bottom)

	// Exit opening height at front wall bottom
	const double exitH = baffleSpacing * 0.8;

	// Dice entry opening at front wall top
	const double entryH = W * 0.6;

	// ---------------------------------------------------------------
	// Piece 1: Left side wall (D x H) with baffle slots
	// Finger joint tabs protrude on left and right vertical edges.
	// Horizontal baffle slots alternate from left and right edges.
	// ---------------------------------------------------------------
	QPainterPath leftSide;

	// Right edge with finger tabs (connects to front wall)
	leftSide.moveTo(0, 0);
	for (int f = 0; f < fingerCount; ++f) {
		const double y0 = (2 * f + 1) * fingerH;
		const double y1 = (2 * f + 2) * fingerH;
		leftSide.lineTo(0, y0);
		leftSide.lineTo(-T + hk, y0);
		leftSide.lineTo(-T + hk, y1);
		leftSide.lineTo(0, y1);
	}
	leftSide.lineTo(0, H);

	// Bottom edge
	leftSide.lineTo(D, H);

	// Left edge with finger tabs (connects to back wall)
	for (int f = fingerCount - 1; f >= 0; --f) {
		const double y0 = (2 * f + 2) * fingerH;
		const double y1 = (2 * f + 1) * fingerH;
		leftSide.lineTo(D, y0);
		leftSide.lineTo(D + T - hk, y0);
		leftSide.lineTo(D + T - hk, y1);
		leftSide.lineTo(D, y1);
	}
	leftSide.lineTo(D, 0);
	leftSide.closeSubpath();

	// Cut baffle slots into left side wall -- alternating from left/right
	for (int i = 0; i < N; ++i) {
		const double slotY = baffleSpacing * (i + 1) - baffleSlotW * 0.5;
		QPainterPath slot;
		if (i % 2 == 0) {
			// Slot from right edge (front side)
			slot.addRect(0 - hk, slotY - hk, baffleDepth + hk, baffleSlotW + 2 * hk);
		} else {
			// Slot from left edge (back side)
			slot.addRect(D - baffleDepth + hk, slotY - hk, baffleDepth + hk, baffleSlotW + 2 * hk);
		}
		leftSide = main_helpers::safeDiff(leftSide, slot);
	}

	// ---------------------------------------------------------------
	// Piece 2: Right side wall (mirror of left, offset to the right)
	// ---------------------------------------------------------------
	const double rsX = D + T + gap;
	QPainterPath rightSide;

	// Left edge with finger tabs (connects to front wall)
	rightSide.moveTo(rsX + D, 0);
	for (int f = 0; f < fingerCount; ++f) {
		const double y0 = (2 * f + 1) * fingerH;
		const double y1 = (2 * f + 2) * fingerH;
		rightSide.lineTo(rsX + D, y0);
		rightSide.lineTo(rsX + D + T - hk, y0);
		rightSide.lineTo(rsX + D + T - hk, y1);
		rightSide.lineTo(rsX + D, y1);
	}
	rightSide.lineTo(rsX + D, H);

	// Bottom edge
	rightSide.lineTo(rsX, H);

	// Right edge with finger tabs (connects to back wall)
	for (int f = fingerCount - 1; f >= 0; --f) {
		const double y0 = (2 * f + 2) * fingerH;
		const double y1 = (2 * f + 1) * fingerH;
		rightSide.lineTo(rsX, y0);
		rightSide.lineTo(rsX - T + hk, y0);
		rightSide.lineTo(rsX - T + hk, y1);
		rightSide.lineTo(rsX, y1);
	}
	rightSide.lineTo(rsX, 0);
	rightSide.closeSubpath();

	// Baffle slots (mirrored: odd from right, even from left)
	for (int i = 0; i < N; ++i) {
		const double slotY = baffleSpacing * (i + 1) - baffleSlotW * 0.5;
		QPainterPath slot;
		if (i % 2 == 0) {
			// Slot from left edge (front side, mirrored)
			slot.addRect(rsX + D - baffleDepth + hk, slotY - hk, baffleDepth + hk, baffleSlotW + 2 * hk);
		} else {
			// Slot from right edge (back side, mirrored)
			slot.addRect(rsX - hk, slotY - hk, baffleDepth + hk, baffleSlotW + 2 * hk);
		}
		rightSide = main_helpers::safeDiff(rightSide, slot);
	}

	// ---------------------------------------------------------------
	// Piece 3: Front wall (W x H) with entry opening at top, exit at bottom
	// Finger joint slots on left and right vertical edges.
	// ---------------------------------------------------------------
	const double fwX = 2.0 * (D + T) + 2.0 * gap;
	QPainterPath frontWall;

	// Left edge with finger slots (recesses for side wall tabs)
	frontWall.moveTo(fwX, 0);
	for (int f = 0; f < fingerCount; ++f) {
		const double y0 = (2 * f + 1) * fingerH;
		const double y1 = (2 * f + 2) * fingerH;
		frontWall.lineTo(fwX, y0);
		frontWall.lineTo(fwX + T - hk, y0);
		frontWall.lineTo(fwX + T - hk, y1);
		frontWall.lineTo(fwX, y1);
	}
	frontWall.lineTo(fwX, H);

	// Bottom edge
	frontWall.lineTo(fwX + W, H);

	// Right edge with finger slots
	for (int f = fingerCount - 1; f >= 0; --f) {
		const double y0 = (2 * f + 2) * fingerH;
		const double y1 = (2 * f + 1) * fingerH;
		frontWall.lineTo(fwX + W, y0);
		frontWall.lineTo(fwX + W - T + hk, y0);
		frontWall.lineTo(fwX + W - T + hk, y1);
		frontWall.lineTo(fwX + W, y1);
	}
	frontWall.lineTo(fwX + W, 0);
	frontWall.closeSubpath();

	// Cut entry opening at top (centered, reaching down from top edge)
	{
		const double openW = W * 0.7;
		const double openX = fwX + (W - openW) * 0.5;
		QPainterPath entry;
		entry.addRect(openX, 0 - hk, openW, entryH + hk);
		frontWall = main_helpers::safeDiff(frontWall, entry);
	}

	// Cut exit opening at bottom (centered, reaching up from bottom edge)
	{
		const double openW = W * 0.7;
		const double openX = fwX + (W - openW) * 0.5;
		QPainterPath exitSlot;
		exitSlot.addRect(openX, H - exitH - hk, openW, exitH + 2 * hk);
		frontWall = main_helpers::safeDiff(frontWall, exitSlot);
	}

	// ---------------------------------------------------------------
	// Piece 4: Back wall (W x H) solid with finger joint slots
	// ---------------------------------------------------------------
	const double bwX = fwX + W + gap;
	QPainterPath backWall;

	// Left edge with finger slots
	backWall.moveTo(bwX, 0);
	for (int f = 0; f < fingerCount; ++f) {
		const double y0 = (2 * f + 1) * fingerH;
		const double y1 = (2 * f + 2) * fingerH;
		backWall.lineTo(bwX, y0);
		backWall.lineTo(bwX + T - hk, y0);
		backWall.lineTo(bwX + T - hk, y1);
		backWall.lineTo(bwX, y1);
	}
	backWall.lineTo(bwX, H);

	// Bottom edge
	backWall.lineTo(bwX + W, H);

	// Right edge with finger slots
	for (int f = fingerCount - 1; f >= 0; --f) {
		const double y0 = (2 * f + 2) * fingerH;
		const double y1 = (2 * f + 1) * fingerH;
		backWall.lineTo(bwX + W, y0);
		backWall.lineTo(bwX + W - T + hk, y0);
		backWall.lineTo(bwX + W - T + hk, y1);
		backWall.lineTo(bwX + W, y1);
	}
	backWall.lineTo(bwX + W, 0);
	backWall.closeSubpath();

	// ---------------------------------------------------------------
	// Pieces 5..5+N-1: Baffle ramp pieces (baffleDepth x W rectangles)
	// Laid out below the walls.
	// ---------------------------------------------------------------
	const double baffleRowY = H + gap;

	// ---------------------------------------------------------------
	// Piece 5+N: Exit ramp (angled piece at bottom)
	// Width = W, depth computed from exit angle.
	// ---------------------------------------------------------------
	const double exitRampDepth = D / qCos(qDegreesToRadians(exitAngle));

	// Assemble all pieces
	QPainterPath allPieces;
	allPieces.addPath(leftSide);
	allPieces.addPath(rightSide);
	allPieces.addPath(frontWall);
	allPieces.addPath(backWall);

	// Baffle pieces laid out in a row below the walls
	for (int i = 0; i < N; ++i) {
		const double bx = i * (W + gap);
		const double by = baffleRowY;
		QPainterPath baffle;
		baffle.addRect(bx, by, W, baffleDepth);
		allPieces.addPath(baffle);
	}

	// Exit ramp piece
	{
		const double rx = N * (W + gap);
		const double ry = baffleRowY;
		QPainterPath ramp;
		ramp.addRect(rx, ry, W, exitRampDepth);
		allPieces.addPath(ramp);
	}

	return allPieces;
}

QVector<QPainterPath> DiceTowerOverlay::generatePreviewPaths() {
	QPainterPath pp = buildAllPieces();

	if (pp.isEmpty()) return {};
	return {centerInWorkArea(pp)};
}

void DiceTowerOverlay::commitToCanvas() {
	auto *h = host();
	if (!h->hasStructuredDoc()) return;

	laserapp::SvgDocument before = h->currentDocument();
	laserapp::SvgDocument after = h->makeGeneratorBaseDoc();
	const QVector<int> layers = h->ensureGenLayers(after, 1, QStringLiteral("DiceTower"));
	const int layerIdx = layers.isEmpty() ? 0 : layers[0];
	const QColor c = after.layers[layerIdx].color;

	QPainterPath pp = buildAllPieces();

	const QRectF wa = h->hostWorkAreaRect();
	const QRectF b = pp.boundingRect();
	const QPointF delta(wa.center().x() - b.center().x(), wa.center().y() - b.center().y());

	laserapp::SvgShape shape;
	shape.type = laserapp::SvgShapeType::Path;
	shape.path = pp;
	shape.translate = delta;
	shape.layerIndex = layerIdx;
	shape.style.stroke = c;
	shape.style.strokeWidth = 1.0;
	shape.style.fillNone = true;
	shape.outputEnabled = true;

	QVector<int> newIndices;
	newIndices.push_back(after.shapes.size());
	after.shapes.push_back(std::move(shape));

	h->pushGeneratorCommand(QStringLiteral("Generate Dice Tower"), before, after, newIndices);
	h->showStatusMessage(QStringLiteral("Dice tower created: %1x%2x%3 mm, %4 baffles")
		.arg(towerWidthSpin_->value(), 0, 'f', 1)
		.arg(towerDepthSpin_->value(), 0, 'f', 1)
		.arg(towerHeightSpin_->value(), 0, 'f', 1)
		.arg(baffleCountSpin_->value()), 3000);
}
