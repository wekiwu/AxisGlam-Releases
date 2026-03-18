// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "easel_overlay.h"
#include "main_helpers.h"
#include "mainwindow.h"

#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QtMath>

EaselOverlay::EaselOverlay(GeneratorOverlayHost *host,
						     QWidget *canvasContainer,
						     QWidget *parent)
	: GeneratorOverlay(host, canvasContainer, parent) {}

void EaselOverlay::buildForm(QFormLayout *form) {
	heightSpin_ = new QDoubleSpinBox(this);
	heightSpin_->setRange(50.0, 400.0);
	heightSpin_->setDecimals(1);
	heightSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Height:"), heightSpin_);

	widthSpin_ = new QDoubleSpinBox(this);
	widthSpin_->setRange(30.0, 300.0);
	widthSpin_->setDecimals(1);
	widthSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Width:"), widthSpin_);

	thicknessSpin_ = new QDoubleSpinBox(this);
	thicknessSpin_->setRange(1.0, 15.0);
	thicknessSpin_->setDecimals(1);
	thicknessSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Thickness:"), thicknessSpin_);

	angleSpin_ = new QDoubleSpinBox(this);
	angleSpin_->setRange(10.0, 60.0);
	angleSpin_->setDecimals(1);
	angleSpin_->setSuffix(QStringLiteral("\xC2\xB0"));
	form->addRow(QStringLiteral("Lean angle:"), angleSpin_);

	ledgeDepthSpin_ = new QDoubleSpinBox(this);
	ledgeDepthSpin_->setRange(5.0, 40.0);
	ledgeDepthSpin_->setDecimals(1);
	ledgeDepthSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Ledge depth:"), ledgeDepthSpin_);

	styleCombo_ = new QComboBox(this);
	styleCombo_->addItems({QStringLiteral("Simple"),
						    QStringLiteral("Decorative")});
	form->addRow(QStringLiteral("Style:"), styleCombo_);

	connect(heightSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(widthSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(thicknessSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(angleSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(ledgeDepthSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(styleCombo_, qOverload<int>(&QComboBox::currentIndexChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
}

void EaselOverlay::loadSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	heightSpin_->setValue(s.value(kb + QStringLiteral("height"), 200.0).toDouble());
	widthSpin_->setValue(s.value(kb + QStringLiteral("width"), 120.0).toDouble());
	thicknessSpin_->setValue(s.value(kb + QStringLiteral("thickness"), 3.0).toDouble());
	angleSpin_->setValue(s.value(kb + QStringLiteral("angle"), 25.0).toDouble());
	ledgeDepthSpin_->setValue(s.value(kb + QStringLiteral("ledgeDepth"), 15.0).toDouble());
	styleCombo_->setCurrentIndex(std::clamp(s.value(kb + QStringLiteral("style"), 0).toInt(), 0, 1));
}

void EaselOverlay::saveSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	s.setValue(kb + QStringLiteral("height"), heightSpin_->value());
	s.setValue(kb + QStringLiteral("width"), widthSpin_->value());
	s.setValue(kb + QStringLiteral("thickness"), thicknessSpin_->value());
	s.setValue(kb + QStringLiteral("angle"), angleSpin_->value());
	s.setValue(kb + QStringLiteral("ledgeDepth"), ledgeDepthSpin_->value());
	s.setValue(kb + QStringLiteral("style"), styleCombo_->currentIndex());
}

QPainterPath EaselOverlay::buildAllPieces() const {
	const double H = heightSpin_->value();
	const double W = widthSpin_->value();
	const double T = thicknessSpin_->value();
	const double angle = angleSpin_->value();
	const double ledge = ledgeDepthSpin_->value();
	const bool decorative = (styleCombo_->currentIndex() == 1);

	QPainterPath all;

	// --- Taper amounts: front panel narrows toward top ---
	const double taperPerSide = H * 0.08;
	const double topW = W - 2.0 * taperPerSide;
	if (topW < T * 2.0) return all; // too narrow

	// Slot dimensions for interlocking
	const double slotW = T + 0.1;   // slight clearance
	const double slotH = H * 0.15;  // slot height (depth into piece)
	const double slotY = H * 0.15;  // distance from top for the slot

	// ====================================================================
	// Piece 1: Front panel (tapered rectangle with ledge lip at bottom)
	// ====================================================================
	{
		QPainterPath front;
		const double ledgeH = T;  // lip thickness

		// Start at top-left corner of tapered panel
		front.moveTo(taperPerSide, 0);
		// Top edge
		front.lineTo(taperPerSide + topW, 0);

		// Right edge tapering outward toward bottom, stopping before slot
		const double rightTopX = taperPerSide + topW;
		const double rightBotX = W;

		// Right edge - above the slot
		front.lineTo(rightTopX + (rightBotX - rightTopX) * (slotY / H), slotY);
		// Slot notch on right-center area (cut inward for back leg)
		const double slotCenterX = W * 0.5;
		const double slotLeft = slotCenterX - slotW * 0.5;
		const double slotRight = slotCenterX + slotW * 0.5;

		// Continue right edge to bottom
		front.lineTo(rightTopX + (rightBotX - rightTopX) * ((slotY + slotH) / H), slotY + slotH);
		front.lineTo(W, H);

		// Bottom edge with ledge lip protruding forward
		front.lineTo(W, H + ledgeH);
		front.lineTo(W + ledge, H + ledgeH);
		front.lineTo(W + ledge, H + ledgeH + T);
		front.lineTo(-ledge, H + ledgeH + T);
		front.lineTo(-ledge, H + ledgeH);
		front.lineTo(0, H + ledgeH);
		front.lineTo(0, H);

		// Left edge tapering inward toward top
		front.lineTo(taperPerSide - (taperPerSide) * ((H - slotY - slotH) / H), slotY + slotH);
		front.lineTo(taperPerSide - (taperPerSide) * ((H - slotY) / H), slotY);
		front.closeSubpath();

		// Cut the interlock slot near the top center
		QPainterPath slot;
		slot.addRect(slotLeft, slotY, slotW, slotH);
		front = main_helpers::safeDiff(front, slot);

		all.addPath(front);
	}

	// Spacing between pieces
	const double gap = 10.0;

	// ====================================================================
	// Piece 2: Back support leg (narrower rectangle with slot near top)
	// ====================================================================
	const double legW = W * 0.4;
	const double legH = H * qCos(qDegreesToRadians(angle));
	const double legOffsetX = W + ledge + gap;
	{
		QPainterPath leg;
		leg.addRect(legOffsetX, 0, legW, legH);

		// Slot at top of leg - matches front panel slot so they interlock
		const double legSlotX = legOffsetX + (legW - slotW) * 0.5;
		const double legSlotY = 0; // slot from top edge downward
		QPainterPath legSlot;
		legSlot.addRect(legSlotX, legSlotY, slotW, slotH);
		leg = main_helpers::safeDiff(leg, legSlot);

		all.addPath(leg);
	}

	// ====================================================================
	// Piece 3: Cross brace (Decorative style only)
	// ====================================================================
	if (decorative) {
		const double braceLen = H * 0.6;
		const double braceW = legW * 0.5;
		const double braceOffsetX = legOffsetX + legW + gap;

		QPainterPath brace;
		brace.addRect(braceOffsetX, 0, braceLen, braceW);

		// Slots at both ends of the brace for friction fit
		const double endSlotW = T + 0.1;
		const double endSlotH = braceW * 0.5;
		const double endSlotY = (braceW - endSlotH) * 0.5;

		QPainterPath leftEnd;
		leftEnd.addRect(braceOffsetX, endSlotY, endSlotW, endSlotH);
		brace = main_helpers::safeDiff(brace, leftEnd);

		QPainterPath rightEnd;
		rightEnd.addRect(braceOffsetX + braceLen - endSlotW, endSlotY, endSlotW, endSlotH);
		brace = main_helpers::safeDiff(brace, rightEnd);

		all.addPath(brace);
	}

	return all;
}

QVector<QPainterPath> EaselOverlay::generatePreviewPaths() {
	QPainterPath pieces = buildAllPieces();
	if (pieces.isEmpty()) return {};
	return {centerInWorkArea(pieces)};
}

void EaselOverlay::commitToCanvas() {
	auto *h = host();
	if (!h->hasStructuredDoc()) return;

	QPainterPath pieces = buildAllPieces();
	if (pieces.isEmpty()) return;

	laserapp::SvgDocument before = h->currentDocument();
	laserapp::SvgDocument after = h->makeGeneratorBaseDoc();
	const QVector<int> layers = h->ensureGenLayers(after, 1, QStringLiteral("Easel"));
	const int layer = layers.size() > 0 ? layers[0] : 0;

	const QRectF wa = h->hostWorkAreaRect();
	QVector<int> newIndices;

	{
		const QRectF b = pieces.boundingRect();
		const QPointF delta(wa.center().x() - b.center().x(),
							 wa.center().y() - b.center().y());
		laserapp::SvgShape shape;
		shape.type = laserapp::SvgShapeType::Path;
		shape.path = pieces;
		shape.translate = delta;
		shape.layerIndex = layer;
		shape.style.stroke = after.layers[layer].color;
		shape.style.strokeWidth = 1.0;
		shape.style.fillNone = true;
		shape.outputEnabled = true;
		newIndices.push_back(after.shapes.size());
		after.shapes.push_back(std::move(shape));
	}

	const QString styleName = styleCombo_->currentIndex() == 1
		? QStringLiteral("Decorative") : QStringLiteral("Simple");
	h->pushGeneratorCommand(QStringLiteral("Generate Easel Stand"), before, after, newIndices);
	h->showStatusMessage(QStringLiteral("%1 easel stand created: %2 x %3mm")
		.arg(styleName)
		.arg(widthSpin_->value(), 0, 'f', 1)
		.arg(heightSpin_->value(), 0, 'f', 1), 3000);
}
