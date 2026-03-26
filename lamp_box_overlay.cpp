// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "lamp_box_overlay.h"
#include "mainwindow.h"

#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QSpinBox>
#include <QtMath>
#include <cmath>

// ---------------------------------------------------------------------------
// Geometry helpers
// ---------------------------------------------------------------------------

/// Number of side panels for each cross-section shape.
static int sidesForShape(int shapeType) {
	switch (shapeType) {
	case 0: return 4; // Square
	case 1: return 3; // Triangle
	case 2: return 6; // Hexagon
	default: return 4;
	}
}

/// Build a regular polygon centred at the origin with the given number of
/// sides and side length.  The square (4 sides) is produced axis-aligned so
/// that each edge maps directly to a flat side panel.
static QPainterPath makePolygonPath(int sides, double sideLength) {
	QPainterPath p;
	if (sides == 4) {
		const double half = sideLength / 2.0;
		p.addRect(-half, -half, sideLength, sideLength);
		return p;
	}
	const double R = sideLength / (2.0 * std::sin(M_PI / sides));
	for (int i = 0; i < sides; ++i) {
		const double angle = 2.0 * M_PI * i / sides - M_PI / 2.0;
		const QPointF pt(R * std::cos(angle), R * std::sin(angle));
		if (i == 0)
			p.moveTo(pt);
		else
			p.lineTo(pt);
	}
	p.closeSubpath();
	return p;
}

/// Build the outline of one side panel (width x height) with finger joints on
/// both vertical edges.
///
/// Right edge: tabs protrude outward (+x) by @a thickness at even finger
///             positions.
/// Left edge:  slots indent inward  (+x) by @a thickness at even finger
///             positions, creating matching receptacles for the adjacent
///             panel's right-edge tabs.
static QPainterPath makeSidePanelOutline(double w, double h,
										 double thickness, double fingerW) {
	int nf = std::max(3, static_cast<int>(std::round(h / fingerW)));
	if (nf % 2 == 0) ++nf; // keep odd for symmetry
	const double fh = h / nf;

	QPainterPath p;
	p.moveTo(0.0, 0.0);

	// --- top edge (straight) ---
	p.lineTo(w, 0.0);

	// --- right edge (downward) -- tabs at even positions protrude right ---
	for (int i = 0; i < nf; ++i) {
		const double y0 = i * fh;
		const double y1 = (i + 1) * fh;
		if (i % 2 == 0) {
			p.lineTo(w + thickness, y0);
			p.lineTo(w + thickness, y1);
			p.lineTo(w, y1);
		} else {
			p.lineTo(w, y1);
		}
	}

	// --- bottom edge (straight, right to left) ---
	p.lineTo(0.0, h);

	// --- left edge (upward) -- slots at even positions indent inward ---
	for (int i = nf - 1; i >= 0; --i) {
		const double y0 = i * fh;
		const double y1 = (i + 1) * fh;
		if (i % 2 == 0) {
			p.lineTo(thickness, y1);
			p.lineTo(thickness, y0);
			p.lineTo(0.0, y0);
		} else {
			p.lineTo(0.0, y0);
		}
	}

	p.closeSubpath();
	return p;
}

// ---------------------------------------------------------------------------
// Decorative-pattern helpers -- each adds closed sub-paths to @a path
// ---------------------------------------------------------------------------

/// Grid of small diamonds (rotated squares).
static void addGeometricGrid(QPainterPath &path,
							 double ox, double oy, double w, double h,
							 int density) {
	const int cols = density;
	const int rows = std::max(1, static_cast<int>(std::round(cols * h / w)));
	const double cellW = w / cols;
	const double cellH = h / rows;
	const double half = std::min(cellW, cellH) * 0.30;
	if (half < 1.0) return;

	for (int r = 0; r < rows; ++r) {
		for (int c = 0; c < cols; ++c) {
			const double cx = ox + (c + 0.5) * cellW;
			const double cy = oy + (r + 0.5) * cellH;
			QPainterPath diamond;
			diamond.moveTo(cx, cy - half);
			diamond.lineTo(cx + half, cy);
			diamond.lineTo(cx, cy + half);
			diamond.lineTo(cx - half, cy);
			diamond.closeSubpath();
			path.addPath(diamond);
		}
	}
}

