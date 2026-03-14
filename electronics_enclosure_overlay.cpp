// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "electronics_enclosure_overlay.h"
#include "mainwindow.h"

#include <QCheckBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QSpinBox>
#include <QtMath>

ElectronicsEnclosureOverlay::ElectronicsEnclosureOverlay(GeneratorOverlayHost *host,
														 QWidget *canvasContainer,
														 QWidget *parent)
	: GeneratorOverlay(host, canvasContainer, parent) {}

QVector<QColor> ElectronicsEnclosureOverlay::previewColors() const {
	return {
		QColor(80, 140, 200, 220),  // box panels
		QColor(200, 120, 80, 220),  // lid (ventilation/cutouts layer)
	};
}

void ElectronicsEnclosureOverlay::buildForm(QFormLayout *form) {
	innerWidthSpin_ = new QDoubleSpinBox(this);
	innerWidthSpin_->setRange(20.0, 400.0);
	innerWidthSpin_->setDecimals(2);
	innerWidthSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Inner width:"), innerWidthSpin_);

	innerDepthSpin_ = new QDoubleSpinBox(this);
	innerDepthSpin_->setRange(20.0, 400.0);
	innerDepthSpin_->setDecimals(2);
	innerDepthSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Inner depth:"), innerDepthSpin_);

	innerHeightSpin_ = new QDoubleSpinBox(this);
	innerHeightSpin_->setRange(10.0, 200.0);
	innerHeightSpin_->setDecimals(2);
	innerHeightSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Inner height:"), innerHeightSpin_);

	thicknessSpin_ = new QDoubleSpinBox(this);
	thicknessSpin_->setRange(1.0, 12.0);
	thicknessSpin_->setDecimals(2);
	thicknessSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Thickness:"), thicknessSpin_);

	fingerWidthSpin_ = new QDoubleSpinBox(this);
	fingerWidthSpin_->setRange(3.0, 30.0);
	fingerWidthSpin_->setDecimals(2);
	fingerWidthSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Finger width:"), fingerWidthSpin_);

	screwHolesCheck_ = new QCheckBox(QStringLiteral("Screw holes"), this);
	form->addRow(QString(), screwHolesCheck_);

	screwDiameterSpin_ = new QDoubleSpinBox(this);
	screwDiameterSpin_->setRange(1.0, 8.0);
	screwDiameterSpin_->setDecimals(2);
	screwDiameterSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Screw diameter:"), screwDiameterSpin_);

	ventSlotsCheck_ = new QCheckBox(QStringLiteral("Vent slots"), this);
	form->addRow(QString(), ventSlotsCheck_);

	ventSlotCountSpin_ = new QSpinBox(this);
	ventSlotCountSpin_->setRange(2, 20);
	form->addRow(QStringLiteral("Vent slot count:"), ventSlotCountSpin_);

	usbCutoutCheck_ = new QCheckBox(QStringLiteral("USB cutout"), this);
	form->addRow(QString(), usbCutoutCheck_);

	kerfSpin_ = new QDoubleSpinBox(this);
	kerfSpin_->setRange(0.0, 1.0);
	kerfSpin_->setDecimals(3);
	kerfSpin_->setSingleStep(0.01);
	kerfSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Kerf:"), kerfSpin_);

	// Connect all controls to live preview
	connect(innerWidthSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(innerDepthSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(innerHeightSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(thicknessSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(fingerWidthSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(screwHolesCheck_, &QCheckBox::toggled,
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(screwDiameterSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(ventSlotsCheck_, &QCheckBox::toggled,
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(ventSlotCountSpin_, qOverload<int>(&QSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(usbCutoutCheck_, &QCheckBox::toggled,
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(kerfSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
}

void ElectronicsEnclosureOverlay::loadSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	innerWidthSpin_->setValue(s.value(kb + QStringLiteral("innerWidthMm"), 100.0).toDouble());
	innerDepthSpin_->setValue(s.value(kb + QStringLiteral("innerDepthMm"), 60.0).toDouble());
	innerHeightSpin_->setValue(s.value(kb + QStringLiteral("innerHeightMm"), 30.0).toDouble());
	thicknessSpin_->setValue(s.value(kb + QStringLiteral("thicknessMm"), 3.0).toDouble());
	fingerWidthSpin_->setValue(s.value(kb + QStringLiteral("fingerWidthMm"), 8.0).toDouble());
	screwHolesCheck_->setChecked(s.value(kb + QStringLiteral("screwHoles"), true).toBool());
	screwDiameterSpin_->setValue(s.value(kb + QStringLiteral("screwDiameterMm"), 3.0).toDouble());
	ventSlotsCheck_->setChecked(s.value(kb + QStringLiteral("ventSlots"), true).toBool());
	ventSlotCountSpin_->setValue(std::clamp(s.value(kb + QStringLiteral("ventSlotCount"), 6).toInt(), 2, 20));
	usbCutoutCheck_->setChecked(s.value(kb + QStringLiteral("usbCutout"), false).toBool());
	kerfSpin_->setValue(s.value(kb + QStringLiteral("kerfMm"), 0.1).toDouble());
}

void ElectronicsEnclosureOverlay::saveSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	s.setValue(kb + QStringLiteral("innerWidthMm"), innerWidthSpin_->value());
	s.setValue(kb + QStringLiteral("innerDepthMm"), innerDepthSpin_->value());
	s.setValue(kb + QStringLiteral("innerHeightMm"), innerHeightSpin_->value());
	s.setValue(kb + QStringLiteral("thicknessMm"), thicknessSpin_->value());
	s.setValue(kb + QStringLiteral("fingerWidthMm"), fingerWidthSpin_->value());
	s.setValue(kb + QStringLiteral("screwHoles"), screwHolesCheck_->isChecked());
	s.setValue(kb + QStringLiteral("screwDiameterMm"), screwDiameterSpin_->value());
	s.setValue(kb + QStringLiteral("ventSlots"), ventSlotsCheck_->isChecked());
	s.setValue(kb + QStringLiteral("ventSlotCount"), ventSlotCountSpin_->value());
	s.setValue(kb + QStringLiteral("usbCutout"), usbCutoutCheck_->isChecked());
	s.setValue(kb + QStringLiteral("kerfMm"), kerfSpin_->value());
}

// ---------------------------------------------------------------------------
// Finger-joint edge generation helpers
// ---------------------------------------------------------------------------

// Generate a finger-jointed edge path from (0,0) to (edgeLen,0).
// fingerW: desired finger width. kerf: kerf compensation.
// startsWithTab: if true, the path begins with a tab (outward); otherwise a gap.
// tabDepth: how far tabs protrude (material thickness).
// The path is returned as a series of lineTo moves starting from (0,0).
static void addFingerEdge(QPainterPath &path, double edgeLen, double fingerW,
						  double tabDepth, double kerf, bool startsWithTab) {
	if (fingerW <= 0 || edgeLen <= 0) {
		path.lineTo(edgeLen, 0);
		return;
	}

	const int numFingers = std::max(1, static_cast<int>(std::round(edgeLen / fingerW)));
	const double actualFingerW = edgeLen / numFingers;
	const double halfKerf = kerf * 0.5;

	for (int i = 0; i < numFingers; ++i) {
		const bool isTab = ((i % 2 == 0) == startsWithTab);
		const double x0 = i * actualFingerW;
		const double x1 = (i + 1) * actualFingerW;

		if (isTab) {
			// Tab protrudes outward (negative y for top edge convention)
			path.lineTo(x0 + halfKerf, 0);
			path.lineTo(x0 + halfKerf, -tabDepth);
			path.lineTo(x1 - halfKerf, -tabDepth);
			path.lineTo(x1 - halfKerf, 0);
		} else {
			// Gap (just a straight segment along the edge)
			path.lineTo(x1, 0);
		}
	}
}

// Build a rectangular panel with optional finger joints on each edge.
// w, h: outer dimensions of the panel.
// t: material thickness (tab depth).
// fingerW, kerf: finger joint parameters.
// topFingers, rightFingers, bottomFingers, leftFingers: whether each edge
// has finger joints (true) or is a plain straight edge (false).
// topStartsTab, rightStartsTab, bottomStartsTab, leftStartsTab: whether
// each finger edge begins with a tab or a gap.
static QPainterPath makePanel(double w, double h, double t,
							  double fingerW, double kerf,
							  bool topFingers, bool rightFingers,
							  bool bottomFingers, bool leftFingers,
							  bool topStartsTab, bool rightStartsTab,
							  bool bottomStartsTab, bool leftStartsTab) {
	QPainterPath panel;
	panel.moveTo(0, 0);

	// Top edge: left to right at y=0
	if (topFingers) {
		QPainterPath edge;
		edge.moveTo(0, 0);
		addFingerEdge(edge, w, fingerW, t, kerf, topStartsTab);
		// Fingers go to -tabDepth (upward), so we use them as-is for the top edge
		panel.addPath(edge);
	} else {
		panel.lineTo(w, 0);
	}

	// Right edge: top to bottom. We build it along x-axis then rotate/translate.
	if (rightFingers) {
		QPainterPath edge;
		edge.moveTo(0, 0);
		addFingerEdge(edge, h, fingerW, t, kerf, rightStartsTab);
		// Rotate 90 degrees clockwise and translate to (w, 0)
		QTransform tr;
		tr.translate(w, 0);
		tr.rotate(90);
		panel.addPath(tr.map(edge));
	} else {
		panel.lineTo(w, h);
	}

	// Bottom edge: right to left at y=h
	if (bottomFingers) {
		QPainterPath edge;
		edge.moveTo(0, 0);
		addFingerEdge(edge, w, fingerW, t, kerf, bottomStartsTab);
		// Rotate 180 degrees and translate to (w, h)
		QTransform tr;
		tr.translate(w, h);
		tr.rotate(180);
		panel.addPath(tr.map(edge));
	} else {
		panel.lineTo(0, h);
	}

	// Left edge: bottom to top
	if (leftFingers) {
		QPainterPath edge;
		edge.moveTo(0, 0);
		addFingerEdge(edge, h, fingerW, t, kerf, leftStartsTab);
		// Rotate 270 degrees (or -90) and translate to (0, h)
		QTransform tr;
		tr.translate(0, h);
		tr.rotate(270);
		panel.addPath(tr.map(edge));
	} else {
		panel.lineTo(0, 0);
	}

	panel.closeSubpath();
	return panel;
}

// Add a circle (drill hole) centered at (cx, cy) with the given diameter.
static void addHole(QPainterPath &path, double cx, double cy, double diameter) {
	const double r = diameter * 0.5;
	path.addEllipse(QPointF(cx, cy), r, r);
}

// Add a rectangular slot cutout at position (x, y) with given width and height.
static void addSlot(QPainterPath &path, double x, double y, double slotW, double slotH) {
	path.addRect(x, y, slotW, slotH);
}

// Build all enclosure pieces arranged flat with spacing.
// Returns two paths: [0] = box panels, [1] = lid.
static QVector<QPainterPath> buildEnclosurePieces(
	double innerW, double innerD, double innerH,
	double t, double fingerW, double kerf,
	bool screwHoles, double screwDia,
	bool ventSlots, int ventCount,
	bool usbCutout) {

	// Outer dimensions of the box (the panels' overall sizes)
	const double outerW = innerW + 2.0 * t; // front/back wall width
	const double outerD = innerD + 2.0 * t; // side wall width
	const double wallH = innerH;             // wall height (no top/bottom thickness in height)

	const double gap = 5.0; // spacing between pieces in layout

	QPainterPath boxPanels;  // layer 1: walls + bottom
	QPainterPath lidPath;    // layer 2: lid

	double cursorX = 0.0;

	// ---------------------------------------------------------------
	// Bottom panel: outerW x outerD
	// Finger joints on all 4 edges (tabs that mate with the wall bottoms).
	// Tabs start on bottom panel edges so walls have corresponding gaps.
	// ---------------------------------------------------------------
	{
		QPainterPath bottom = makePanel(outerW, outerD, t, fingerW, kerf,
										true, true, true, true,   // all edges have fingers
										true, true, true, true);  // all start with tab
		bottom.translate(cursorX, 0);

		// Screw holes: 4 mounting holes for PCB standoffs near the corners
		if (screwHoles) {
			const double inset = t + 5.0; // inset from outer edge
			addHole(bottom, cursorX + inset, inset, screwDia);
			addHole(bottom, cursorX + outerW - inset, inset, screwDia);
			addHole(bottom, cursorX + inset, outerD - inset, screwDia);
			addHole(bottom, cursorX + outerW - inset, outerD - inset, screwDia);
		}

		boxPanels.addPath(bottom);
		cursorX += outerW + gap;
	}

	// ---------------------------------------------------------------
	// Front wall: outerW x wallH
	// Bottom edge: finger joints (gaps to mate with bottom panel tabs).
	// Left/right edges: finger joints (tabs to mate with side walls).
	// Top edge: plain (lid sits on top).
	// ---------------------------------------------------------------
	{
		QPainterPath front = makePanel(outerW, wallH, t, fingerW, kerf,
									   false, false, true, false,  // only bottom has fingers
									   false, false, false, false);
		// Left/right edges get fingers for corner joints
		QPainterPath frontFull = makePanel(outerW, wallH, t, fingerW, kerf,
										   false, true, true, true,
										   false, true, false, false);
		frontFull.translate(cursorX, 0);
		boxPanels.addPath(frontFull);
		cursorX += outerW + gap;
	}

	// ---------------------------------------------------------------
	// Back wall: outerW x wallH
	// Same as front wall but with optional USB cutout.
	// ---------------------------------------------------------------
	{
		QPainterPath back = makePanel(outerW, wallH, t, fingerW, kerf,
									  false, true, true, true,
									  false, false, false, true);
		back.translate(cursorX, 0);

		// USB cutout: 12 x 6 mm opening, centered horizontally, near the bottom
		if (usbCutout) {
			const double usbW = 12.0;
			const double usbH = 6.0;
			const double usbX = cursorX + (outerW - usbW) * 0.5;
			const double usbY = wallH - usbH - t; // near the bottom, above the finger joints
			addSlot(back, usbX, usbY, usbW, usbH);
		}

		boxPanels.addPath(back);
		cursorX += outerW + gap;
	}

	// ---------------------------------------------------------------
	// Left side wall: innerD x wallH (fits between front and back)
	// Bottom edge: finger joints (gaps to mate with bottom panel).
	// Left/right edges: finger joints (gaps to mate with front/back walls).
	// Top edge: plain.
	// ---------------------------------------------------------------
	{
		QPainterPath leftWall = makePanel(innerD, wallH, t, fingerW, kerf,
										  false, true, true, true,
										  false, false, true, false);
		leftWall.translate(cursorX, 0);

		// Vent slots on left side wall
		if (ventSlots && ventCount > 0) {
			const double slotW = 2.0;
			const double margin = t + 4.0;
			const double availH = wallH - 2.0 * margin;
			const double slotH = availH * 0.6;
			const double slotY = (wallH - slotH) * 0.5;
			const double availW = innerD - 2.0 * margin;
			const double spacing = availW / (ventCount + 1);

			for (int i = 0; i < ventCount; ++i) {
				const double sx = cursorX + margin + spacing * (i + 1) - slotW * 0.5;
				addSlot(leftWall, sx, slotY, slotW, slotH);
			}
		}

		boxPanels.addPath(leftWall);
		cursorX += innerD + gap;
	}

	// ---------------------------------------------------------------
	// Right side wall: innerD x wallH
	// Mirror of left side wall.
	// ---------------------------------------------------------------
	{
		QPainterPath rightWall = makePanel(innerD, wallH, t, fingerW, kerf,
										   false, true, true, true,
										   false, true, true, true);
		rightWall.translate(cursorX, 0);

		// Vent slots on right side wall
		if (ventSlots && ventCount > 0) {
			const double slotW = 2.0;
			const double margin = t + 4.0;
			const double availH = wallH - 2.0 * margin;
			const double slotH = availH * 0.6;
			const double slotY = (wallH - slotH) * 0.5;
			const double availW = innerD - 2.0 * margin;
			const double spacing = availW / (ventCount + 1);

			for (int i = 0; i < ventCount; ++i) {
				const double sx = cursorX + margin + spacing * (i + 1) - slotW * 0.5;
				addSlot(rightWall, sx, slotY, slotW, slotH);
			}
		}

		boxPanels.addPath(rightWall);
		cursorX += innerD + gap;
	}

	// ---------------------------------------------------------------
	// Lid (top panel): outerW x outerD
	// The lid sits on top with small alignment tabs (2mm inset notches)
	// on each edge. It is a separate piece for easy identification (layer 2).
	// ---------------------------------------------------------------
	{
		// Simple rectangular lid with alignment tab notches
		QPainterPath lid;
		lid.addRect(cursorX, 0, outerW, outerD);

		// Alignment tab notches: small rectangular notches on each edge center
		const double tabLen = 10.0;                   // notch length along edge
		const double tabInset = 2.0;                  // how far notch extends inward
		// Top edge notch
		{
			const double nx = cursorX + (outerW - tabLen) * 0.5;
			lid.addRect(nx, 0, tabLen, tabInset);
		}
		// Bottom edge notch
		{
			const double nx = cursorX + (outerW - tabLen) * 0.5;
			lid.addRect(nx, outerD - tabInset, tabLen, tabInset);
		}
		// Left edge notch
		{
			const double ny = (outerD - tabLen) * 0.5;
			lid.addRect(cursorX, ny, tabInset, tabLen);
		}
		// Right edge notch
		{
			const double ny = (outerD - tabLen) * 0.5;
			lid.addRect(cursorX + outerW - tabInset, ny, tabInset, tabLen);
		}

		// Screw holes in lid corners for securing
		if (screwHoles) {
			const double inset = t + 5.0;
			addHole(lid, cursorX + inset, inset, screwDia);
			addHole(lid, cursorX + outerW - inset, inset, screwDia);
			addHole(lid, cursorX + inset, outerD - inset, screwDia);
			addHole(lid, cursorX + outerW - inset, outerD - inset, screwDia);
		}

		lidPath.addPath(lid);
	}

	return {boxPanels, lidPath};
}

QVector<QPainterPath> ElectronicsEnclosureOverlay::generatePreviewPaths() {
	auto pieces = buildEnclosurePieces(
		innerWidthSpin_->value(), innerDepthSpin_->value(), innerHeightSpin_->value(),
		thicknessSpin_->value(), fingerWidthSpin_->value(), kerfSpin_->value(),
		screwHolesCheck_->isChecked(), screwDiameterSpin_->value(),
		ventSlotsCheck_->isChecked(), ventSlotCountSpin_->value(),
		usbCutoutCheck_->isChecked());

	if (pieces.isEmpty()) return {};

	// Combine all into a single bounding rect for centering
	QPainterPath combined;
	for (const auto &p : pieces)
		combined.addPath(p);

	if (combined.isEmpty()) return {};

	const QRectF wa = host()->hostWorkAreaRect();
	const QRectF b = combined.boundingRect();
	const QPointF delta(wa.center().x() - b.center().x(),
						wa.center().y() - b.center().y());

	QVector<QPainterPath> result;
	for (auto &p : pieces) {
		p.translate(delta);
		result.push_back(p);
	}
	return result;
}

void ElectronicsEnclosureOverlay::commitToCanvas() {
	auto *h = host();
	if (!h->hasStructuredDoc()) return;

	auto pieces = buildEnclosurePieces(
		innerWidthSpin_->value(), innerDepthSpin_->value(), innerHeightSpin_->value(),
		thicknessSpin_->value(), fingerWidthSpin_->value(), kerfSpin_->value(),
		screwHolesCheck_->isChecked(), screwDiameterSpin_->value(),
		ventSlotsCheck_->isChecked(), ventSlotCountSpin_->value(),
		usbCutoutCheck_->isChecked());

	if (pieces.size() < 2) return;

	laserapp::SvgDocument before = h->currentDocument();
	laserapp::SvgDocument after = h->makeGeneratorBaseDoc();
	const QVector<int> layers = h->ensureGenLayers(after, 2, QStringLiteral("Enclosure"));

	const QRectF wa = h->hostWorkAreaRect();

	// Compute combined bounding rect for centering
	QPainterPath combined;
	for (const auto &p : pieces)
		combined.addPath(p);
	const QRectF b = combined.boundingRect();
	const QPointF delta(wa.center().x() - b.center().x(),
						wa.center().y() - b.center().y());

	QVector<int> newIndices;

	// Layer 0: box panels (walls + bottom)
	{
		laserapp::SvgShape shape;
		shape.type = laserapp::SvgShapeType::Path;
		shape.path = pieces[0];
		shape.translate = delta;
		shape.layerIndex = layers[0];
		shape.style.stroke = after.layers[layers[0]].color;
		shape.style.strokeWidth = 1.0;
		shape.style.fillNone = true;
		shape.outputEnabled = true;
		newIndices.push_back(after.shapes.size());
		after.shapes.push_back(std::move(shape));
	}

	// Layer 1: lid (ventilation/cutouts)
	{
		laserapp::SvgShape shape;
		shape.type = laserapp::SvgShapeType::Path;
		shape.path = pieces[1];
		shape.translate = delta;
		shape.layerIndex = layers[1];
		shape.style.stroke = after.layers[layers[1]].color;
		shape.style.strokeWidth = 1.0;
		shape.style.fillNone = true;
		shape.outputEnabled = true;
		newIndices.push_back(after.shapes.size());
		after.shapes.push_back(std::move(shape));
	}

	h->pushGeneratorCommand(QStringLiteral("Generate Electronics Enclosure"), before, after, newIndices);
	h->showStatusMessage(QStringLiteral("Electronics enclosure created: %1\u00d7%2\u00d7%3 mm (inner).")
		.arg(innerWidthSpin_->value(), 0, 'f', 1)
		.arg(innerDepthSpin_->value(), 0, 'f', 1)
		.arg(innerHeightSpin_->value(), 0, 'f', 1), 4000);
}
