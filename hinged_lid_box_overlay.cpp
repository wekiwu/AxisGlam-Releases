// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "hinged_lid_box_overlay.h"
#include "mainwindow.h"

#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFormLayout>

#include <cmath>

// ---------------------------------------------------------------------------
// Finger-joint helpers
// ---------------------------------------------------------------------------

enum class EdgeJoint { Straight, Tabs, Slots };

/// Return an odd number of fingers that best divides \a edgeLen by \a fingerW.
static int computeFingerCount(double edgeLen, double fingerW)
{
	if (edgeLen < fingerW * 2.0)
		return 3;
	int n = std::max(3, static_cast<int>(std::round(edgeLen / fingerW)));
	if (n % 2 == 0)
		++n;
	return n;
}

/// Trace a single edge of a panel, optionally adding finger-joint tabs or slots.
///
/// \a x0,y0 → x1,y1   direction of travel along the edge
/// \a nx,ny            outward unit-normal (perpendicular, pointing away from panel interior)
/// \a fingerW          desired finger width (used to determine count)
/// \a thick            material thickness (controls tab/slot depth)
/// \a hk               half-kerf compensation applied along the edge direction
/// \a jointType        Straight / Tabs / Slots
static void traceEdge(QPainterPath &path,
					   double x0, double y0, double x1, double y1,
					   double nx, double ny,
					   double fingerW, double thick, double hk,
					   EdgeJoint jointType)
{
	if (jointType == EdgeJoint::Straight) {
		path.lineTo(x1, y1);
		return;
	}

	const double edgeLen = std::sqrt((x1 - x0) * (x1 - x0) + (y1 - y0) * (y1 - y0));
	if (edgeLen < 1e-6) {
		path.lineTo(x1, y1);
		return;
	}

	const double dx = (x1 - x0) / edgeLen;
	const double dy = (y1 - y0) / edgeLen;
	const int n = computeFingerCount(edgeLen, fingerW);
	const double segW = edgeLen / n;

	for (int i = 0; i < n; ++i) {
		const double sx = x0 + dx * segW * i;
		const double sy = y0 + dy * segW * i;
		const double ex = x0 + dx * segW * (i + 1);
		const double ey = y0 + dy * segW * (i + 1);

		if (i % 2 == 0) {
			// Active finger segment (tab or slot)
			const double kStart = (i == 0) ? 0.0 : hk;
			const double kEnd = (i == n - 1) ? 0.0 : hk;

			if (jointType == EdgeJoint::Tabs) {
				// Tab protrudes outward by thick
				const double tsx = sx - dx * kStart;
				const double tsy = sy - dy * kStart;
				const double tex = ex + dx * kEnd;
				const double tey = ey + dy * kEnd;

				path.lineTo(tsx, tsy);
				path.lineTo(tsx + nx * thick, tsy + ny * thick);
				path.lineTo(tex + nx * thick, tey + ny * thick);
				path.lineTo(tex, tey);
			} else {
				// Slot: cuts inward
				const double ssx = sx + dx * kStart;
				const double ssy = sy + dy * kStart;
				const double sex = ex - dx * kEnd;
				const double sey = ey - dy * kEnd;

				path.lineTo(ssx, ssy);
				path.lineTo(ssx - nx * thick, ssy - ny * thick);
				path.lineTo(sex - nx * thick, sey - ny * thick);
				path.lineTo(sex, sey);
			}
		} else {
			// Flat (non-finger) segment – follow the edge
			path.lineTo(ex, ey);
		}
	}
	// Ensure the edge terminates exactly at the endpoint
	path.lineTo(x1, y1);
}