/// Array of circles with slight size variation.
static void addCirclesPattern(QPainterPath &path,
							  double ox, double oy, double w, double h,
							  int density) {
	const int cols = density;
	const int rows = std::max(1, static_cast<int>(std::round(cols * h / w)));
	const double cellW = w / cols;
	const double cellH = h / rows;
	const double maxR = std::min(cellW, cellH) * 0.35;
	if (maxR < 1.0) return;

	for (int r = 0; r < rows; ++r) {
		for (int c = 0; c < cols; ++c) {
			const double cx = ox + (c + 0.5) * cellW;
			const double cy = oy + (r + 0.5) * cellH;
			const double variation = 0.6 + 0.4 * (((r + c) % 3) / 2.0);
			const double radius = maxR * variation;
			path.addEllipse(QPointF(cx, cy), radius, radius);
		}
	}
}

/// Array of five-pointed star cutouts.
static void addStarsPattern(QPainterPath &path,
							double ox, double oy, double w, double h,
							int density) {
	const int cols = density;
	const int rows = std::max(1, static_cast<int>(std::round(cols * h / w)));
	const double cellW = w / cols;
	const double cellH = h / rows;
	const double outerR = std::min(cellW, cellH) * 0.35;
	const double innerR = outerR * 0.40;
	if (outerR < 1.5) return;

	for (int r = 0; r < rows; ++r) {
		for (int c = 0; c < cols; ++c) {
			const double cx = ox + (c + 0.5) * cellW;
			const double cy = oy + (r + 0.5) * cellH;
			QPainterPath star;
			for (int k = 0; k < 10; ++k) {
				const double angle = M_PI * k / 5.0 - M_PI / 2.0;
				const double rad = (k % 2 == 0) ? outerR : innerR;
				const double px = cx + rad * std::cos(angle);
				const double py = cy + rad * std::sin(angle);
				if (k == 0) star.moveTo(px, py);
				else        star.lineTo(px, py);
			}
			star.closeSubpath();
			path.addPath(star);
		}
	}
}

/// Parallel vertical rectangular slots.
static void addVerticalSlits(QPainterPath &path,
							 double ox, double oy, double w, double h,
							 int density) {
	const int count = density;
	const double spacing = w / (count + 1);
	const double slitW = std::min(3.0, spacing * 0.30);
	const double slitH = h * 0.75;
	const double sy = oy + (h - slitH) * 0.5;
	if (slitW < 0.8 || slitH < 3.0) return;

	for (int i = 0; i < count; ++i) {
		const double sx = ox + spacing * (i + 1) - slitW * 0.5;
		path.addRect(sx, sy, slitW, slitH);
	}
}

/// Dispatch to the correct pattern generator.  Adds an internal margin so
/// pattern elements stay away from the panel edges.
static void addPattern(QPainterPath &path,
					   double ox, double oy, double w, double h,
					   int patternType, int density) {
	const double margin = std::min(5.0, std::min(w, h) * 0.10);
	const double ix = ox + margin;
	const double iy = oy + margin;
	const double iw = w - 2.0 * margin;
	const double ih = h - 2.0 * margin;
	if (iw < 6.0 || ih < 6.0) return;

	switch (patternType) {
	case 0: addGeometricGrid(path, ix, iy, iw, ih, density); break;
	case 1: addCirclesPattern(path, ix, iy, iw, ih, density); break;
	case 2: addStarsPattern(path, ix, iy, iw, ih, density);   break;
	case 3: addVerticalSlits(path, ix, iy, iw, ih, density);  break;
	}
}

// ---------------------------------------------------------------------------
// Full lamp-box piece builder
// ---------------------------------------------------------------------------

