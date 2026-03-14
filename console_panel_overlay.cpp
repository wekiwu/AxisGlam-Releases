// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "console_panel_overlay.h"
#include "mainwindow.h"

#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QtMath>

// ---------------------------------------------------------------------------
// Finger-joint helpers
// ---------------------------------------------------------------------------

/// Return an odd finger count for the given edge length and desired finger width.
static int fingerCount(double edgeLen, double fingerW)
{
	int n = std::max(1, static_cast<int>(std::round(edgeLen / fingerW)));
	if (n % 2 == 0)
		++n;
	return n;
}

/// Append a finger-jointed edge to @a path from (x1,y1) to (x2,y2).
///
/// @param n        Number of segments (must be odd). Even-indexed segments
///                 (0, 2, 4, ...) are active fingers; odd-indexed are gaps.
/// @param thick    Material thickness -- depth of finger protrusion / recess.
/// @param hk       Half-kerf compensation applied to each finger boundary.
/// @param tabs     true  = fingers protrude outward (tabs on side panels),
///                 false = fingers recess inward   (slots on mating panels).
/// @param nx, ny   Unit outward normal for the edge (direction tabs protrude).
static void addFingerEdge(QPainterPath &path,
						   double x1, double y1, double x2, double y2,
						   int n, double thick, double hk,
						   bool tabs, double nx, double ny)
{
	const double dx = x2 - x1;
	const double dy = y2 - y1;
	const double len = std::sqrt(dx * dx + dy * dy);
	if (len < 0.001 || n < 1) {
		path.lineTo(x2, y2);
		return;
	}

	const double ux = dx / len;
	const double uy = dy / len;
	const double sw = len / n;
	const double sign = tabs ? 1.0 : -1.0;

	for (int i = 0; i < n; ++i) {
		const double s = i * sw;
		const double e = (i + 1) * sw;

		if (i % 2 == 0) {
			// Active finger (tab protrudes outward, slot recesses inward).
			// Widen finger by hk on each side; clamp first/last to edge bounds.
			const double fs = (i == 0)     ? 0   : s - hk;
			const double fe = (i == n - 1) ? len : e + hk;

			const double ax = x1 + ux * fs;
			const double ay = y1 + uy * fs;
			const double bx = ax + nx * thick * sign;
			const double by = ay + ny * thick * sign;
			const double ex = x1 + ux * fe;
			const double ey = y1 + uy * fe;
			const double cx = ex + nx * thick * sign;
			const double cy = ey + ny * thick * sign;

			path.lineTo(ax, ay);
			path.lineTo(bx, by);
			path.lineTo(cx, cy);
			path.lineTo(ex, ey);
		} else {
			// Gap -- advance to the start of the next finger (minus hk)
			// so there is no backward jog when the next finger widens.
			const double gapEnd = (i + 1 < n) ? e - hk : len;
			path.lineTo(x1 + ux * gapEnd, y1 + uy * gapEnd);
		}
	}
}

// ---------------------------------------------------------------------------
// Piece builder
// ---------------------------------------------------------------------------

/// Draw a rectangular panel whose left and right edges have finger slots.
/// The panel is @a w wide and @a h tall, with its top-left corner at (ox, oy).
/// @a nEdge is the finger count for the left/right edges.
static void addSlottedRect(QPainterPath &all,
							double ox, double oy,
							double w, double h,
							int nEdge, double thick, double hk)
{
	QPainterPath p;
	p.moveTo(ox, oy);

	// Left edge (top to bottom) -- slots, outward normal = (-1, 0)
	addFingerEdge(p, ox, oy, ox, oy + h,
				   nEdge, thick, hk, false, -1.0, 0.0);

	// Bottom edge -- straight
	p.lineTo(ox + w, oy + h);

	// Right edge (bottom to top) -- slots, outward normal = (1, 0)
	addFingerEdge(p, ox + w, oy + h, ox + w, oy,
				   nEdge, thick, hk, false, 1.0, 0.0);

	// Top edge -- straight, close
	p.closeSubpath();

	all.addPath(p);
}

// ---------------------------------------------------------------------------
// ConsolePanelOverlay implementation
// ---------------------------------------------------------------------------

ConsolePanelOverlay::ConsolePanelOverlay(GeneratorOverlayHost *host,
										  QWidget *canvasContainer,
										  QWidget *parent)
	: GeneratorOverlay(host, canvasContainer, parent) {}