/// Build a rectangular panel outline with optional finger joints on each edge.
/// The panel spans (0,0) → (pw, ph).  Tracing order: top→right→bottom→left (clockwise).
///
/// Outward normals (panel interior is the rectangle):
///   top    = (0, -1)    right = (1, 0)
///   bottom = (0,  1)    left  = (-1, 0)
static QPainterPath makeFingerPanel(double pw, double ph,
									 double fingerW, double thick, double hk,
									 EdgeJoint topEdge, EdgeJoint rightEdge,
									 EdgeJoint bottomEdge, EdgeJoint leftEdge)
{
	QPainterPath p;
	p.moveTo(0, 0);

	// Top edge: (0,0) → (pw, 0), outward normal (0, -1)
	traceEdge(p, 0, 0, pw, 0, 0, -1, fingerW, thick, hk, topEdge);

	// Right edge: (pw, 0) → (pw, ph), outward normal (1, 0)
	traceEdge(p, pw, 0, pw, ph, 1, 0, fingerW, thick, hk, rightEdge);

	// Bottom edge: (pw, ph) → (0, ph), outward normal (0, 1)
	traceEdge(p, pw, ph, 0, ph, 0, 1, fingerW, thick, hk, bottomEdge);

	// Left edge: (0, ph) → (0, 0), outward normal (-1, 0)
	traceEdge(p, 0, ph, 0, 0, -1, 0, fingerW, thick, hk, leftEdge);

	p.closeSubpath();
	return p;
}

/// Translate \a src by (dx, dy) and add it to \a dst.
static void addTranslated(QPainterPath &dst, const QPainterPath &src, double dx, double dy)
{
	QPainterPath tmp = src;
	tmp.translate(dx, dy);
	dst.addPath(tmp);
}

/// Add small hinge-pin circles at two positions on the back edge.
/// \a x0, x1  are the X positions of the two holes
/// \a y        is the Y position (center of the circle)
/// \a radius   hole radius
static void addPinHoles(QPainterPath &path, double x0, double x1, double y, double radius)
{
	path.addEllipse(QPointF(x0, y), radius, radius);
	path.addEllipse(QPointF(x1, y), radius, radius);
}

/// Build a living-hinge strip: a rectangle with parallel kerf-cuts.
/// The strip spans (0,0) → (stripW, stripH). Cuts are vertical lines,
/// spaced along the width, alternating start-from-top and start-from-bottom
/// leaving a margin at each end so the strip stays connected.
static QPainterPath makeLivingHingeStrip(double stripW, double stripH,
										  double cutSpacing, double cutMargin)
{
	QPainterPath p;
	// Outer rectangle
	p.addRect(0, 0, stripW, stripH);

	// Internal kerf cuts (alternating direction)
	const int numCuts = std::max(0, static_cast<int>(std::floor((stripW - cutMargin) / cutSpacing)) - 1);
	for (int i = 1; i <= numCuts; ++i) {
		const double cx = cutMargin + i * cutSpacing;
		if (cx >= stripW - cutMargin)
			break;
		if (i % 2 == 1) {
			// Cut from top, stopping short of bottom
			p.moveTo(cx, 0);
			p.lineTo(cx, stripH - cutMargin);
		} else {
			// Cut from bottom, stopping short of top
			p.moveTo(cx, cutMargin);
			p.lineTo(cx, stripH);
		}
	}
	return p;
}

// ---------------------------------------------------------------------------
// HingedLidBoxOverlay implementation
// ---------------------------------------------------------------------------

HingedLidBoxOverlay::HingedLidBoxOverlay(GeneratorOverlayHost *host,
										  QWidget *canvasContainer,
										  QWidget *parent)
	: GeneratorOverlay(host, canvasContainer, parent) {}

QVector<QColor> HingedLidBoxOverlay::previewColors() const
{
	return {QColor(160, 100, 50, 220), QColor(120, 70, 30, 220)};
}

