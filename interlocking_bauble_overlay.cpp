// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "interlocking_bauble_overlay.h"
#include "mainwindow.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QPainterPath>
#include <QSpinBox>
#include <QtMath>

#include <random>

InterlockingBaubleOverlay::InterlockingBaubleOverlay(GeneratorOverlayHost *host,
													   QWidget *canvasContainer,
													   QWidget *parent)
	: GeneratorOverlay(host, canvasContainer, parent)
{
	setPreviewDebounceMs(60);
}

// ─── Form ──────────────────────────────────────────────────────────────────

void InterlockingBaubleOverlay::buildForm(QFormLayout *form) {
	diameterSpin_ = new QDoubleSpinBox(this);
	diameterSpin_->setRange(30.0, 200.0);
	diameterSpin_->setDecimals(1);
	diameterSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Sphere diameter:"), diameterSpin_);

	slicesCombo_ = new QComboBox(this);
	slicesCombo_->addItem(QStringLiteral("3"));
	slicesCombo_->addItem(QStringLiteral("4"));
	slicesCombo_->addItem(QStringLiteral("5"));
	slicesCombo_->addItem(QStringLiteral("6"));
	form->addRow(QStringLiteral("Number of slices:"), slicesCombo_);

	thicknessSpin_ = new QDoubleSpinBox(this);
	thicknessSpin_->setRange(1.0, 10.0);
	thicknessSpin_->setDecimals(1);
	thicknessSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Material thickness:"), thicknessSpin_);

	fillCombo_ = new QComboBox(this);
	fillCombo_->addItem(QStringLiteral("None"));
	fillCombo_->addItem(QStringLiteral("Stars"));
	fillCombo_->addItem(QStringLiteral("Snowflakes"));
	fillCombo_->addItem(QStringLiteral("Hearts"));
	fillCombo_->addItem(QStringLiteral("Circles"));
	form->addRow(QStringLiteral("Decorative fill:"), fillCombo_);

	fillDensitySpin_ = new QSpinBox(this);
	fillDensitySpin_->setRange(1, 5);
	fillDensitySpin_->setEnabled(false);
	form->addRow(QStringLiteral("Fill density:"), fillDensitySpin_);

	hangingLoopCheck_ = new QCheckBox(QStringLiteral("Hanging loop"), this);
	form->addRow(QString(), hangingLoopCheck_);

	loopHoleSpin_ = new QDoubleSpinBox(this);
	loopHoleSpin_->setRange(2.0, 6.0);
	loopHoleSpin_->setDecimals(1);
	loopHoleSpin_->setSuffix(QStringLiteral(" mm"));
	loopHoleSpin_->setEnabled(false);
	form->addRow(QStringLiteral("Loop hole dia:"), loopHoleSpin_);

	// Connections — schedule preview on any change
	connect(diameterSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(slicesCombo_, qOverload<int>(&QComboBox::currentIndexChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(thicknessSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(fillCombo_, qOverload<int>(&QComboBox::currentIndexChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(fillDensitySpin_, qOverload<int>(&QSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(hangingLoopCheck_, &QCheckBox::toggled,
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(loopHoleSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);

	// Enable/disable dependent controls
	connect(fillCombo_, qOverload<int>(&QComboBox::currentIndexChanged),
			this, [this](int idx) { fillDensitySpin_->setEnabled(idx > 0); });
	connect(hangingLoopCheck_, &QCheckBox::toggled,
			loopHoleSpin_, &QWidget::setEnabled);
}

// ─── Settings ──────────────────────────────────────────────────────────────

void InterlockingBaubleOverlay::loadSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	diameterSpin_->setValue(s.value(kb + QStringLiteral("diameterMm"), 80.0).toDouble());
	slicesCombo_->setCurrentIndex(std::clamp(s.value(kb + QStringLiteral("slices"), 1).toInt(), 0, 3));
	thicknessSpin_->setValue(s.value(kb + QStringLiteral("thicknessMm"), 3.0).toDouble());
	fillCombo_->setCurrentIndex(std::clamp(s.value(kb + QStringLiteral("fillType"), 0).toInt(), 0, 4));
	fillDensitySpin_->setValue(std::clamp(s.value(kb + QStringLiteral("fillDensity"), 2).toInt(), 1, 5));
	hangingLoopCheck_->setChecked(s.value(kb + QStringLiteral("hangingLoop"), true).toBool());
	loopHoleSpin_->setValue(s.value(kb + QStringLiteral("loopHoleDiaMm"), 3.0).toDouble());
}

void InterlockingBaubleOverlay::saveSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	s.setValue(kb + QStringLiteral("diameterMm"), diameterSpin_->value());
	s.setValue(kb + QStringLiteral("slices"), slicesCombo_->currentIndex());
	s.setValue(kb + QStringLiteral("thicknessMm"), thicknessSpin_->value());
	s.setValue(kb + QStringLiteral("fillType"), fillCombo_->currentIndex());
	s.setValue(kb + QStringLiteral("fillDensity"), fillDensitySpin_->value());
	s.setValue(kb + QStringLiteral("hangingLoop"), hangingLoopCheck_->isChecked());
	s.setValue(kb + QStringLiteral("loopHoleDiaMm"), loopHoleSpin_->value());
}

// ─── Geometry helpers ──────────────────────────────────────────────────────

/// Information about a single slot on a disc (used for collision avoidance).
struct SlotInfo {
	double dx, dy;   ///< unit direction from center toward slotted edge
};

/// Compute the slot angles (degrees from vertical) for the given slice count.
/// For even N the horizontal 90-degree position is skipped so the disc
/// retains structural integrity at its widest point.
static QVector<double> computeSlotAngles(int numSlices)
{
	QVector<double> angles;
	for (int k = 1; k < numSlices; ++k) {
		const double angle = k * 180.0 / numSlices;
		if (numSlices % 2 == 0 && qAbs(angle - 90.0) < 0.01)
			continue;
		angles.append(angle);
	}
	return angles;
}

/// Add a single rectangular slot to @p path.
/// @param angleDeg  slot radial angle measured clockwise from 12-o'clock
/// @param fromTop   true  → slot cuts from the top portion of the edge
///                  false → slot cuts from the bottom portion
static void addSlotRect(QPainterPath &path,
						double angleDeg, bool fromTop,
						double R, double halfSlotW,
						double cx, double cy)
{
	const double edgeMargin = 0.1;
	const double centerOverlap = 0.5;
	const double a = qDegreesToRadians(angleDeg);

	// Direction from center toward the edge point at this angle
	double dx = qSin(a);
	double dy = -qCos(a);          // Qt Y-down: top is negative

	// Flip direction so it points to the correct edge (top or bottom)
	const bool dirPointsUp = (dy < 0.0);
	if (fromTop != dirPointsUp) {
		dx = -dx;
		dy = -dy;
	}

	// Perpendicular direction (90 degrees CCW from slot direction)
	const double px = -dy;
	const double py =  dx;

	const double startDist = R - edgeMargin;   // near edge
	const double endDist   = -centerOverlap;   // slightly past center

	path.moveTo(cx + startDist * dx + halfSlotW * px,
				cy + startDist * dy + halfSlotW * py);
	path.lineTo(cx + startDist * dx - halfSlotW * px,
				cy + startDist * dy - halfSlotW * py);
	path.lineTo(cx + endDist * dx - halfSlotW * px,
				cy + endDist * dy - halfSlotW * py);
	path.lineTo(cx + endDist * dx + halfSlotW * px,
				cy + endDist * dy + halfSlotW * py);
	path.closeSubpath();
}

/// Build SlotInfo entries matching the slot rects that were added.
static QVector<SlotInfo> buildSlotInfos(const QVector<double> &angles)
{
	QVector<SlotInfo> infos;
	infos.reserve(angles.size());
	for (int s = 0; s < angles.size(); ++s) {
		const double a = qDegreesToRadians(angles[s]);
		double dx = qSin(a);
		double dy = -qCos(a);
		const bool dirPointsUp = (dy < 0.0);
		const bool fromTop = (s % 2 == 0);
		if (fromTop != dirPointsUp) {
			dx = -dx;
			dy = -dy;
		}
		infos.append({dx, dy});
	}
	return infos;
}

// ─── Decorative shape factories ────────────────────────────────────────────

static QPainterPath makeStarShape(double cx, double cy, double size)
{
	QPainterPath p;
	constexpr int kPoints = 5;
	const double outerR = size;
	const double innerR = size * 0.4;
	for (int i = 0; i < kPoints * 2; ++i) {
		const double angle = i * M_PI / kPoints;
		const double r = (i % 2 == 0) ? outerR : innerR;
		const double x = cx + r * qSin(angle);
		const double y = cy - r * qCos(angle);
		if (i == 0)
			p.moveTo(x, y);
		else
			p.lineTo(x, y);
	}
	p.closeSubpath();
	return p;
}

static QPainterPath makeSnowflakeShape(double cx, double cy, double size)
{
	QPainterPath p;
	for (int i = 0; i < 6; ++i) {
		const double angle = i * M_PI / 3.0;
		const double dx = qSin(angle);
		const double dy = -qCos(angle);

		// Main arm
		p.moveTo(cx, cy);
		p.lineTo(cx + size * dx, cy + size * dy);

		// Small branches at 60 % along the arm
		const double bx = cx + size * 0.6 * dx;
		const double by = cy + size * 0.6 * dy;
		const double branchLen = size * 0.3;
		const double ba1 = angle + M_PI / 6.0;
		const double ba2 = angle - M_PI / 6.0;

		p.moveTo(bx, by);
		p.lineTo(bx + branchLen * qSin(ba1), by + branchLen * (-qCos(ba1)));
		p.moveTo(bx, by);
		p.lineTo(bx + branchLen * qSin(ba2), by + branchLen * (-qCos(ba2)));
	}
	return p;
}

static QPainterPath makeHeartShape(double cx, double cy, double size)
{
	QPainterPath p;
	p.moveTo(cx, cy + size * 0.4);
	p.cubicTo(cx - size,       cy - size * 0.2,
			  cx - size * 0.5, cy - size,
			  cx,              cy - size * 0.5);
	p.cubicTo(cx + size * 0.5, cy - size,
			  cx + size,       cy - size * 0.2,
			  cx,              cy + size * 0.4);
	p.closeSubpath();
	return p;
}

static QPainterPath makeCircleShape(double cx, double cy, double size)
{
	QPainterPath p;
	p.addEllipse(QPointF(cx, cy), size, size);
	return p;
}

/// Add decorative fill shapes to @p path for a single disc.
static void addDecorativeFill(QPainterPath &path,
							  double cx, double cy, double R,
							  int fillType, int fillDensity,
							  double halfSlotW,
							  const QVector<SlotInfo> &slotInfos)
{
	if (fillType <= 0 || fillDensity <= 0)
		return;

	std::mt19937 rng(42);
	std::uniform_real_distribution<double> dist(-1.0, 1.0);

	const double decoSize = qMax(2.0, R * 0.08);
	const double edgeSafe = decoSize + 2.0;
	const double slotSafe = halfSlotW + decoSize + 1.5;
	const double safeR = R - edgeSafe;

	for (int q = 0; q < 4; ++q) {
		int placed = 0;
		int attempts = 0;
		while (placed < fillDensity && attempts < 200) {
			++attempts;
			const double rx = dist(rng) * safeR;
			const double ry = dist(rng) * safeR;

			// Quadrant check (Q0=top-right, Q1=bottom-right, Q2=bottom-left, Q3=top-left)
			bool inQ = false;
			switch (q) {
			case 0: inQ = (rx >= 0 && ry <= 0); break;
			case 1: inQ = (rx >= 0 && ry >  0); break;
			case 2: inQ = (rx <  0 && ry >  0); break;
			case 3: inQ = (rx <  0 && ry <= 0); break;
			}
			if (!inQ) continue;

			// Must be inside the disc (with margin)
			if (rx * rx + ry * ry > safeR * safeR)
				continue;

			// Must not overlap any slot
			bool tooClose = false;
			for (const auto &si : slotInfos) {
				// Perpendicular distance from the slot center-line
				const double perpDist = qAbs(si.dx * ry - si.dy * rx);
				// Projection along the slot direction
				const double proj = si.dx * rx + si.dy * ry;

				if (perpDist < slotSafe && proj > -decoSize && proj < R + decoSize) {
					tooClose = true;
					break;
				}
			}
			if (tooClose) continue;

			const double decoCx = cx + rx;
			const double decoCy = cy + ry;

			switch (fillType) {
			case 1: path.addPath(makeStarShape(decoCx, decoCy, decoSize));      break;
			case 2: path.addPath(makeSnowflakeShape(decoCx, decoCy, decoSize)); break;
			case 3: path.addPath(makeHeartShape(decoCx, decoCy, decoSize));      break;
			case 4: path.addPath(makeCircleShape(decoCx, decoCy, decoSize));     break;
			}
			++placed;
		}
	}
}

/// Draw the disc outline.  When @p hangingLoop is true the outline
/// includes a rounded tab at the 12-o'clock position with a centered hole;
/// otherwise it is a plain circle.
static void addDiscOutline(QPainterPath &path,
						   double cx, double cy, double R, double diameter,
						   bool hangingLoop, double loopHoleDia)
{
	if (!hangingLoop) {
		path.addEllipse(QPointF(cx, cy), R, R);
		return;
	}

	// Tab dimensions
	const double tabW = qMax(loopHoleDia + 4.0, 10.0);
	const double tabH = qMax(loopHoleDia + 3.0, 8.0);
	const double halfTabW = qMin(tabW / 2.0, R * 0.95);
	const double cornerR = qMin(2.0, tabW / 4.0);

	// Junction points where tab meets the disc edge
	const double juncYRel = -qSqrt(R * R - halfTabW * halfTabW);   // relative to cy
	const double juncY = cy + juncYRel;
	const double tabTopY = juncY - tabH;

	// Angle of the right junction point in Qt arc convention
	//   Qt arcTo: 0 deg = 3 o'clock, positive = counter-clockwise, units = degrees.
	const double thetaRight = qRadiansToDegrees(qAtan2(-juncYRel, halfTabW));
	// The arc goes clockwise from the right junction around the bottom
	// to the left junction (covers most of the circle).
	const double arcSweep = -(2.0 * thetaRight + 180.0);

	QPainterPath piece;

	// Start at right junction
	piece.moveTo(cx + halfTabW, juncY);

	// Arc clockwise around bottom to left junction
	const QRectF arcRect(cx - R, cy - R, diameter, diameter);
	piece.arcTo(arcRect, thetaRight, arcSweep);

	// Tab: up from left junction, across the top, down to right junction
	piece.lineTo(cx - halfTabW, tabTopY + cornerR);
	piece.quadTo(cx - halfTabW, tabTopY, cx - halfTabW + cornerR, tabTopY);
	piece.lineTo(cx + halfTabW - cornerR, tabTopY);
	piece.quadTo(cx + halfTabW, tabTopY, cx + halfTabW, tabTopY + cornerR);
	piece.lineTo(cx + halfTabW, juncY);
	piece.closeSubpath();

	// Hole centered in the tab
	const double holeR = loopHoleDia / 2.0;
	const double holeCY = tabTopY + tabH / 2.0;
	piece.addEllipse(QPointF(cx, holeCY), holeR, holeR);

	path.addPath(piece);
}

/// Build the complete interlocking-bauble geometry centered around (0,0).
static QPainterPath buildBaublePath(double diameter, int numSlices,
									double thickness, int fillType,
									int fillDensity, bool hangingLoop,
									double loopHoleDia)
{
	QPainterPath path;
	const double R = diameter / 2.0;
	const double clearance = 0.2;
	const double halfSlotW = (thickness + clearance) / 2.0;
	const double gap = 5.0;

	const QVector<double> slotAngles = computeSlotAngles(numSlices);
	const QVector<SlotInfo> slotInfos = buildSlotInfos(slotAngles);

	const double totalW = numSlices * diameter + (numSlices - 1) * gap;

	for (int disc = 0; disc < numSlices; ++disc) {
		const double cx = -totalW / 2.0 + disc * (diameter + gap) + R;
		const double cy = 0.0;

		// 1. Disc outline (with optional hanging-loop tab)
		addDiscOutline(path, cx, cy, R, diameter, hangingLoop, loopHoleDia);

		// 2. Slots
		for (int s = 0; s < slotAngles.size(); ++s) {
			const bool fromTop = (s % 2 == 0);
			addSlotRect(path, slotAngles[s], fromTop, R, halfSlotW, cx, cy);
		}

		// 3. Decorative fill
		addDecorativeFill(path, cx, cy, R,
						  fillType, fillDensity, halfSlotW, slotInfos);
	}

	return path;
}

// ─── Preview ───────────────────────────────────────────────────────────────

QVector<QPainterPath> InterlockingBaubleOverlay::generatePreviewPaths() {
	const double diameter = diameterSpin_->value();
	const int numSlices = slicesCombo_->currentIndex() + 3;
	const double thickness = thicknessSpin_->value();
	const int fillType = fillCombo_->currentIndex();
	const int fillDensity = fillDensitySpin_->value();
	const bool loop = hangingLoopCheck_->isChecked();
	const double holeDia = loopHoleSpin_->value();

	QPainterPath combined = buildBaublePath(
		diameter, numSlices, thickness, fillType, fillDensity, loop, holeDia);

	if (combined.isEmpty()) return {};
	return {centerInWorkArea(combined)};
}

// ─── Commit ────────────────────────────────────────────────────────────────

void InterlockingBaubleOverlay::commitToCanvas() {
	auto *h = host();
	if (!h->hasStructuredDoc()) return;

	const double diameter = diameterSpin_->value();
	const int numSlices = slicesCombo_->currentIndex() + 3;
	const double thickness = thicknessSpin_->value();
	const int fillType = fillCombo_->currentIndex();
	const int fillDensity = fillDensitySpin_->value();
	const bool loop = hangingLoopCheck_->isChecked();
	const double holeDia = loopHoleSpin_->value();

	QPainterPath baublePath = buildBaublePath(
		diameter, numSlices, thickness, fillType, fillDensity, loop, holeDia);

	if (baublePath.isEmpty()) return;

	// Center in work area
	const QRectF wa = h->hostWorkAreaRect();
	const QRectF b = baublePath.boundingRect();
	const QPointF delta(wa.center().x() - b.center().x(),
						wa.center().y() - b.center().y());

	laserapp::SvgDocument before = h->currentDocument();
	laserapp::SvgDocument after = h->makeGeneratorBaseDoc();
	auto layers = h->ensureGenLayers(after, 1, QStringLiteral("Interlocking Bauble"));

	QVector<int> newIndices;

	{
		laserapp::SvgShape s;
		s.type = laserapp::SvgShapeType::Path;
		s.layerIndex = layers[0];
		s.path = baublePath;
		s.translate = delta;
		s.style.stroke = after.layers[layers[0]].color;
		s.style.strokeWidth = 1.0;
		s.style.fillNone = true;
		s.outputEnabled = true;
		newIndices.push_back(after.shapes.size());
		after.shapes.push_back(std::move(s));
	}

	h->pushGeneratorCommand(QStringLiteral("Generate Interlocking Bauble"), before, after, newIndices);
	h->showStatusMessage(QStringLiteral("Interlocking bauble created: %1 mm diameter, %2 slices")
		.arg(diameter, 0, 'f', 1)
		.arg(numSlices), 3000);
}