/// Build all flat-layout pieces for the lamp box.
/// Returns two paths:
///   [0] = structure  (top + bottom polygonal panels)
///   [1] = decorative (side panels with finger joints and pattern cutouts)
static QVector<QPainterPath> buildLampBoxPieces(
	double width, double height, double thickness,
	int shapeType, int patternType, int density,
	double bulbHoleDia, double fingerW) {

	const double gap = 5.0;
	const int numSides = sidesForShape(shapeType);

	double cursorX = 0.0;

	// ----- Top panel (structure) -- polygon with centre bulb hole ----------
	QPainterPath topPanel = makePolygonPath(numSides, width);
	topPanel.addEllipse(QPointF(0, 0), bulbHoleDia / 2.0, bulbHoleDia / 2.0);

	const QRectF topBounds = topPanel.boundingRect();
	topPanel.translate(-topBounds.left(), -topBounds.top());
	cursorX += topBounds.width() + gap;

	// ----- Bottom panel (structure) -- solid polygon with small vent holes --
	QPainterPath bottomPanel = makePolygonPath(numSides, width);

	const double ventR = 1.5;
	const double ventDist = std::min(width * 0.15,
									 width / 2.0 - ventR - 2.0);
	if (ventDist > ventR) {
		for (int i = 0; i < 4; ++i) {
			const double angle = 2.0 * M_PI * i / 4.0 + M_PI / 4.0;
			bottomPanel.addEllipse(
				QPointF(ventDist * std::cos(angle),
						ventDist * std::sin(angle)),
				ventR, ventR);
		}
	}

	const QRectF bottomBounds = bottomPanel.boundingRect();
	bottomPanel.translate(cursorX - bottomBounds.left(),
						  -bottomBounds.top());
	cursorX += bottomBounds.width() + gap;

	QPainterPath structurePath;
	structurePath.addPath(topPanel);
	structurePath.addPath(bottomPanel);

	// ----- Side panels (decorative) -- rectangles + fingers + pattern ------
	QPainterPath decorativePath;

	for (int i = 0; i < numSides; ++i) {
		QPainterPath panel = makeSidePanelOutline(width, height,
												  thickness, fingerW);

		// Pattern occupies the area between the finger-joint zones.
		const double safeX = thickness + 2.0;
		const double safeY = 3.0;
		const double patW = width - 2.0 * safeX;
		const double patH = height - 2.0 * safeY;
		if (patW > 6.0 && patH > 6.0)
			addPattern(panel, safeX, safeY, patW, patH,
					   patternType, density);

		panel.translate(cursorX, 0);
		decorativePath.addPath(panel);

		// Panel x-extent is [0 .. width + thickness] before translation.
		cursorX += width + thickness + gap;
	}

	return {structurePath, decorativePath};
}

// ===========================================================================
// LampBoxOverlay implementation
// ===========================================================================

LampBoxOverlay::LampBoxOverlay(GeneratorOverlayHost *host,
								QWidget *canvasContainer,
								QWidget *parent)
	: GeneratorOverlay(host, canvasContainer, parent) {}

QVector<QColor> LampBoxOverlay::previewColors() const {
	return {
		QColor(220, 180, 60, 220),  // structure (top / bottom)
		QColor(200, 140, 40, 220),  // decorative panels
	};
}

// ---- Form ----------------------------------------------------------------

