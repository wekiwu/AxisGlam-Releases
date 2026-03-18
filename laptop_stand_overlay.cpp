// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "laptop_stand_overlay.h"
#include "main_helpers.h"
#include "mainwindow.h"

#include <QCheckBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QSpinBox>
#include <QtMath>

LaptopStandOverlay::LaptopStandOverlay(GeneratorOverlayHost *host,
										QWidget *canvasContainer,
										QWidget *parent)
	: GeneratorOverlay(host, canvasContainer, parent) {}

void LaptopStandOverlay::buildForm(QFormLayout *form) {
	deviceWidthSpin_ = new QDoubleSpinBox(this);
	deviceWidthSpin_->setRange(200.0, 500.0);
	deviceWidthSpin_->setDecimals(1);
	deviceWidthSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Device width:"), deviceWidthSpin_);

	riserHeightSpin_ = new QDoubleSpinBox(this);
	riserHeightSpin_->setRange(30.0, 200.0);
	riserHeightSpin_->setDecimals(1);
	riserHeightSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Riser height:"), riserHeightSpin_);

	depthSpin_ = new QDoubleSpinBox(this);
	depthSpin_->setRange(100.0, 400.0);
	depthSpin_->setDecimals(1);
	depthSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Depth:"), depthSpin_);

	thicknessSpin_ = new QDoubleSpinBox(this);
	thicknessSpin_->setRange(2.0, 12.0);
	thicknessSpin_->setDecimals(1);
	thicknessSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Material thickness:"), thicknessSpin_);

	ventSlotsCheck_ = new QCheckBox(QStringLiteral("Vent slots"), this);
	form->addRow(QString(), ventSlotsCheck_);

	ventCountSpin_ = new QSpinBox(this);
	ventCountSpin_->setRange(3, 15);
	ventCountSpin_->setEnabled(false);
	form->addRow(QStringLiteral("Vent count:"), ventCountSpin_);

	kerfSpin_ = new QDoubleSpinBox(this);
	kerfSpin_->setRange(0.0, 1.0);
	kerfSpin_->setDecimals(2);
	kerfSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Kerf:"), kerfSpin_);

	connect(deviceWidthSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(riserHeightSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(depthSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(thicknessSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(ventSlotsCheck_, &QCheckBox::toggled,
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(ventCountSpin_, qOverload<int>(&QSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(kerfSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);

	connect(ventSlotsCheck_, &QCheckBox::toggled,
			ventCountSpin_, &QWidget::setEnabled);
}

void LaptopStandOverlay::loadSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	deviceWidthSpin_->setValue(s.value(kb + QStringLiteral("deviceWidthMm"), 340.0).toDouble());
	riserHeightSpin_->setValue(s.value(kb + QStringLiteral("riserHeightMm"), 80.0).toDouble());
	depthSpin_->setValue(s.value(kb + QStringLiteral("depthMm"), 250.0).toDouble());
	thicknessSpin_->setValue(s.value(kb + QStringLiteral("thicknessMm"), 5.0).toDouble());
	ventSlotsCheck_->setChecked(s.value(kb + QStringLiteral("ventSlots"), true).toBool());
	ventCountSpin_->setValue(s.value(kb + QStringLiteral("ventCount"), 5).toInt());
	kerfSpin_->setValue(s.value(kb + QStringLiteral("kerfMm"), 0.10).toDouble());
}

void LaptopStandOverlay::saveSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	s.setValue(kb + QStringLiteral("deviceWidthMm"), deviceWidthSpin_->value());
	s.setValue(kb + QStringLiteral("riserHeightMm"), riserHeightSpin_->value());
	s.setValue(kb + QStringLiteral("depthMm"), depthSpin_->value());
	s.setValue(kb + QStringLiteral("thicknessMm"), thicknessSpin_->value());
	s.setValue(kb + QStringLiteral("ventSlots"), ventSlotsCheck_->isChecked());
	s.setValue(kb + QStringLiteral("ventCount"), ventCountSpin_->value());
	s.setValue(kb + QStringLiteral("kerfMm"), kerfSpin_->value());
}

// ---------------------------------------------------------------------------
// Geometry helpers
// ---------------------------------------------------------------------------

// Build a single side panel path.
//
// The side panel is a bridge/arch shape: a flat platform at the top
// (where the laptop rests) supported by two legs (front and back).
// The legs connect to the platform with smooth quadratic curves.
//
// Cross-lap slots are cut into the side panel at front, middle, and back
// positions so the cross braces interlock.
//
// If ventSlots is true, parallel rectangular vent cuts are placed in the
// top platform area between the front and back brace slot positions.
//
// Layout (side view, not to scale):
//
//   platform top edge
//   _______________________________________
//  |  [vent] [vent] [vent] [vent] [vent]   |  <- platform (thickness tall)
//  |_______________________________________|
//  |    |          |           |            |
//  |    | slot_f   | slot_m    | slot_b     |  <- cross-lap slot positions
//  |    |          |           |            |
//  | leg_front                      leg_back|
//  |____|          |           |        ____|
//       |__________|___________|________|      <- desk level
//
//  The curves connect leg tops to platform undersides smoothly.

static QPainterPath makeSidePanel(double depth, double riserHeight,
								   double thickness, double kerf,
								   bool ventSlots, int ventCount) {
	// Leg dimensions
	const double legWidth = depth * 0.15;
	const double legHeight = riserHeight;
	const double platformThickness = thickness;
	const double totalHeight = legHeight + platformThickness;

	// Curve radius for the smooth transition between legs and platform underside
	const double curveR = qMin(legHeight * 0.35, legWidth * 0.8);

	// Cross-lap slot dimensions: slots are cut downward from the bottom
	// of the side panel (desk level) into the legs/arch area.
	// Brace thickness + kerf for width, half of legHeight for depth.
	const double slotW = thickness + kerf;
	const double slotDepth = legHeight * 0.5;

	// Brace slot X positions (centered at front, middle, back)
	const double braceXFront = legWidth * 0.5;
	const double braceXMid = depth * 0.5;
	const double braceXBack = depth - legWidth * 0.5;
	const double braceSlotPositions[3] = {braceXFront, braceXMid, braceXBack};

	// ---------------------------------------------------------------
	// Build the outer profile of the side panel.
	// We trace clockwise starting from the bottom-left corner.
	// ---------------------------------------------------------------
	QPainterPath panel;

	// Start at bottom-left (front foot, desk level)
	panel.moveTo(0.0, 0.0);

	// Front leg: go up to the platform underside
	panel.lineTo(0.0, legHeight);

	// Left edge of platform: go up to the platform top
	panel.lineTo(0.0, totalHeight);

	// Platform top: straight across the full depth
	panel.lineTo(depth, totalHeight);

	// Right edge of platform: go down to platform underside
	panel.lineTo(depth, legHeight);

	// Back leg: go down to desk level
	panel.lineTo(depth, 0.0);

	// Back leg foot: go inward to inner edge of back leg
	panel.lineTo(depth - legWidth, 0.0);

	// Inner edge of back leg: go up with a smooth curve into the arch
	panel.lineTo(depth - legWidth, legHeight - curveR);
	panel.quadTo(depth - legWidth, legHeight,
				 depth - legWidth - curveR, legHeight);

	// Arch underside: go across to front leg inner curve
	panel.lineTo(legWidth + curveR, legHeight);
	panel.quadTo(legWidth, legHeight,
				 legWidth, legHeight - curveR);

	// Inner edge of front leg: go down to desk level
	panel.lineTo(legWidth, 0.0);

	// Close back to start
	panel.closeSubpath();

	// ---------------------------------------------------------------
	// Cut 3 cross-lap slots from the bottom edge upward.
	// Each slot is a rectangle centered on the brace X position.
	// ---------------------------------------------------------------
	for (int i = 0; i < 3; ++i) {
		const double cx = braceSlotPositions[i];
		const double sx = cx - slotW * 0.5;

		QPainterPath slot;
		slot.addRect(sx, 0.0, slotW, slotDepth);
		panel = main_helpers::safeDiff(panel, slot);
	}

	// ---------------------------------------------------------------
	// Vent slots: cut into the platform area if enabled.
	// Evenly spaced between front and back brace slots, in the
	// platform region (between legHeight and totalHeight).
	// ---------------------------------------------------------------
	if (ventSlots && ventCount > 0) {
		const double ventMargin = legWidth * 1.2;
		const double ventRegionStart = ventMargin;
		const double ventRegionEnd = depth - ventMargin;
		const double ventRegionWidth = ventRegionEnd - ventRegionStart;

		if (ventRegionWidth > 0.0) {
			const double ventSlotWidth = qMax(2.0, ventRegionWidth / (ventCount * 2.5));
			const double ventSpacing = ventRegionWidth / ventCount;
			const double ventSlotHeight = platformThickness * 0.6;
			const double ventY = legHeight + (platformThickness - ventSlotHeight) * 0.5;

			for (int v = 0; v < ventCount; ++v) {
				const double vx = ventRegionStart + ventSpacing * (v + 0.5) - ventSlotWidth * 0.5;
				QPainterPath ventSlot;
				ventSlot.addRect(vx, ventY, ventSlotWidth, ventSlotHeight);
				panel = main_helpers::safeDiff(panel, ventSlot);
			}
		}
	}

	return panel;
}

// Build a single cross brace.
//
// A cross brace is a rectangle of dimensions (width x braceHeight) with
// cross-lap tabs protruding downward at each end. The tabs interlock with
// the slots in the side panels.
//
//    _______________________________________________
//   |                                               |
//   |                brace body                     |
//   |___|                                       |___|
//       |  tab_left                   tab_right |
//       |___|                              |____|
//
// Tab width = thickness (of side panel material).
// Tab height = half of riserHeight (matching the slot depth in side panels).

static QPainterPath makeCrossBrace(double width, double riserHeight,
									double thickness, double kerf) {
	const double braceHeight = riserHeight * 0.3;
	const double tabW = thickness - kerf;
	const double tabH = riserHeight * 0.5;

	QPainterPath brace;

	// Trace clockwise from top-left of brace body
	brace.moveTo(0.0, tabH + braceHeight);           // top-left
	brace.lineTo(width, tabH + braceHeight);          // top-right
	brace.lineTo(width, tabH);                        // right edge body bottom
	brace.lineTo(width, 0.0);                         // right tab bottom-right (full extent)
	brace.lineTo(width - tabW, 0.0);                  // right tab bottom-left
	brace.lineTo(width - tabW, tabH);                 // right tab top (body level)
	brace.lineTo(tabW, tabH);                         // body bottom across to left tab
	brace.lineTo(tabW, 0.0);                          // left tab bottom-right
	brace.lineTo(0.0, 0.0);                           // left tab bottom-left
	brace.closeSubpath();                              // left edge up to top-left

	return brace;
}

// Build all laptop stand pieces laid out flat with gaps between them.
// Returns a combined QPainterPath with:
//   - 2 side panels (identical)
//   - 3 cross braces (identical)
// Each piece is offset so they don't overlap.

static QPainterPath makeStandPieces(double deviceWidth, double riserHeight,
									 double depth, double thickness,
									 bool ventSlots, int ventCount,
									 double kerf) {
	const double gap = 5.0;

	// Build one side panel
	QPainterPath sidePanel = makeSidePanel(depth, riserHeight, thickness,
											kerf, ventSlots, ventCount);
	const QRectF sideBounds = sidePanel.boundingRect();

	// Side panel 1: at origin
	QPainterPath allPieces;
	allPieces.addPath(sidePanel);

	// Side panel 2: offset below the first
	QPainterPath sidePanel2 = sidePanel.translated(0.0, sideBounds.height() + gap);
	allPieces.addPath(sidePanel2);

	// Build one cross brace
	QPainterPath brace = makeCrossBrace(deviceWidth, riserHeight, thickness, kerf);
	const QRectF braceBounds = brace.boundingRect();

	// Position braces to the right of the side panels
	const double braceStartX = sideBounds.width() + gap;
	const double braceStartY = 0.0;

	for (int i = 0; i < 3; ++i) {
		QPainterPath braceI = brace.translated(
			braceStartX,
			braceStartY + i * (braceBounds.height() + gap));
		allPieces.addPath(braceI);
	}

	return allPieces;
}

QVector<QPainterPath> LaptopStandOverlay::generatePreviewPaths() {
	QPainterPath pp = makeStandPieces(
		deviceWidthSpin_->value(), riserHeightSpin_->value(),
		depthSpin_->value(), thicknessSpin_->value(),
		ventSlotsCheck_->isChecked(), ventCountSpin_->value(),
		kerfSpin_->value());

	if (pp.isEmpty()) return {};
	return {centerInWorkArea(pp)};
}

void LaptopStandOverlay::commitToCanvas() {
	auto *h = host();
	if (!h->hasStructuredDoc()) return;

	laserapp::SvgDocument before = h->currentDocument();
	laserapp::SvgDocument after = h->makeGeneratorBaseDoc();
	const QVector<int> layers = h->ensureGenLayers(after, 1, QStringLiteral("LaptopStand"));
	const int layerIdx = layers.isEmpty() ? 0 : layers[0];
	const QColor c = after.layers[layerIdx].color;

	QPainterPath pp = makeStandPieces(
		deviceWidthSpin_->value(), riserHeightSpin_->value(),
		depthSpin_->value(), thicknessSpin_->value(),
		ventSlotsCheck_->isChecked(), ventCountSpin_->value(),
		kerfSpin_->value());

	const QRectF wa = h->hostWorkAreaRect();
	const QRectF b = pp.boundingRect();
	const QPointF delta(wa.center().x() - b.center().x(),
						wa.center().y() - b.center().y());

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

	h->pushGeneratorCommand(QStringLiteral("Generate Laptop Stand"), before, after, newIndices);
	h->showStatusMessage(QStringLiteral("Laptop stand created: %1 mm wide, %2 mm high, %3 mm deep")
		.arg(deviceWidthSpin_->value(), 0, 'f', 1)
		.arg(riserHeightSpin_->value(), 0, 'f', 1)
		.arg(depthSpin_->value(), 0, 'f', 1), 3000);
}