void HingedLidBoxOverlay::buildForm(QFormLayout *form)
{
	widthSpin_ = new QDoubleSpinBox(this);
	widthSpin_->setRange(30.0, 500.0);
	widthSpin_->setDecimals(1);
	widthSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Width:"), widthSpin_);

	depthSpin_ = new QDoubleSpinBox(this);
	depthSpin_->setRange(30.0, 500.0);
	depthSpin_->setDecimals(1);
	depthSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Depth:"), depthSpin_);

	heightSpin_ = new QDoubleSpinBox(this);
	heightSpin_->setRange(20.0, 300.0);
	heightSpin_->setDecimals(1);
	heightSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Height:"), heightSpin_);

	lidHeightSpin_ = new QDoubleSpinBox(this);
	lidHeightSpin_->setRange(5.0, 100.0);
	lidHeightSpin_->setDecimals(1);
	lidHeightSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Lid height:"), lidHeightSpin_);

	thicknessSpin_ = new QDoubleSpinBox(this);
	thicknessSpin_->setRange(1.0, 30.0);
	thicknessSpin_->setDecimals(1);
	thicknessSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Thickness:"), thicknessSpin_);

	fingerWidthSpin_ = new QDoubleSpinBox(this);
	fingerWidthSpin_->setRange(2.0, 30.0);
	fingerWidthSpin_->setDecimals(1);
	fingerWidthSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Finger width:"), fingerWidthSpin_);

	hingeTypeCombo_ = new QComboBox(this);
	hingeTypeCombo_->addItem(QStringLiteral("Pin Hinge"), 0);
	hingeTypeCombo_->addItem(QStringLiteral("Living Hinge"), 1);
	form->addRow(QStringLiteral("Hinge type:"), hingeTypeCombo_);

	kerfSpin_ = new QDoubleSpinBox(this);
	kerfSpin_->setRange(0.0, 1.0);
	kerfSpin_->setDecimals(2);
	kerfSpin_->setSingleStep(0.05);
	kerfSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Kerf:"), kerfSpin_);

	// Connect all controls to live preview
	connect(widthSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(depthSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(heightSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(lidHeightSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(thicknessSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(fingerWidthSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(hingeTypeCombo_, qOverload<int>(&QComboBox::currentIndexChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(kerfSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
}

void HingedLidBoxOverlay::loadSettings(QSettings &s)
{
	const QString kb = settingsKeyBase();
	widthSpin_->setValue(s.value(kb + QStringLiteral("widthMm"), 100.0).toDouble());
	depthSpin_->setValue(s.value(kb + QStringLiteral("depthMm"), 80.0).toDouble());
	heightSpin_->setValue(s.value(kb + QStringLiteral("heightMm"), 50.0).toDouble());
	lidHeightSpin_->setValue(s.value(kb + QStringLiteral("lidHeightMm"), 15.0).toDouble());
	thicknessSpin_->setValue(s.value(kb + QStringLiteral("thicknessMm"), 3.0).toDouble());
	fingerWidthSpin_->setValue(s.value(kb + QStringLiteral("fingerWidthMm"), 10.0).toDouble());
	hingeTypeCombo_->setCurrentIndex(std::clamp(s.value(kb + QStringLiteral("hingeType"), 0).toInt(), 0, 1));
	kerfSpin_->setValue(s.value(kb + QStringLiteral("kerfMm"), 0.1).toDouble());
}

void HingedLidBoxOverlay::saveSettings(QSettings &s)
{
	const QString kb = settingsKeyBase();
	s.setValue(kb + QStringLiteral("widthMm"), widthSpin_->value());
	s.setValue(kb + QStringLiteral("depthMm"), depthSpin_->value());
	s.setValue(kb + QStringLiteral("heightMm"), heightSpin_->value());
	s.setValue(kb + QStringLiteral("lidHeightMm"), lidHeightSpin_->value());
	s.setValue(kb + QStringLiteral("thicknessMm"), thicknessSpin_->value());
	s.setValue(kb + QStringLiteral("fingerWidthMm"), fingerWidthSpin_->value());
	s.setValue(kb + QStringLiteral("hingeType"), hingeTypeCombo_->currentIndex());
	s.setValue(kb + QStringLiteral("kerfMm"), kerfSpin_->value());
}

// ---------------------------------------------------------------------------
// Geometry builders
// ---------------------------------------------------------------------------

void HingedLidBoxOverlay::buildBoxBodyPath(QPainterPath &bodyPath) const
{
	const double W = widthSpin_->value();
	const double D = depthSpin_->value();
	const double H = heightSpin_->value();
	const double T = thicknessSpin_->value();
	const double fW = fingerWidthSpin_->value();
	const double hk = kerfSpin_->value() * 0.5;
	const int hingeType = hingeTypeCombo_->currentData().toInt();
	const double gap = 5.0;

	bodyPath = QPainterPath();
	double cursorX = 0.0;

	// -------------------------------------------------------------------
	// 1. Bottom panel (W x D)
	//    All edges receive wall tabs → Slots on every edge.
	// -------------------------------------------------------------------
	{
		QPainterPath bottom = makeFingerPanel(
			W, D, fW, T, hk,
			/*top*/ EdgeJoint::Slots, /*right*/ EdgeJoint::Slots,
			/*bottom*/ EdgeJoint::Slots, /*left*/ EdgeJoint::Slots);
		addTranslated(bodyPath, bottom, cursorX, 0);
		cursorX += W + gap;
	}

	// -------------------------------------------------------------------
	// 2. Front wall (W x H)
	//    top=Straight (open top), right=Tabs, bottom=Tabs, left=Tabs
	// -------------------------------------------------------------------
	{
		QPainterPath front = makeFingerPanel(
			W, H, fW, T, hk,
			/*top*/ EdgeJoint::Straight, /*right*/ EdgeJoint::Tabs,
			/*bottom*/ EdgeJoint::Tabs, /*left*/ EdgeJoint::Tabs);
		addTranslated(bodyPath, front, cursorX, 0);
		cursorX += W + gap;
	}

	// -------------------------------------------------------------------
	// 3. Back wall (W x H)
	//    top=Straight (hinge features added after), right=Tabs,
	//    bottom=Tabs, left=Tabs
	//
	//    For Pin Hinge: add pivot holes near each end of the top edge.
	//    For Living Hinge: add attachment slots on the top edge.
	// -------------------------------------------------------------------
	{
		QPainterPath back = makeFingerPanel(
			W, H, fW, T, hk,
			/*top*/ EdgeJoint::Straight, /*right*/ EdgeJoint::Tabs,
			/*bottom*/ EdgeJoint::Tabs, /*left*/ EdgeJoint::Tabs);

		const double pinRadius = std::min(T * 0.5, 1.5);
		const double pinInset = T + pinRadius + 1.0;

		if (hingeType == 0) {
			// Pin Hinge: pivot holes near top-left and top-right corners
			addPinHoles(back, pinInset, W - pinInset, -pinRadius - 0.5, pinRadius);
		} else {
			// Living Hinge: small attachment slots along the top edge
			const double slotW = T + hk * 2;
			const double slotD = T;
			const double inset = T * 2;
			// Left attachment slot
			back.addRect(inset, -slotD, slotW, slotD);
			// Right attachment slot
			back.addRect(W - inset - slotW, -slotD, slotW, slotD);
		}

		addTranslated(bodyPath, back, cursorX, 0);
		cursorX += W + gap;
	}

	// -------------------------------------------------------------------
	// 4. Left wall (D x H)
	//    top=Straight, right=Slots, bottom=Tabs, left=Slots
	//    (right=front edge receives front wall tabs,
	//     left=back edge receives back wall tabs)
	// -------------------------------------------------------------------
	{
		QPainterPath left = makeFingerPanel(
			D, H, fW, T, hk,
			/*top*/ EdgeJoint::Straight, /*right*/ EdgeJoint::Slots,
			/*bottom*/ EdgeJoint::Tabs, /*left*/ EdgeJoint::Slots);
		addTranslated(bodyPath, left, cursorX, 0);
		cursorX += D + gap;
	}

	// -------------------------------------------------------------------
	// 5. Right wall (D x H)
	//    Same joint pattern as left wall.
	// -------------------------------------------------------------------
	{
		QPainterPath right = makeFingerPanel(
			D, H, fW, T, hk,
			/*top*/ EdgeJoint::Straight, /*right*/ EdgeJoint::Slots,
			/*bottom*/ EdgeJoint::Tabs, /*left*/ EdgeJoint::Slots);
		addTranslated(bodyPath, right, cursorX, 0);
	}
}

void HingedLidBoxOverlay::buildLidPath(QPainterPath &lidPath) const
{
	const double W = widthSpin_->value();
	const double D = depthSpin_->value();
	const double LH = lidHeightSpin_->value();
	const double T = thicknessSpin_->value();
	const double fW = fingerWidthSpin_->value();
	const double hk = kerfSpin_->value() * 0.5;
	const int hingeType = hingeTypeCombo_->currentData().toInt();
	const double gap = 5.0;

	lidPath = QPainterPath();
	double cursorX = 0.0;

	// -------------------------------------------------------------------
	// 1. Top panel (W x D)
	//    top (back edge) = Straight (hinge side),
	//    right = Tabs (into right lid wall),
	//    bottom (front edge) = Tabs (into front lid wall),
	//    left = Tabs (into left lid wall)
	// -------------------------------------------------------------------
	{
		QPainterPath top = makeFingerPanel(
			W, D, fW, T, hk,
			/*top*/ EdgeJoint::Straight, /*right*/ EdgeJoint::Tabs,
			/*bottom*/ EdgeJoint::Tabs, /*left*/ EdgeJoint::Tabs);

		const double pinRadius = std::min(T * 0.5, 1.5);
		const double pinInset = T + pinRadius + 1.0;

		if (hingeType == 0) {
			// Pin Hinge: matching pivot holes on the back (top) edge
			addPinHoles(top, pinInset, W - pinInset, -pinRadius - 0.5, pinRadius);
		} else {
			// Living Hinge: attachment slots on the back (top) edge
			const double slotW = T + hk * 2;
			const double slotD = T;
			const double inset = T * 2;
			top.addRect(inset, -slotD, slotW, slotD);
			top.addRect(W - inset - slotW, -slotD, slotW, slotD);
		}

		addTranslated(lidPath, top, cursorX, 0);
		cursorX += W + gap;
	}

	// -------------------------------------------------------------------
	// 2. Front lid wall (W x LH)
	//    top = Slots (receives top panel front tabs),
	//    right = Tabs, bottom = Straight (opening), left = Tabs
	// -------------------------------------------------------------------
	{
		QPainterPath frontLid = makeFingerPanel(
			W, LH, fW, T, hk,
			/*top*/ EdgeJoint::Slots, /*right*/ EdgeJoint::Tabs,
			/*bottom*/ EdgeJoint::Straight, /*left*/ EdgeJoint::Tabs);
		addTranslated(lidPath, frontLid, cursorX, 0);
		cursorX += W + gap;
	}

	// -------------------------------------------------------------------
	// 3. Left lid wall (D x LH)
	//    top = Slots (receives top panel left tabs),
	//    right = Slots (receives front lid wall left tabs),
	//    bottom = Straight (opening),
	//    left = Straight (hinge side, open)
	// -------------------------------------------------------------------
	{
		QPainterPath leftLid = makeFingerPanel(
			D, LH, fW, T, hk,
			/*top*/ EdgeJoint::Slots, /*right*/ EdgeJoint::Slots,
			/*bottom*/ EdgeJoint::Straight, /*left*/ EdgeJoint::Straight);
		addTranslated(lidPath, leftLid, cursorX, 0);
		cursorX += D + gap;
	}

	// -------------------------------------------------------------------
	// 4. Right lid wall (D x LH)
	//    top = Slots (receives top panel right tabs),
	//    right = Straight (hinge side, open),
	//    bottom = Straight (opening),
	//    left = Slots (receives front lid wall right tabs)
	// -------------------------------------------------------------------
	{
		QPainterPath rightLid = makeFingerPanel(
			D, LH, fW, T, hk,
			/*top*/ EdgeJoint::Slots, /*right*/ EdgeJoint::Straight,
			/*bottom*/ EdgeJoint::Straight, /*left*/ EdgeJoint::Slots);
		addTranslated(lidPath, rightLid, cursorX, 0);
		cursorX += D + gap;
	}

	// -------------------------------------------------------------------
	// 5. Living hinge strip (if selected)
	//    Width = W, height determined by material thickness.
	//    Parallel kerf-cuts create the flexible region.
	// -------------------------------------------------------------------
	if (hingeType == 1) {
		const double stripW = W;
		const double stripH = std::max(10.0, T * 6.0);
		const double cutSpacing = 2.0;
		const double cutMargin = T;

		QPainterPath strip = makeLivingHingeStrip(stripW, stripH, cutSpacing, cutMargin);
		addTranslated(lidPath, strip, cursorX, 0);
	}
}

// ---------------------------------------------------------------------------
// Preview & commit
// ---------------------------------------------------------------------------

QVector<QPainterPath> HingedLidBoxOverlay::generatePreviewPaths()
{
	QPainterPath bodyPath, lidPath;
	buildBoxBodyPath(bodyPath);
	buildLidPath(lidPath);

	if (bodyPath.isEmpty() && lidPath.isEmpty())
		return {};

	// Offset the lid below the body for preview layout
	const double bodyBottom = bodyPath.boundingRect().bottom();
	const double lidShift = bodyBottom + 10.0 - lidPath.boundingRect().top();
	lidPath.translate(0, lidShift);

	return {centerInWorkArea(bodyPath), centerInWorkArea(lidPath)};
}

void HingedLidBoxOverlay::commitToCanvas()
{
	auto *h = host();
	if (!h->hasStructuredDoc())
		return;

	QPainterPath bodyPath, lidPath;
	buildBoxBodyPath(bodyPath);
	buildLidPath(lidPath);
	if (bodyPath.isEmpty())
		return;

	// Offset the lid below the body
	const double bodyBottom = bodyPath.boundingRect().bottom();
	const double lidShift = bodyBottom + 10.0 - lidPath.boundingRect().top();
	lidPath.translate(0, lidShift);

	// Combine both into one bounding rect for centering
	QPainterPath combined;
	combined.addPath(bodyPath);
	combined.addPath(lidPath);
	const QRectF cb = combined.boundingRect();
	const QRectF wa = h->hostWorkAreaRect();
	const QPointF delta(wa.center().x() - cb.center().x(),
						 wa.center().y() - cb.center().y());

	laserapp::SvgDocument before = h->currentDocument();
	laserapp::SvgDocument after = h->makeGeneratorBaseDoc();
	const QVector<int> layers = h->ensureGenLayers(after, 2, QStringLiteral("HingedLidBox"));
	const int bodyLayer = layers.size() > 0 ? layers[0] : 0;
	const int lidLayer = layers.size() > 1 ? layers[1] : 0;

	QVector<int> newIndices;

	// Box body shape
	{
		laserapp::SvgShape shape;
		shape.type = laserapp::SvgShapeType::Path;
		shape.path = bodyPath;
		shape.translate = delta;
		shape.layerIndex = bodyLayer;
		shape.style.stroke = after.layers[bodyLayer].color;
		shape.style.strokeWidth = 1.0;
		shape.style.fillNone = true;
		shape.outputEnabled = true;
		newIndices.push_back(after.shapes.size());
		after.shapes.push_back(std::move(shape));
	}

	// Lid shape
	{
		laserapp::SvgShape shape;
		shape.type = laserapp::SvgShapeType::Path;
		shape.path = lidPath;
		shape.translate = delta;
		shape.layerIndex = lidLayer;
		shape.style.stroke = after.layers[lidLayer].color;
		shape.style.strokeWidth = 1.0;
		shape.style.fillNone = true;
		shape.outputEnabled = true;
		newIndices.push_back(after.shapes.size());
		after.shapes.push_back(std::move(shape));
	}

	h->pushGeneratorCommand(QStringLiteral("Generate Hinged Lid Box"), before, after, newIndices);
	h->showStatusMessage(
		QStringLiteral("Hinged lid box created: %1 x %2 x %3 mm, lid %4 mm")
			.arg(widthSpin_->value(), 0, 'f', 1)
			.arg(depthSpin_->value(), 0, 'f', 1)
			.arg(heightSpin_->value(), 0, 'f', 1)
			.arg(lidHeightSpin_->value(), 0, 'f', 1),
		3000);
}