void LampBoxOverlay::buildForm(QFormLayout *form) {
	widthSpin_ = new QDoubleSpinBox(this);
	widthSpin_->setRange(30.0, 300.0);
	widthSpin_->setDecimals(1);
	widthSpin_->setSuffix(QStringLiteral(" mm"));
	widthSpin_->setToolTip(QStringLiteral("Side panel width"));
	form->addRow(QStringLiteral("Width:"), widthSpin_);

	heightSpin_ = new QDoubleSpinBox(this);
	heightSpin_->setRange(50.0, 400.0);
	heightSpin_->setDecimals(1);
	heightSpin_->setSuffix(QStringLiteral(" mm"));
	heightSpin_->setToolTip(QStringLiteral("Overall lamp height"));
	form->addRow(QStringLiteral("Height:"), heightSpin_);

	thicknessSpin_ = new QDoubleSpinBox(this);
	thicknessSpin_->setRange(1.0, 12.0);
	thicknessSpin_->setDecimals(1);
	thicknessSpin_->setSuffix(QStringLiteral(" mm"));
	thicknessSpin_->setToolTip(QStringLiteral("Material thickness"));
	form->addRow(QStringLiteral("Thickness:"), thicknessSpin_);

	shapeCombo_ = new QComboBox(this);
	shapeCombo_->addItem(QStringLiteral("Square"));
	shapeCombo_->addItem(QStringLiteral("Triangle"));
	shapeCombo_->addItem(QStringLiteral("Hexagon"));
	shapeCombo_->setToolTip(QStringLiteral("Cross-section shape"));
	form->addRow(QStringLiteral("Shape:"), shapeCombo_);

	patternCombo_ = new QComboBox(this);
	patternCombo_->addItem(QStringLiteral("Geometric Grid"));
	patternCombo_->addItem(QStringLiteral("Circles"));
	patternCombo_->addItem(QStringLiteral("Stars"));
	patternCombo_->addItem(QStringLiteral("Vertical Slits"));
	patternCombo_->setToolTip(QStringLiteral("Decorative wall pattern"));
	form->addRow(QStringLiteral("Pattern:"), patternCombo_);

	densitySpin_ = new QSpinBox(this);
	densitySpin_->setRange(2, 20);
	densitySpin_->setToolTip(QStringLiteral("Number of pattern repeats"));
	form->addRow(QStringLiteral("Pattern density:"), densitySpin_);

	bulbHoleSpin_ = new QDoubleSpinBox(this);
	bulbHoleSpin_->setRange(10.0, 50.0);
	bulbHoleSpin_->setDecimals(1);
	bulbHoleSpin_->setSuffix(QStringLiteral(" mm"));
	bulbHoleSpin_->setToolTip(QStringLiteral("Diameter of the bulb hole in the top panel"));
	form->addRow(QStringLiteral("Bulb hole:"), bulbHoleSpin_);

	fingerWidthSpin_ = new QDoubleSpinBox(this);
	fingerWidthSpin_->setRange(3.0, 20.0);
	fingerWidthSpin_->setDecimals(1);
	fingerWidthSpin_->setSuffix(QStringLiteral(" mm"));
	fingerWidthSpin_->setToolTip(QStringLiteral("Width of each finger joint tab"));
	form->addRow(QStringLiteral("Finger width:"), fingerWidthSpin_);

	// Connect all controls to live preview
	connect(widthSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(heightSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(thicknessSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(shapeCombo_, qOverload<int>(&QComboBox::currentIndexChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(patternCombo_, qOverload<int>(&QComboBox::currentIndexChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(densitySpin_, qOverload<int>(&QSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(bulbHoleSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(fingerWidthSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
}

// ---- Settings ------------------------------------------------------------

void LampBoxOverlay::loadSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	widthSpin_->setValue(
		s.value(kb + QStringLiteral("widthMm"), 100.0).toDouble());
	heightSpin_->setValue(
		s.value(kb + QStringLiteral("heightMm"), 150.0).toDouble());
	thicknessSpin_->setValue(
		s.value(kb + QStringLiteral("thicknessMm"), 3.0).toDouble());
	shapeCombo_->setCurrentIndex(std::clamp(
		s.value(kb + QStringLiteral("shape"), 0).toInt(), 0, 2));
	patternCombo_->setCurrentIndex(std::clamp(
		s.value(kb + QStringLiteral("pattern"), 0).toInt(), 0, 3));
	densitySpin_->setValue(std::clamp(
		s.value(kb + QStringLiteral("density"), 5).toInt(), 2, 20));
	bulbHoleSpin_->setValue(
		s.value(kb + QStringLiteral("bulbHoleMm"), 25.0).toDouble());
	fingerWidthSpin_->setValue(
		s.value(kb + QStringLiteral("fingerWidthMm"), 8.0).toDouble());
}

void LampBoxOverlay::saveSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	s.setValue(kb + QStringLiteral("widthMm"), widthSpin_->value());
	s.setValue(kb + QStringLiteral("heightMm"), heightSpin_->value());
	s.setValue(kb + QStringLiteral("thicknessMm"), thicknessSpin_->value());
	s.setValue(kb + QStringLiteral("shape"), shapeCombo_->currentIndex());
	s.setValue(kb + QStringLiteral("pattern"), patternCombo_->currentIndex());
	s.setValue(kb + QStringLiteral("density"), densitySpin_->value());
	s.setValue(kb + QStringLiteral("bulbHoleMm"), bulbHoleSpin_->value());
	s.setValue(kb + QStringLiteral("fingerWidthMm"), fingerWidthSpin_->value());
}

// ---- Preview -------------------------------------------------------------

QVector<QPainterPath> LampBoxOverlay::generatePreviewPaths() {
	QVector<QPainterPath> pieces = buildLampBoxPieces(
		widthSpin_->value(), heightSpin_->value(),
		thicknessSpin_->value(),
		shapeCombo_->currentIndex(),
		patternCombo_->currentIndex(),
		densitySpin_->value(),
		bulbHoleSpin_->value(),
		fingerWidthSpin_->value());

	if (pieces.isEmpty()) return {};

	// Compute the combined bounding rect so all pieces can be centred
	// together, preserving their relative layout positions.
	QPainterPath combined;
	for (const auto &p : pieces)
		combined.addPath(p);

	if (combined.isEmpty()) return {};

	const QRectF wa = host()->hostWorkAreaRect();
	const QRectF b = combined.boundingRect();
	const QPointF delta(wa.center().x() - b.center().x(),
						wa.center().y() - b.center().y());

	QVector<QPainterPath> result;
	result.reserve(pieces.size());
	for (auto &p : pieces) {
		p.translate(delta);
		result.push_back(p);
	}
	return result;
}

// ---- Commit --------------------------------------------------------------

void LampBoxOverlay::commitToCanvas() {
	auto *h = host();
	if (!h->hasStructuredDoc()) return;

	QVector<QPainterPath> pieces = buildLampBoxPieces(
		widthSpin_->value(), heightSpin_->value(),
		thicknessSpin_->value(),
		shapeCombo_->currentIndex(),
		patternCombo_->currentIndex(),
		densitySpin_->value(),
		bulbHoleSpin_->value(),
		fingerWidthSpin_->value());

	if (pieces.size() < 2) return;

	laserapp::SvgDocument before = h->currentDocument();
	laserapp::SvgDocument after = h->makeGeneratorBaseDoc();
	const QVector<int> layers =
		h->ensureGenLayers(after, 2, QStringLiteral("LampBox"));

	// Centre all pieces in the work area.
	QPainterPath combined;
	for (const auto &p : pieces)
		combined.addPath(p);
	const QRectF wa = h->hostWorkAreaRect();
	const QRectF b = combined.boundingRect();
	const QPointF delta(wa.center().x() - b.center().x(),
						wa.center().y() - b.center().y());

	QVector<int> newIndices;

	// Layer 0 -- structure (top + bottom panels)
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

	// Layer 1 -- decorative side panels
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

	h->pushGeneratorCommand(QStringLiteral("Generate Lamp Box"),
							before, after, newIndices);
	h->showStatusMessage(
		QStringLiteral("Lamp box created: %1 %2 mm, %3 mm tall, %4 pattern")
			.arg(shapeCombo_->currentText())
			.arg(widthSpin_->value(), 0, 'f', 1)
			.arg(heightSpin_->value(), 0, 'f', 1)
			.arg(patternCombo_->currentText()),
		4000);
}