void ConsolePanelOverlay::buildForm(QFormLayout *form)
{
	widthSpin_ = new QDoubleSpinBox(this);
	widthSpin_->setRange(30.0, 400.0);
	widthSpin_->setDecimals(1);
	widthSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Width:"), widthSpin_);

	depthSpin_ = new QDoubleSpinBox(this);
	depthSpin_->setRange(30.0, 300.0);
	depthSpin_->setDecimals(1);
	depthSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Depth:"), depthSpin_);

	backHeightSpin_ = new QDoubleSpinBox(this);
	backHeightSpin_->setRange(20.0, 200.0);
	backHeightSpin_->setDecimals(1);
	backHeightSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Back height:"), backHeightSpin_);

	frontHeightSpin_ = new QDoubleSpinBox(this);
	frontHeightSpin_->setRange(10.0, 200.0);
	frontHeightSpin_->setDecimals(1);
	frontHeightSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Front height:"), frontHeightSpin_);

	thicknessSpin_ = new QDoubleSpinBox(this);
	thicknessSpin_->setRange(1.0, 12.0);
	thicknessSpin_->setDecimals(1);
	thicknessSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Thickness:"), thicknessSpin_);

	fingerWidthSpin_ = new QDoubleSpinBox(this);
	fingerWidthSpin_->setRange(3.0, 20.0);
	fingerWidthSpin_->setDecimals(1);
	fingerWidthSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Finger width:"), fingerWidthSpin_);

	kerfSpin_ = new QDoubleSpinBox(this);
	kerfSpin_->setRange(0.0, 1.0);
	kerfSpin_->setDecimals(2);
	kerfSpin_->setSingleStep(0.01);
	kerfSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Kerf:"), kerfSpin_);

	connect(widthSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(depthSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(backHeightSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(frontHeightSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(thicknessSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(fingerWidthSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(kerfSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
}

void ConsolePanelOverlay::loadSettings(QSettings &s)
{
	const QString kb = settingsKeyBase();
	widthSpin_->setValue(s.value(kb + QStringLiteral("widthMm"), 150.0).toDouble());
	depthSpin_->setValue(s.value(kb + QStringLiteral("depthMm"), 100.0).toDouble());
	backHeightSpin_->setValue(s.value(kb + QStringLiteral("backHeightMm"), 60.0).toDouble());
	frontHeightSpin_->setValue(s.value(kb + QStringLiteral("frontHeightMm"), 30.0).toDouble());
	thicknessSpin_->setValue(s.value(kb + QStringLiteral("thicknessMm"), 3.0).toDouble());
	fingerWidthSpin_->setValue(s.value(kb + QStringLiteral("fingerWidthMm"), 8.0).toDouble());
	kerfSpin_->setValue(s.value(kb + QStringLiteral("kerfMm"), 0.1).toDouble());
}

void ConsolePanelOverlay::saveSettings(QSettings &s)
{
	const QString kb = settingsKeyBase();
	s.setValue(kb + QStringLiteral("widthMm"), widthSpin_->value());
	s.setValue(kb + QStringLiteral("depthMm"), depthSpin_->value());
	s.setValue(kb + QStringLiteral("backHeightMm"), backHeightSpin_->value());
	s.setValue(kb + QStringLiteral("frontHeightMm"), frontHeightSpin_->value());
	s.setValue(kb + QStringLiteral("thicknessMm"), thicknessSpin_->value());
	s.setValue(kb + QStringLiteral("fingerWidthMm"), fingerWidthSpin_->value());
	s.setValue(kb + QStringLiteral("kerfMm"), kerfSpin_->value());
}

QPainterPath ConsolePanelOverlay::buildAllPieces() const
{
	const double W  = widthSpin_->value();        // enclosure width
	const double D  = depthSpin_->value();        // enclosure depth
	const double BH = backHeightSpin_->value();   // back wall height
	const double FH = frontHeightSpin_->value();  // front wall height
	const double T  = thicknessSpin_->value();    // material thickness
	const double FW = fingerWidthSpin_->value();  // desired finger width
	const double hk = kerfSpin_->value() * 0.5;  // half-kerf

	const double HD = BH - FH;                                // height difference
	const double SL = std::sqrt(D * D + HD * HD);             // slope length
	const double gap = 5.0;                                   // layout gap

	// Finger counts for each mating-edge family (always odd).
	const int nBack   = fingerCount(BH, FW);
	const int nFront  = fingerCount(FH, FW);
	const int nBottom = fingerCount(D,  FW);
	const int nSlope  = fingerCount(SL, FW);

	// Slope outward normal (points away from trapezoid interior).
	// Slope direction: FT -> BT = (-D, -HD).  Outward = 90 deg CCW of that.
	const double sNx =  HD / SL;
	const double sNy = -D  / SL;

	QPainterPath all;

	// ------------------------------------------------------------------
	// Side panels (trapezoidal, tabs on all 4 edges)
	// ------------------------------------------------------------------
	// Coordinates (Qt Y-down):
	//   BT = back-top   (0, 0)
	//   BB = back-bottom (0, BH)
	//   FB = front-bottom(D, BH)
	//   FT = front-top   (D, HD)   (HD = BH - FH)
	//
	// Clockwise traversal: BT -> BB -> FB -> FT -> BT

	auto drawSide = [&](double ox, double oy) {
		QPainterPath side;
		side.moveTo(ox, oy);

		// Back edge (top to bottom) -- tabs protrude left
		addFingerEdge(side, ox, oy, ox, oy + BH,
					   nBack, T, hk, true, -1.0, 0.0);

		// Bottom edge (left to right) -- tabs protrude down
		addFingerEdge(side, ox, oy + BH, ox + D, oy + BH,
					   nBottom, T, hk, true, 0.0, 1.0);

		// Front edge (bottom to top) -- tabs protrude right
		addFingerEdge(side, ox + D, oy + BH, ox + D, oy + HD,
					   nFront, T, hk, true, 1.0, 0.0);

		// Slope edge (front-top to back-top) -- tabs protrude outward
		addFingerEdge(side, ox + D, oy + HD, ox, oy,
					   nSlope, T, hk, true, sNx, sNy);

		side.closeSubpath();
		all.addPath(side);
	};

	// Side panel 1 -- offset by T so tab protrusions don't go negative.
	drawSide(T, T);

	// Side panel 2 -- placed to the right of side 1.
	const double side1Right = all.boundingRect().right();
	drawSide(side1Right + gap + T, T);

	// ------------------------------------------------------------------
	// Rectangular panels (row 2, below the side panels)
	// Each has finger slots on its left and right edges that mate with
	// the corresponding side-panel tabs.
	// ------------------------------------------------------------------

	const double row2Y = all.boundingRect().bottom() + gap;
	double rx = 0.0;

	// Back wall: W x BH, slots match side-panel back edge
	addSlottedRect(all, rx, row2Y, W, BH, nBack, T, hk);
	rx += W + gap;

	// Front wall: W x FH, slots match side-panel front edge
	addSlottedRect(all, rx, row2Y, W, FH, nFront, T, hk);
	rx += W + gap;

	// Bottom panel: W x D, slots match side-panel bottom edge
	addSlottedRect(all, rx, row2Y, W, D, nBottom, T, hk);
	rx += W + gap;

	// Top / slope panel: W x SL, slots match side-panel slope edge
	addSlottedRect(all, rx, row2Y, W, SL, nSlope, T, hk);

	return all;
}

QVector<QPainterPath> ConsolePanelOverlay::generatePreviewPaths()
{
	QPainterPath pp = buildAllPieces();
	if (pp.isEmpty())
		return {};
	return { centerInWorkArea(pp) };
}

void ConsolePanelOverlay::commitToCanvas()
{
	auto *h = host();
	if (!h->hasStructuredDoc())
		return;

	QPainterPath pp = buildAllPieces();
	if (pp.isEmpty())
		return;

	laserapp::SvgDocument before = h->currentDocument();
	laserapp::SvgDocument after  = h->makeGeneratorBaseDoc();

	const QString name = QStringLiteral("ConsolePanel");
	const QVector<int> layers = h->ensureGenLayers(after, 1, name);
	const int layerIdx = layers.isEmpty() ? 0 : layers[0];
	const QColor c = after.layers[layerIdx].color;

	const QRectF wa = h->hostWorkAreaRect();
	const QRectF b  = pp.boundingRect();
	const QPointF delta(wa.center().x() - b.center().x(),
						 wa.center().y() - b.center().y());

	laserapp::SvgShape shape;
	shape.type          = laserapp::SvgShapeType::Path;
	shape.path          = pp;
	shape.translate     = delta;
	shape.layerIndex    = layerIdx;
	shape.style.stroke      = c;
	shape.style.strokeWidth = 1.0;
	shape.style.fillNone    = true;
	shape.outputEnabled     = true;

	QVector<int> newIndices;
	newIndices.push_back(after.shapes.size());
	after.shapes.push_back(std::move(shape));

	h->pushGeneratorCommand(QStringLiteral("Generate Console Panel"), before, after, newIndices);
	h->showStatusMessage(
		QStringLiteral("Console panel enclosure created: %1 x %2 mm, back %3 mm, front %4 mm")
			.arg(widthSpin_->value(), 0, 'f', 1)
			.arg(depthSpin_->value(), 0, 'f', 1)
			.arg(backHeightSpin_->value(), 0, 'f', 1)
			.arg(frontHeightSpin_->value(), 0, 'f', 1),
		3000);
}
