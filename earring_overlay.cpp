// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "earring_overlay.h"
#include "mainwindow.h"

#include <QComboBox>
#include <QCheckBox>
#include <QDoubleSpinBox>
#include <QSpinBox>
#include <QPushButton>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QRandomGenerator>
#include <QtMath>

EarringOverlay::EarringOverlay(GeneratorOverlayHost *host,
								QWidget *canvasContainer,
								QWidget *parent)
	: GeneratorOverlay(host, canvasContainer, parent) {}

// ── Form ────────────────────────────────────────────────────────────

void EarringOverlay::buildForm(QFormLayout *form) {
	styleCombo_ = new QComboBox(this);
	styleCombo_->addItems({QStringLiteral("Teardrop"), QStringLiteral("Geometric"),
						   QStringLiteral("Hoop"), QStringLiteral("Leaf"),
						   QStringLiteral("Chandelier")});
	styleCombo_->setToolTip(QStringLiteral("Earring outline shape"));
	form->addRow(QStringLiteral("Style:"), styleCombo_);

	widthSpin_ = new QDoubleSpinBox(this);
	widthSpin_->setRange(10.0, 80.0);
	widthSpin_->setDecimals(1);
	widthSpin_->setSuffix(QStringLiteral(" mm"));
	widthSpin_->setToolTip(QStringLiteral("Earring width at widest point"));
	form->addRow(QStringLiteral("Width:"), widthSpin_);

	heightSpin_ = new QDoubleSpinBox(this);
	heightSpin_->setRange(15.0, 120.0);
	heightSpin_->setDecimals(1);
	heightSpin_->setSuffix(QStringLiteral(" mm"));
	heightSpin_->setToolTip(QStringLiteral("Earring height including dangle"));
	form->addRow(QStringLiteral("Height:"), heightSpin_);

	hookHoleSpin_ = new QDoubleSpinBox(this);
	hookHoleSpin_->setRange(1.0, 5.0);
	hookHoleSpin_->setDecimals(1);
	hookHoleSpin_->setSuffix(QStringLiteral(" mm"));
	hookHoleSpin_->setToolTip(QStringLiteral("Hole for earring hook or jump ring"));
	form->addRow(QString::fromUtf8("Hook hole \u00D8:"), hookHoleSpin_);

	symmetrySpin_ = new QSpinBox(this);
	symmetrySpin_->setRange(1, 12);
	symmetrySpin_->setToolTip(QStringLiteral("Rotational symmetry order"));
	form->addRow(QStringLiteral("Symmetry:"), symmetrySpin_);

	patternCombo_ = new QComboBox(this);
	patternCombo_->addItems({
		QStringLiteral("None"),
		QStringLiteral("Mandala"),
		QStringLiteral("Starburst"),
		QStringLiteral("Gears"),
		QStringLiteral("Floral"),
		QStringLiteral("Filigree"),
		QStringLiteral("Cutouts"),
		QStringLiteral("Lattice"),
		QStringLiteral("Stained Glass"),
		QStringLiteral("Honeycomb"),
		QStringLiteral("Celtic Knot"),
		QStringLiteral("Art Deco")
	});
	patternCombo_->setToolTip(QStringLiteral("Interior design \u2014 try different seeds for variations"));
	form->addRow(QStringLiteral("Pattern:"), patternCombo_);

	densitySpin_ = new QSpinBox(this);
	densitySpin_->setRange(1, 5);
	densitySpin_->setValue(3);
	densitySpin_->setToolTip(QStringLiteral("Pattern detail level: 1 = minimal, 5 = intricate"));
	form->addRow(QStringLiteral("Density:"), densitySpin_);

	// Seed row: spin + randomize button
	auto *seedRow = new QWidget(this);
	auto *seedLay = new QHBoxLayout(seedRow);
	seedLay->setContentsMargins(0, 0, 0, 0);
	seedLay->setSpacing(4);
	seedSpin_ = new QSpinBox(seedRow);
	seedSpin_->setRange(0, 9999);
	seedSpin_->setToolTip(QStringLiteral("Design seed \u2014 each number creates a unique pattern"));
	seedLay->addWidget(seedSpin_, 1);
	randomizeBtn_ = new QPushButton(QString::fromUtf8("\U0001F3B2"), seedRow);
	randomizeBtn_->setFixedWidth(32);
	randomizeBtn_->setToolTip(QStringLiteral("Randomize \u2014 click for a new design"));
	seedLay->addWidget(randomizeBtn_);
	form->addRow(QStringLiteral("Seed:"), seedRow);

	patScaleSpin_ = new QDoubleSpinBox(this);
	patScaleSpin_->setRange(0.20, 2.00);
	patScaleSpin_->setDecimals(2);
	patScaleSpin_->setSingleStep(0.05);
	patScaleSpin_->setToolTip(QStringLiteral("Scale the pattern smaller or larger within the outline"));
	form->addRow(QStringLiteral("Pat. scale:"), patScaleSpin_);

	auto *offRow = new QWidget(this);
	auto *offLay = new QHBoxLayout(offRow);
	offLay->setContentsMargins(0, 0, 0, 0);
	offLay->setSpacing(4);
	patOffXSpin_ = new QDoubleSpinBox(offRow);
	patOffXSpin_->setRange(-20.0, 20.0);
	patOffXSpin_->setDecimals(1);
	patOffXSpin_->setSuffix(QStringLiteral(" mm"));
	patOffXSpin_->setToolTip(QStringLiteral("Shift pattern horizontally"));
	offLay->addWidget(patOffXSpin_, 1);
	patOffYSpin_ = new QDoubleSpinBox(offRow);
	patOffYSpin_->setRange(-20.0, 20.0);
	patOffYSpin_->setDecimals(1);
	patOffYSpin_->setSuffix(QStringLiteral(" mm"));
	patOffYSpin_->setToolTip(QStringLiteral("Shift pattern vertically"));
	offLay->addWidget(patOffYSpin_, 1);
	form->addRow(QStringLiteral("Pat. offset:"), offRow);

	patRotSpin_ = new QDoubleSpinBox(this);
	patRotSpin_->setRange(0.0, 360.0);
	patRotSpin_->setDecimals(1);
	patRotSpin_->setSuffix(QString::fromUtf8("\u00B0"));
	patRotSpin_->setWrapping(true);
	patRotSpin_->setToolTip(QStringLiteral("Rotate the pattern inside the outline"));
	form->addRow(QStringLiteral("Pat. rotation:"), patRotSpin_);

	wallWidthSpin_ = new QDoubleSpinBox(this);
	wallWidthSpin_->setRange(0.8, 6.0);
	wallWidthSpin_->setDecimals(1);
	wallWidthSpin_->setSingleStep(0.5);
	wallWidthSpin_->setSuffix(QStringLiteral(" mm"));
	wallWidthSpin_->setToolTip(QStringLiteral("Thickness of the border and walls between cutouts\n"
		"Thinner = more delicate / more open space\n"
		"Thicker = sturdier / less open space\n"
		"Minimum recommended: 1.0 mm for wood"));
	form->addRow(QStringLiteral("Wall width:"), wallWidthSpin_);

	inlayCombo_ = new QComboBox(this);
	inlayCombo_->addItems({QStringLiteral("None"), QStringLiteral("2-Color"), QStringLiteral("3-Color")});
	inlayCombo_->setToolTip(QStringLiteral("Cut inlay pieces from contrasting material\n"
		"2-Color: all pattern shapes cut from one inlay sheet\n"
		"3-Color: shapes split across two inlay sheets\n"
		"Adjust kerf offset in layer settings for snug fit"));
	form->addRow(QStringLiteral("Inlay:"), inlayCombo_);

	mirrorPairCheck_ = new QCheckBox(QStringLiteral("Generate mirror pair"), this);
	mirrorPairCheck_->setToolTip(QStringLiteral("Create left and right mirrored earrings side by side"));
	form->addRow(QString(), mirrorPairCheck_);

	// Connections
	for (auto *sb : {widthSpin_, heightSpin_, hookHoleSpin_,
					 patScaleSpin_, patOffXSpin_, patOffYSpin_, patRotSpin_,
					 wallWidthSpin_})
		connect(sb, qOverload<double>(&QDoubleSpinBox::valueChanged),
				this, &GeneratorOverlay::schedulePreviewUpdate);
	for (auto *isb : {symmetrySpin_, seedSpin_, densitySpin_})
		connect(isb, qOverload<int>(&QSpinBox::valueChanged),
				this, &GeneratorOverlay::schedulePreviewUpdate);
	for (auto *cb : {styleCombo_, patternCombo_, inlayCombo_})
		connect(cb, qOverload<int>(&QComboBox::currentIndexChanged),
				this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(mirrorPairCheck_, &QCheckBox::toggled,
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(randomizeBtn_, &QPushButton::clicked, this, [this]() {
		seedSpin_->setValue(QRandomGenerator::global()->bounded(10000));
	});
}

// ── Settings ────────────────────────────────────────────────────────

void EarringOverlay::loadSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	styleCombo_->setCurrentIndex(std::clamp(s.value(kb + "style", 0).toInt(), 0, 4));
	widthSpin_->setValue(s.value(kb + "widthMm", 25.0).toDouble());
	heightSpin_->setValue(s.value(kb + "heightMm", 45.0).toDouble());
	hookHoleSpin_->setValue(s.value(kb + "hookHoleMm", 2.0).toDouble());
	symmetrySpin_->setValue(std::clamp(s.value(kb + "symmetry", 4).toInt(), 1, 12));
	patternCombo_->setCurrentIndex(std::clamp(s.value(kb + "pattern", 1).toInt(), 0, 11));
	densitySpin_->setValue(std::clamp(s.value(kb + "density", 3).toInt(), 1, 5));
	seedSpin_->setValue(std::clamp(s.value(kb + "seed", 42).toInt(), 0, 9999));
	patScaleSpin_->setValue(s.value(kb + "patScale", 1.0).toDouble());
	patOffXSpin_->setValue(s.value(kb + "patOffX", 0.0).toDouble());
	patOffYSpin_->setValue(s.value(kb + "patOffY", 0.0).toDouble());
	patRotSpin_->setValue(s.value(kb + "patRot", 0.0).toDouble());
	mirrorPairCheck_->setChecked(s.value(kb + "mirrorPair", true).toBool());
	inlayCombo_->setCurrentIndex(std::clamp(s.value(kb + "inlay", 0).toInt(), 0, 2));
	wallWidthSpin_->setValue(s.value(kb + "wallWidthMm", 2.5).toDouble());
}

void EarringOverlay::saveSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	s.setValue(kb + "style", styleCombo_->currentIndex());
	s.setValue(kb + "widthMm", widthSpin_->value());
	s.setValue(kb + "heightMm", heightSpin_->value());
	s.setValue(kb + "hookHoleMm", hookHoleSpin_->value());
	s.setValue(kb + "symmetry", symmetrySpin_->value());
	s.setValue(kb + "pattern", patternCombo_->currentIndex());
	s.setValue(kb + "density", densitySpin_->value());
	s.setValue(kb + "seed", seedSpin_->value());
	s.setValue(kb + "patScale", patScaleSpin_->value());
	s.setValue(kb + "patOffX", patOffXSpin_->value());
	s.setValue(kb + "patOffY", patOffYSpin_->value());
	s.setValue(kb + "patRot", patRotSpin_->value());
	s.setValue(kb + "mirrorPair", mirrorPairCheck_->isChecked());
	s.setValue(kb + "inlay", inlayCombo_->currentIndex());
	s.setValue(kb + "wallWidthMm", wallWidthSpin_->value());
}

// ── Wall width getter ───────────────────────────────────────────────

double EarringOverlay::wallWidth() const {
	return wallWidthSpin_->value();
}

// ── Geometry helpers ────────────────────────────────────────────────

QPainterPath EarringOverlay::buildOutline() const {
	const double w = widthSpin_->value();
	const double h = heightSpin_->value();
	const int style = styleCombo_->currentIndex();
	const int sym = symmetrySpin_->value();
	QPainterPath outline;

	switch (style) {
	case 0: { // Teardrop – pointed top, rounded bottom
		outline.moveTo(0, -h / 2.0);
		outline.cubicTo(-w * 0.12, -h / 3.0,  -w / 2.0, -h / 12.0,  -w / 2.0, h / 6.0);
		outline.cubicTo(-w / 2.0,   h / 3.0,  -w * 0.25, h / 2.0,    0,       h / 2.0);
		outline.cubicTo( w * 0.25,  h / 2.0,   w / 2.0,  h / 3.0,    w / 2.0, h / 6.0);
		outline.cubicTo( w / 2.0,  -h / 12.0,  w * 0.12, -h / 3.0,   0,      -h / 2.0);
		outline.closeSubpath();
		break;
	}
	case 1: { // Geometric polygon
		const int sides = qMax(3, sym + 2);
		const double rx = w / 2.0;
		const double ry = h / 2.0;
		for (int i = 0; i < sides; ++i) {
			const double a = 2.0 * M_PI * i / sides - M_PI / 2.0;
			const QPointF pt(rx * qCos(a), ry * qSin(a));
			if (i == 0) outline.moveTo(pt);
			else outline.lineTo(pt);
		}
		outline.closeSubpath();
		break;
	}
	case 2: { // Hoop
		const double outerR = qMin(w, h) / 2.0;
		const double innerR = outerR * 0.7;
		// Two concentric circles as separate subpaths — avoids degenerate
		// bridges created by QPainterPath::subtracted().  For laser cutting
		// the physical result is identical (both circles get cut).
		outline.addEllipse(QPointF(0, 0), outerR, outerR);
		outline.addEllipse(QPointF(0, 0), innerR, innerR);
		break;
	}
	case 3: { // Leaf
		const double rx = w / 2.0;
		const double ry = h / 2.0;
		outline.moveTo(0, -ry);
		outline.cubicTo(rx, -ry * 0.5, rx, ry * 0.5, 0, ry);
		outline.cubicTo(-rx, ry * 0.5, -rx, -ry * 0.5, 0, -ry);
		outline.closeSubpath();
		break;
	}
	case 4: { // Chandelier
		const double rx = w / 2.0;
		const double tierH = h / 3.0;
		outline.addEllipse(QPointF(0, -h / 2.0 + tierH * 0.3), rx * 0.3, tierH * 0.25);
		double my = -h / 2.0 + tierH;
		outline.moveTo(0, my - tierH * 0.4);
		outline.lineTo(rx * 0.5, my);
		outline.lineTo(0, my + tierH * 0.4);
		outline.lineTo(-rx * 0.5, my);
		outline.closeSubpath();
		double by = -h / 2.0 + tierH * 2.0;
		outline.moveTo(0, by - tierH * 0.3);
		outline.cubicTo(-rx, by, -rx * 0.3, by + tierH * 0.9, 0, by + tierH);
		outline.cubicTo(rx * 0.3, by + tierH * 0.9, rx, by, 0, by - tierH * 0.3);
		outline.closeSubpath();
		outline.moveTo(0, -h / 2.0 + tierH * 0.55);
		outline.lineTo(0, my - tierH * 0.4);
		outline.moveTo(0, my + tierH * 0.4);
		outline.lineTo(0, by - tierH * 0.3);
		break;
	}
	}
	return outline;
}

QPainterPath EarringOverlay::buildHookHole() const {
	const double w = widthSpin_->value();
	const double h = heightSpin_->value();
	const double hookR = hookHoleSpin_->value() / 2.0;
	const int style = styleCombo_->currentIndex();

	double holeY;
	switch (style) {
	case 0: // Teardrop: narrow top needs hole placed a little lower
		holeY = -h / 2.0 + hookR * 3.0 + 6.0;
		break;
	case 2: {
		const double outerR = qMin(w, h) / 2.0;
		holeY = -outerR + hookR + 2.0;
		break;
	}
	case 4: {
		const double tierH = h / 3.0;
		holeY = -h / 2.0 + tierH * 0.3;
		break;
	}
	default:
		holeY = -h / 2.0 + hookR * 3.0 + 4.0;
		break;
	}
	QPainterPath hole;
	hole.addEllipse(QPointF(0, holeY), hookR, hookR);
	return hole;
}

// ── Clip score paths (lines + curves) to a closed outline ───────────

static QPainterPath clipScoreToOutline(const QPainterPath &score,
									   const QPainterPath &outline) {
	// Flatten curves to polygons, then clip each line segment
	QPainterPath result;
	const QList<QPolygonF> subpaths = score.toSubpathPolygons();
	for (const QPolygonF &poly : subpaths) {
		if (poly.size() < 2) continue;
		for (int i = 0; i < poly.size() - 1; ++i) {
			const QPointF &a = poly[i];
			const QPointF &b = poly[i + 1];
			const bool ai = outline.contains(a);
			const bool bi = outline.contains(b);
			if (ai && bi) {
				result.moveTo(a);
				result.lineTo(b);
			} else if (ai && !bi) {
				QPointF lo = a, hi = b;
				for (int k = 0; k < 14; ++k) {
					QPointF m = (lo + hi) * 0.5;
					if (outline.contains(m)) lo = m; else hi = m;
				}
				result.moveTo(a);
				result.lineTo(lo);
			} else if (!ai && bi) {
				QPointF lo = a, hi = b;
				for (int k = 0; k < 14; ++k) {
					QPointF m = (lo + hi) * 0.5;
					if (outline.contains(m)) hi = m; else lo = m;
				}
				result.moveTo(hi);
				result.lineTo(b);
			}
		}
	}
	return result;
}

// ── Inset a closed path inward by a uniform distance ────────────────
// Used to create a border margin inside the earring outline.
// Works by computing per-vertex inward normals on the flattened polygon
// and offsetting each vertex along the bisector of adjacent edge normals.

static QPainterPath insetPath(const QPainterPath &path, double insetMm) {
	if (insetMm <= 0.0 || path.isEmpty()) return path;
	const QList<QPolygonF> polys = path.toSubpathPolygons();
	QPainterPath result;
	for (const QPolygonF &poly : polys) {
		int n = poly.size();
		if (n < 3) continue;
		// Skip duplicate closing vertex
		auto ptDist = [](const QPointF &a, const QPointF &b) {
			return qSqrt((a.x()-b.x())*(a.x()-b.x()) + (a.y()-b.y())*(a.y()-b.y()));
		};
		if (n > 1 && ptDist(poly.first(), poly.last()) < 0.01)
			n--;
		if (n < 3) continue;

		// Signed area: positive = CW in screen coords, negative = CCW
		double area2 = 0;
		for (int i = 0; i < n; i++) {
			const QPointF &a = poly[i];
			const QPointF &b = poly[(i + 1) % n];
			area2 += a.x() * b.y() - b.x() * a.y();
		}
		// Inward normal direction depends on winding
		const double sign = (area2 > 0) ? -1.0 : 1.0;

		QPolygonF insetPoly;
		for (int i = 0; i < n; i++) {
			const QPointF &prev = poly[(i - 1 + n) % n];
			const QPointF &curr = poly[i];
			const QPointF &next = poly[(i + 1) % n];
			QPointF d1 = curr - prev;
			QPointF d2 = next - curr;
			double l1 = qSqrt(d1.x() * d1.x() + d1.y() * d1.y());
			double l2 = qSqrt(d2.x() * d2.x() + d2.y() * d2.y());
			if (l1 < 1e-9 || l2 < 1e-9) { insetPoly << curr; continue; }
			d1 /= l1;
			d2 /= l2;
			// Inward normals for each edge
			QPointF n1(sign * d1.y(), -sign * d1.x());
			QPointF n2(sign * d2.y(), -sign * d2.x());
			// Bisector of adjacent normals
			QPointF bis = n1 + n2;
			double lb = qSqrt(bis.x() * bis.x() + bis.y() * bis.y());
			if (lb < 1e-9) { insetPoly << curr; continue; }
			bis /= lb;
			// Miter distance; clamp at sharp angles to avoid huge spikes
			double cosHalf = qMax(0.25, n1.x() * bis.x() + n1.y() * bis.y());
			double offset = insetMm / cosHalf;
			insetPoly << (curr + bis * offset);
		}
		if (insetPoly.size() >= 3) {
			result.addPolygon(insetPoly);
			result.closeSubpath();
		}
	}
	return result;
}

// ── Seed-driven interior patterns ───────────────────────────────────

EarringPatterns EarringOverlay::buildPattern() const {
	const int pattern = patternCombo_->currentIndex();
	const int style = styleCombo_->currentIndex();
	if (pattern == 0) return {};
	if (style == 2 || style == 4) return {};

	const double w = widthSpin_->value();
	const double h = heightSpin_->value();
	const int sym = qMax(3, symmetrySpin_->value());
	const int density = densitySpin_->value();
	const int seed = seedSpin_->value();
	const double scl = (style == 0) ? 0.50 : 0.55;
	double rx = w / 2.0 * scl;
	double ry = h / 2.0 * scl;
	double minR = qMin(rx, ry);
	const double patCy = (style == 0) ? h * 0.08 : 0.0;

	QRandomGenerator rng(static_cast<quint32>(seed));

	EarringPatterns r;

	switch (pattern) {
	case 1: { // ── Mandala ──
		// Boho laser-cut earring: concentric inset rings sliced by radial
		// rib bridges at a global set of angles.  Inner bands use fewer
		// ribs (always a divisor of n) so petals stay large.  All inner-
		// band ribs align with a subset of outer-band ribs — the classic
		// mandala lattice look.
		//
		// No stagger — visual interest comes from the changing petal count
		// across bands and the contour-following petal shapes.

		const QPainterPath outline = buildOutline();
		const double ww = wallWidth();
		const int n = sym;

		// ── 1. Polygon centroid (area-weighted) ──
		QPointF ctr;
		{
			const QList<QPolygonF> polys = outline.toSubpathPolygons();
			const QPolygonF *best = nullptr;
			for (const QPolygonF &p : polys)
				if (!best || p.size() > best->size()) best = &p;
			if (!best || best->size() < 3) break;
			const QPolygonF &poly = *best;
			double A = 0, cx = 0, cy = 0;
			for (int i = 0, nv = poly.size() - 1; i < nv; ++i) {
				double cross = poly[i].x() * poly[i+1].y()
				             - poly[i+1].x() * poly[i].y();
				A += cross;
				cx += (poly[i].x() + poly[i+1].x()) * cross;
				cy += (poly[i].y() + poly[i+1].y()) * cross;
			}
			if (qAbs(A) < 1e-6) break;
			ctr = QPointF(cx / (3.0 * A), cy / (3.0 * A));
		}

		// ── 2. Find max usable inset depth ──
		double maxUsable = ww;
		for (double d = ww + 0.3; d < 80.0; d += 0.3) {
			QPainterPath p = insetPath(outline, d);
			if (p.isEmpty()) break;
			QRectF bb = p.boundingRect();
			if (bb.width() < kMinHoleDiaMm || bb.height() < kMinHoleDiaMm)
				break;
			maxUsable = d;
		}
		double avail = maxUsable - ww;
		if (avail < kMinHoleDiaMm + ww) break;

		// ── 3. Band layout (density → number of concentric rings) ──
		int numBands = qMax(1, qMin(5, density));
		double cellDepth;
		while (numBands > 1) {
			cellDepth = (avail - (numBands - 1) * ww) / numBands;
			if (cellDepth >= kMinHoleDiaMm + ww) break;
			--numBands;
		}
		cellDepth = (avail - qMax(0, numBands - 1) * ww) / numBands;
		if (cellDepth < kMinHoleDiaMm) break;

		// ── 4. Global rib angles + divisor cascade ──
		const double ribBase = -M_PI_2;   // first rib points up (hook)
		const double farR = outline.boundingRect().width()
		                  + outline.boundingRect().height();
		const double hw = ww / 2.0;

		// Descending divisors of n (≥ 2), for harmonic rib reduction
		QVector<int> divisors;
		for (int d = n; d >= 2; --d)
			if (n % d == 0) divisors.push_back(d);
		// For primes (only divisor is n itself), add n/2, n/3 fallbacks
		if (divisors.size() == 1) {
			int h = qMax(2, n / 2);
			if (!divisors.contains(h)) divisors.push_back(h);
			int t = qMax(2, n / 3);
			if (!divisors.contains(t)) divisors.push_back(t);
			std::sort(divisors.begin(), divisors.end(), std::greater<int>());
		}

		// Build bridge set for a given rib count (subset of global angles)
		auto makeBridges = [&](int bandN) {
			QPainterPath br;
			for (int s = 0; s < bandN; ++s) {
				double ang = ribBase + s * 2.0 * M_PI / bandN;
				double dx = qCos(ang), dy = qSin(ang);
				double nx = -dy, ny = dx;
				QPainterPath strip;
				strip.moveTo(ctr.x() + nx * hw - dx * farR,
				             ctr.y() + ny * hw - dy * farR);
				strip.lineTo(ctr.x() + nx * hw + dx * farR,
				             ctr.y() + ny * hw + dy * farR);
				strip.lineTo(ctr.x() - nx * hw + dx * farR,
				             ctr.y() - ny * hw + dy * farR);
				strip.lineTo(ctr.x() - nx * hw - dx * farR,
				             ctr.y() - ny * hw - dy * farR);
				strip.closeSubpath();
				br.addPath(strip);
			}
			return br;
		};

		// ── 5. Generate petal cells per band ──
		for (int bi = 0; bi < numBands; ++bi) {
			double outerDist = ww + bi * (cellDepth + ww);
			double innerDist = outerDist + cellDepth;

			QPainterPath outerRing = insetPath(outline, outerDist);
			QPainterPath innerRing = insetPath(outline, innerDist);
			if (outerRing.isEmpty() || innerRing.isEmpty()) continue;

			// Approximate circumference of inner ring
			double innerCirc = 0;
			{
				const QList<QPolygonF> polys = innerRing.toSubpathPolygons();
				for (const QPolygonF &p : polys)
					for (int i = 0; i < p.size() - 1; ++i) {
						double ddx = p[i+1].x() - p[i].x();
						double ddy = p[i+1].y() - p[i].y();
						innerCirc += qSqrt(ddx * ddx + ddy * ddy);
					}
			}

			// Each cell needs ≥ (ww + kMinHoleDiaMm) of arc at inner ring
			int maxRibs = qMax(2, static_cast<int>(
				innerCirc / (ww + kMinHoleDiaMm)));

			// Pick largest harmonic divisor that fits
			int bandN = 0;
			for (int d : divisors) {
				if (d <= maxRibs) { bandN = d; break; }
			}
			if (bandN < 2) continue; // can't fit even 2 ribs → skip band

			QPainterPath bandBridges = makeBridges(bandN);

			// Band = annular area between the two rings
			QPainterPath band = outerRing.subtracted(innerRing);
			if (band.isEmpty()) continue;

			// Subtract rib bridges → petal cells
			QPainterPath cells = band.subtracted(bandBridges);
			if (cells.isEmpty()) continue;

			// Validate each cell individually
			const QList<QPolygonF> cellPolys = cells.toSubpathPolygons();
			for (const QPolygonF &poly : cellPolys) {
				if (poly.size() < 3) continue;
				QPainterPath onePetal;
				onePetal.addPolygon(poly);
				onePetal.closeSubpath();
				QRectF bb = onePetal.boundingRect();
				if (bb.width() < kMinHoleDiaMm ||
				    bb.height() < kMinHoleDiaMm) continue;
				auto &tgt = (bi % 2 == 0) ? r.fillA : r.fillB;
				tgt.addPath(onePetal);
			}
		}

		// ── 6. Center cutout (circle) ──
		{
			QPainterPath cp = insetPath(outline, maxUsable);
			if (!cp.isEmpty()) {
				QRectF cb = cp.boundingRect();
				QPointF cc = cb.center();
				double cR = qMin(cb.width(), cb.height()) * 0.45;
				if (cR >= kMinHoleDiaMm * 0.5)
					r.fillB.addEllipse(cc, cR, cR);
			}
		}

		break;
	}

	case 2: { // ── Starburst ──
		const int rays = sym * (1 + density / 3);
		const double baseAngle = rng.generateDouble() * M_PI;
		for (int i = 0; i < rays; ++i) {
			const double a = 2.0 * M_PI * i / rays + baseAngle;
			const double lenFactor = 0.5 + rng.generateDouble() * 0.5;
			const double len = minR * lenFactor;
			r.score.moveTo(0, 0);
			r.score.lineTo(len * qCos(a), len * qSin(a));
			if (density >= 3 && rng.bounded(3) > 0) {
				const double midLen = len * (0.4 + rng.generateDouble() * 0.3);
				const double spurLen = minR * 0.12;
				const double mx = midLen * qCos(a);
				const double my = midLen * qSin(a);
				const double pa = a + M_PI / 2.0;
				r.score.moveTo(mx - spurLen * qCos(pa), my - spurLen * qSin(pa));
				r.score.lineTo(mx + spurLen * qCos(pa), my + spurLen * qSin(pa));
			}
		}
		if (density >= 2) {
			const double ringR = minR * (0.6 + rng.generateDouble() * 0.25);
			r.score.addEllipse(QPointF(0, 0), ringR * rx / minR, ringR * ry / minR);
		}
		break;
	}

	case 3: { // ── Gears ──
		auto addGear = [](QPainterPath &tgt, double cx, double cy, double gr, int teeth) {
			const double toothDepth = gr * 0.25;
			const double aStep = 2.0 * M_PI / (teeth * 2);
			for (int t = 0; t < teeth * 2; ++t) {
				const double a1 = aStep * t;
				const double a2 = aStep * (t + 1);
				const double r1 = (t % 2 == 0) ? gr : gr - toothDepth;
				const double r2 = (t % 2 == 0) ? gr - toothDepth : gr;
				if (t == 0) tgt.moveTo(cx + r1 * qCos(a1), cy + r1 * qSin(a1));
				else tgt.lineTo(cx + r1 * qCos(a1), cy + r1 * qSin(a1));
				tgt.lineTo(cx + r2 * qCos(a2), cy + r2 * qSin(a2));
			}
			tgt.closeSubpath();
			tgt.addEllipse(QPointF(cx, cy), gr * 0.15, gr * 0.15);
		};

		const double mainR = minR * (0.3 + 0.1 * density / 5.0);
		const int mainTeeth = 6 + rng.bounded(6) + density;
		const double gearAngle = rng.generateDouble() * M_PI;
		addGear(r.fillA, 0, 0, mainR, mainTeeth);

		const int satCount = qMin(sym, density + 1);
		for (int s = 0; s < satCount; ++s) {
			const double sa = 2.0 * M_PI * s / satCount + gearAngle;
			const double satR = mainR * (0.4 + rng.generateDouble() * 0.3);
			const double dist = mainR + satR + 0.5;
			if (dist + satR > minR * 0.95) continue;
			const int satTeeth = qMax(4, static_cast<int>(satR / mainR * mainTeeth));
			addGear(r.fillB, dist * qCos(sa), dist * qSin(sa), satR, satTeeth);
		}
		break;
	}

	case 4: { // ── Floral ──
		const int petals = sym + rng.bounded(3);
		const double petalLen = minR * (0.55 + density * 0.08);
		const double petalWidth = minR * (0.2 + rng.generateDouble() * 0.15);
		const double baseAngle = rng.generateDouble() * 2.0 * M_PI / petals;
		for (int p = 0; p < petals; ++p) {
			const double a = 2.0 * M_PI * p / petals + baseAngle;
			const double tipX = petalLen * qCos(a);
			const double tipY = petalLen * qSin(a);
			const double perpA = a + M_PI / 2.0;
			const double bx1 = petalWidth * qCos(perpA);
			const double by1 = petalWidth * qSin(perpA);
			r.fillA.moveTo(-bx1, -by1);
			r.fillA.quadTo(tipX, tipY, bx1, by1);
			r.fillA.quadTo(0, 0, -bx1, -by1);
			r.fillA.closeSubpath();
		}
		r.fillB.addEllipse(QPointF(0, 0), minR * 0.18, minR * 0.18);
		if (density >= 3) {
			const double dotRingR = minR * 0.35;
			const double dotR = minR * 0.04;
			const int dots = petals * 2;
			for (int d = 0; d < dots; ++d) {
				const double da = 2.0 * M_PI * d / dots + baseAngle + M_PI / petals;
				r.fillB.addEllipse(QPointF(dotRingR * qCos(da), dotRingR * qSin(da)), dotR, dotR);
			}
		}
		break;
	}

	case 5: { // ── Filigree ──
		const int rings = 2 + density / 2;
		for (int i = 1; i <= rings; ++i) {
			const double s = 1.0 - i * (0.7 / (rings + 1));
			r.score.addEllipse(QPointF(0, 0), rx * s, ry * s);
		}
		const int curls = sym + rng.bounded(4);
		for (int c = 0; c < curls; ++c) {
			const double a = 2.0 * M_PI * c / curls + rng.generateDouble() * 0.5;
			const double r1 = minR * 0.3;
			const double r2 = minR * 0.6;
			const double curlAngle = 0.3 + rng.generateDouble() * 0.4;
			r.score.moveTo(r1 * qCos(a), r1 * qSin(a));
			r.score.cubicTo(
				r1 * 1.5 * qCos(a + curlAngle), r1 * 1.5 * qSin(a + curlAngle),
				r2 * 0.8 * qCos(a - curlAngle), r2 * 0.8 * qSin(a - curlAngle),
				r2 * qCos(a), r2 * qSin(a)
			);
		}
		break;
	}

	case 6: { // ── Cutouts ──
		const int ringCount = 1 + density / 2;
		for (int ring = 1; ring <= ringCount; ++ring) {
			auto &tgt = (ring % 2 == 1) ? r.fillA : r.fillB;
			const double frac = static_cast<double>(ring) / (ringCount + 1);
			const double dist = minR * frac;
			const int n = sym + ring * 2 + rng.bounded(3);
			const double cr = qMin(minR * 0.1, dist * M_PI / n * 0.8);
			const double angleOff = rng.generateDouble() * 2.0 * M_PI / n;
			for (int i = 0; i < n; ++i) {
				const double a = 2.0 * M_PI * i / n + angleOff;
				tgt.addEllipse(QPointF(dist * qCos(a), dist * qSin(a)), cr, cr);
			}
		}
		if (density >= 3)
			r.fillA.addEllipse(QPointF(0, 0), minR * 0.08, minR * 0.08);
		break;
	}

	case 7: { // ── Lattice ──
		const double angle = rng.generateDouble() * M_PI / 4.0;
		const double step = qMin(w, h) * (0.2 - density * 0.025);
		const double cosA = qCos(angle);
		const double sinA = qSin(angle);
		const double extent = qMax(rx, ry) * 1.2;
		auto clipLine = [&](double x0, double y0, double x1, double y1) {
			const int steps = 20;
			bool inside = false;
			double px = 0, py = 0;
			for (int i = 0; i <= steps; ++i) {
				const double t = static_cast<double>(i) / steps;
				const double cx = x0 + (x1 - x0) * t;
				const double cy = y0 + (y1 - y0) * t;
				const bool nowIn = (cx * cx) / (rx * rx) + (cy * cy) / (ry * ry) <= 1.0;
				if (nowIn && !inside) {
					px = cx; py = cy;
					inside = true;
				} else if (!nowIn && inside) {
					r.score.moveTo(px, py);
					r.score.lineTo(cx, cy);
					inside = false;
				}
			}
			if (inside) {
				r.score.moveTo(px, py);
				r.score.lineTo(x1, y1);
			}
		};
		for (double d = -extent; d <= extent; d += step) {
			clipLine(d * cosA - extent * sinA, d * sinA + extent * cosA,
					 d * cosA + extent * sinA, d * sinA - extent * cosA);
			clipLine(-d * sinA - extent * cosA, d * cosA + extent * sinA,
					 -d * sinA + extent * cosA, d * cosA - extent * sinA);
		}
		break;
	}

	case 8: { // ── Stained Glass (Voronoi) ──
		// Generate seed points, compute Voronoi-like cells clipped to pattern bounds
		const int nPts = density * 3 + sym;
		struct Pt { double x, y; };
		QVector<Pt> pts;
		pts.reserve(nPts);
		for (int i = 0; i < nPts; ++i) {
			for (int attempt = 0; attempt < 20; ++attempt) {
				double px = (rng.generateDouble() * 2.0 - 1.0) * rx * 0.85;
				double py = (rng.generateDouble() * 2.0 - 1.0) * ry * 0.85;
				if ((px * px) / (rx * rx) + (py * py) / (ry * ry) <= 0.75) {
					pts.push_back({px, py});
					break;
				}
			}
		}
		// For each pair of adjacent seed points, draw the perpendicular bisector
		// clipped to the ellipse — approximates Voronoi edges
		const double maxDist = minR * (0.7 / qSqrt(double(nPts)));
		for (int i = 0; i < pts.size(); ++i) {
			for (int j = i + 1; j < pts.size(); ++j) {
				const double dx = pts[j].x - pts[i].x;
				const double dy = pts[j].y - pts[i].y;
				const double d = qSqrt(dx * dx + dy * dy);
				if (d > maxDist * 3.0) continue;
				// Midpoint
				const double mx = (pts[i].x + pts[j].x) * 0.5;
				const double my = (pts[i].y + pts[j].y) * 0.5;
				// Perpendicular direction
				const double nx = -dy / d;
				const double ny = dx / d;
				const double halfLen = d * 0.8;
				const double x0 = mx - nx * halfLen;
				const double y0 = my - ny * halfLen;
				const double x1 = mx + nx * halfLen;
				const double y1 = my + ny * halfLen;
				// Clip segment to ellipse
				bool started = false;
				double sx = 0, sy = 0;
				const int segs = 12;
				for (int k = 0; k <= segs; ++k) {
					const double t = static_cast<double>(k) / segs;
					const double cx = x0 + (x1 - x0) * t;
					const double cy = y0 + (y1 - y0) * t;
					const bool in = (cx * cx) / (rx * rx) + (cy * cy) / (ry * ry) <= 1.0;
					if (in && !started) { sx = cx; sy = cy; started = true; }
					else if (!in && started) {
						r.score.moveTo(sx, sy);
						r.score.lineTo(cx, cy);
						started = false;
					}
				}
				if (started) {
					r.score.moveTo(sx, sy);
					r.score.lineTo(x1, y1);
				}
			}
		}
		// Cells as filled circles at seed points (for inlay)
		const double cellR = minR * 0.06 * (1.0 + density * 0.1);
		for (int i = 0; i < pts.size(); ++i) {
			auto &tgt = (i % 2 == 0) ? r.fillA : r.fillB;
			tgt.addEllipse(QPointF(pts[i].x, pts[i].y), cellR, cellR);
		}
		break;
	}

	case 9: { // ── Honeycomb ──
		const double cellSize = minR * (0.22 - density * 0.02);
		const double hexH = cellSize * qSqrt(3.0);
		const double colW = cellSize * 1.5;
		int col = 0;
		for (double cx = -rx; cx <= rx; cx += colW) {
			const double yOff = (col % 2 == 0) ? 0.0 : hexH * 0.5;
			for (double cy = -ry + yOff; cy <= ry; cy += hexH) {
				if ((cx * cx) / (rx * rx) + (cy * cy) / (ry * ry) > 0.85) continue;
				// Build closed hexagon
				QPainterPath hex;
				for (int v = 0; v < 6; ++v) {
					const double a = M_PI / 3.0 * v + M_PI / 6.0;
					const double hx = cx + cellSize * qCos(a);
					const double hy = cy + cellSize * qSin(a);
					if (v == 0) hex.moveTo(hx, hy);
					else hex.lineTo(hx, hy);
				}
				hex.closeSubpath();
				// Alternate A/B for 3-color inlay
				auto &tgt = ((col + static_cast<int>((cy - (-ry + yOff)) / hexH)) % 2 == 0)
					? r.fillA : r.fillB;
				tgt.addPath(hex);
			}
			++col;
		}
		break;
	}

	case 10: { // ── Celtic Knot ──
		// Interlocking loops arranged radially
		const int lobes = sym;
		const double lobeR = minR * (0.25 + density * 0.04);
		const double ringDist = minR * 0.45;
		const double bandW = minR * 0.06;
		const double lobeAngleOff = rng.generateDouble() * 2.0 * M_PI / lobes;
		// Draw interlocking pairs of ellipses per lobe
		for (int i = 0; i < lobes; ++i) {
			const double a = 2.0 * M_PI * i / lobes + lobeAngleOff;
			const double lcx = ringDist * qCos(a);
			const double lcy = ringDist * qSin(a);
			// Emit outer and inner circles as separate subpaths instead
			// of subtracted() to avoid degenerate winding bridges.
			auto &tgt = (i % 2 == 0) ? r.fillA : r.fillB;
			tgt.addEllipse(QPointF(lcx, lcy), lobeR, lobeR);
			if (lobeR - bandW > 0)
				tgt.addEllipse(QPointF(lcx, lcy), lobeR - bandW, lobeR - bandW);
		}
		// Central ring connecting the lobes
		const double centerOuter = ringDist * 0.5;
		const double centerInner = centerOuter - bandW;
		if (centerInner > 0) {
			r.score.addEllipse(QPointF(0, 0), centerOuter, centerOuter);
			r.score.addEllipse(QPointF(0, 0), centerInner, centerInner);
		}
		break;
	}

	case 11: { // ── Art Deco ──
		// Fan arcs radiating from bottom center + stepped geometric borders
		const int fans = sym + rng.bounded(3);
		const double fanAngle = M_PI / fans;
		const double baseAngle = rng.generateDouble() * fanAngle;
		const int arcs = 2 + density / 2;
		// Radiating fan lines from center
		for (int f = 0; f <= fans; ++f) {
			const double a = -M_PI / 2.0 + fanAngle * f + baseAngle - M_PI * 0.5;
			r.score.moveTo(0, 0);
			r.score.lineTo(minR * 0.85 * qCos(a), minR * 0.85 * qSin(a));
		}
		// Concentric arcs between fan lines
		for (int a = 1; a <= arcs; ++a) {
			const double arcR = minR * 0.85 * a / (arcs + 1);
			// Draw arc segments between each pair of fan lines
			for (int f = 0; f < fans; ++f) {
				const double a1 = -M_PI / 2.0 + fanAngle * f + baseAngle - M_PI * 0.5;
				const double a2 = a1 + fanAngle;
				// Build arc as small line segments
				const int segs = 8;
				QPainterPath arc;
				for (int s = 0; s <= segs; ++s) {
					const double t = a1 + (a2 - a1) * s / segs;
					const double px = arcR * qCos(t);
					const double py = arcR * qSin(t);
					if (s == 0) arc.moveTo(px, py);
					else arc.lineTo(px, py);
				}
				r.score.addPath(arc);
			}
		}
		// Stepped border rectangles (Art Deco motif)
		if (density >= 3) {
			const int steps = density - 1;
			for (int s = 1; s <= steps; ++s) {
				const double frac = 0.3 + 0.5 * s / steps;
				const double bx = rx * frac;
				const double by = ry * frac;
				// Emit the rectangle directly — the score paths are clipped
				// to the earring outline later by clipScoreToOutline(), so
				// we don't need a boolean intersect with an ellipse here.
				QPainterPath rect;
				rect.addRect(-bx, -by, bx * 2, by * 2);
				r.score.addPath(rect);
			}
		}
		break;
	}
	} // end switch

	// Shift radial patterns down for teardrop shape (does not apply to
	// outline-conforming patterns like Mandala which use buildOutline()).
	if (patCy != 0.0 && pattern != 1) {
		QTransform t;
		t.translate(0, patCy);
		r.score = t.map(r.score);
		r.fillA = t.map(r.fillA);
		r.fillB = t.map(r.fillB);
	}

	return r;
}

// ── Combined earring path (preview) ────────────────────────────────

QPainterPath EarringOverlay::buildEarringPath() const {
	QPainterPath outline = buildOutline();
	auto pat = buildPattern();

	// Apply user pattern transform
	const double ps = patScaleSpin_->value();
	const double pox = patOffXSpin_->value();
	const double poy = patOffYSpin_->value();
	const double prot = patRotSpin_->value();
	if (ps != 1.0 || pox != 0.0 || poy != 0.0 || prot != 0.0) {
		QTransform ux;
		ux.translate(pox, poy);
		ux.rotate(prot);
		ux.scale(ps, ps);
		pat.score = ux.map(pat.score);
		pat.fillA = ux.map(pat.fillA);
		pat.fillB = ux.map(pat.fillB);
	}

	// Clip to inset outline (pattern fills earring minus border)
	QPainterPath inset = insetPath(outline, wallWidth());
	pat.score = clipScoreToOutline(pat.score, inset);
	if (!pat.fillA.isEmpty())
		pat.fillA = inset.intersected(pat.fillA);
	if (!pat.fillB.isEmpty())
		pat.fillB = inset.intersected(pat.fillB);

	QPainterPath fillAll;
	fillAll.addPath(pat.fillA);
	fillAll.addPath(pat.fillB);

	QPainterPath combined;
	const int inlay = inlayCombo_->currentIndex();
	if (!fillAll.isEmpty()) {
		// Always use boolean subtraction for accurate preview
		combined.addPath(outline.subtracted(fillAll));
	} else {
		combined.addPath(outline);
	}

	if (styleCombo_->currentIndex() == 3) {
		const double rx = widthSpin_->value() / 2.0;
		const double ry = heightSpin_->value() / 2.0;
		QPainterPath veins;
		veins.moveTo(0, -ry * 0.8);
		veins.lineTo(0, ry * 0.8);
		for (int i = 1; i <= 4; ++i) {
			double fy = -ry * 0.6 + i * (ry * 1.2 / 5.0);
			double vx = rx * 0.5 * (1.0 - qAbs(fy) / ry);
			veins.moveTo(0, fy);
			veins.lineTo(vx, fy - ry * 0.1);
			veins.moveTo(0, fy);
			veins.lineTo(-vx, fy - ry * 0.1);
		}
		combined.addPath(veins);
	}

	combined.addPath(pat.score);
	combined.addPath(buildHookHole());
	return combined;
}

QVector<QPainterPath> EarringOverlay::generatePreviewPaths() {
	QPainterPath single = buildEarringPath();
	if (single.isEmpty()) return {};

	if (mirrorPairCheck_->isChecked()) {
		const double spacing = widthSpin_->value() + 5.0;
		QPainterPath pair;
		QTransform tLeft;
		tLeft.translate(-spacing / 2.0, 0);
		pair.addPath(tLeft.map(single));
		QTransform tRight;
		tRight.translate(spacing / 2.0, 0);
		tRight.scale(-1, 1);
		pair.addPath(tRight.map(single));
		return {centerInWorkArea(pair)};
	}
	return {centerInWorkArea(single)};
}

// ── Commit ──────────────────────────────────────────────────────────

void EarringOverlay::commitToCanvas() {
	auto *h = host();
	if (!h->hasStructuredDoc()) return;

	laserapp::SvgDocument before = h->currentDocument();
	laserapp::SvgDocument after = h->makeGeneratorBaseDoc();

	const int inlay = inlayCombo_->currentIndex();
	const int layerCount = (inlay == 2) ? 4 : 3;
	auto layers = h->ensureGenLayers(after, layerCount, QStringLiteral("Earring"));

	after.layers[layers[0]].opType = laserapp::LayerOperationType::Cut;
	after.layers[layers[1]].opType = laserapp::LayerOperationType::Engrave; // Score (vector trace, low power)
	if (inlay == 0) {
		after.layers[layers[2]].opType = laserapp::LayerOperationType::Engrave;
	} else {
		after.layers[layers[2]].opType = laserapp::LayerOperationType::Cut;
		if (inlay == 2)
			after.layers[layers[3]].opType = laserapp::LayerOperationType::Cut;
	}

	const QPointF delta = h->hostWorkAreaRect().center();
	QVector<int> newIndices;

	// Emit a single subpath as one SvgShape.
	auto emitOne = [&](const QPainterPath &path, int layerIdx) {
		if (path.isEmpty()) return;
		laserapp::SvgShape s;
		s.type = laserapp::SvgShapeType::Path;
		s.layerIndex = layerIdx;
		s.path = path;
		s.translate = delta;
		s.style.stroke = after.layers[layerIdx].color;
		s.style.fillNone = true;
		newIndices.push_back(after.shapes.size());
		after.shapes.push_back(std::move(s));
	};

	// Decompose a (possibly multi-subpath) QPainterPath into separate, clean
	// shapes.  Qt boolean ops (intersected / subtracted) can produce degenerate
	// connecting edges between disjoint contours.  We flatten to polygons with
	// toSubpathPolygons() to strip those artefacts, then emit one SvgShape per
	// polygon.  This ensures the gcode generator sees clean, closed contours
	// with proper G0 rapids between them.
	auto addShape = [&](const QPainterPath &path, int layerIdx) {
		if (path.isEmpty()) return;
		const QList<QPolygonF> polys = path.toSubpathPolygons();
		for (const QPolygonF &poly : polys) {
			if (poly.size() < 2) continue;
			QPainterPath sp;
			sp.addPolygon(poly);
			sp.closeSubpath();
			emitOne(sp, layerIdx);
		}
	};

	// For score/engrave lines that are intentionally open segments, don't
	// force closure — split at MoveTo boundaries instead.
	auto addScoreShape = [&](const QPainterPath &path, int layerIdx) {
		if (path.isEmpty()) return;
		const int n = path.elementCount();
		QPainterPath cur;
		for (int i = 0; i < n; ++i) {
			const QPainterPath::Element &e = path.elementAt(i);
			switch (e.type) {
			case QPainterPath::MoveToElement:
				if (!cur.isEmpty()) {
					emitOne(cur, layerIdx);
					cur = QPainterPath();
				}
				cur.moveTo(e.x, e.y);
				break;
			case QPainterPath::LineToElement:
				cur.lineTo(e.x, e.y);
				break;
			case QPainterPath::CurveToElement: {
				const auto &c1 = path.elementAt(i + 1);
				const auto &c2 = path.elementAt(i + 2);
				cur.cubicTo(e.x, e.y, c1.x, c1.y, c2.x, c2.y);
				i += 2;
				break;
			}
			default:
				break;
			}
		}
		if (!cur.isEmpty())
			emitOne(cur, layerIdx);
	};

	// Build geometry
	QPainterPath outline = buildOutline();
	QPainterPath insetOutline = insetPath(outline, wallWidth());
	QPainterPath hookHole = buildHookHole();
	auto pat = buildPattern();

	// Apply user pattern transform
	const double ps = patScaleSpin_->value();
	const double pox = patOffXSpin_->value();
	const double poy = patOffYSpin_->value();
	const double prot = patRotSpin_->value();
	if (ps != 1.0 || pox != 0.0 || poy != 0.0 || prot != 0.0) {
		QTransform ux;
		ux.translate(pox, poy);
		ux.rotate(prot);
		ux.scale(ps, ps);
		pat.score = ux.map(pat.score);
		pat.fillA = ux.map(pat.fillA);
		pat.fillB = ux.map(pat.fillB);
	}

	// ── Clip fills to outline ────────────────────────────────────────────
	// Qt boolean ops (intersected / subtracted) produce degenerate winding-rule
	// bridges inside a single subpath.  The gcode generator cannot distinguish
	// these bridges from real geometry, so they appear as unwanted laser cuts.
	//
	// Instead we decompose each fill path into individual sub-shapes FIRST
	// (via toSubpathPolygons), clip each simple polygon to the outline with
	// intersected(), and collect the clean results.  Because each input is a
	// single simple polygon, the intersection result is also a single simple
	// polygon — no bridges.
	auto clipFillToOutline = [&insetOutline](const QPainterPath &fill) -> QVector<QPainterPath> {
		QVector<QPainterPath> result;
		const QList<QPolygonF> polys = fill.toSubpathPolygons();
		for (const QPolygonF &poly : polys) {
			if (poly.size() < 3) continue;
			QPainterPath onePoly;
			onePoly.addPolygon(poly);
			onePoly.closeSubpath();
			QPainterPath clipped = insetOutline.intersected(onePoly);
			if (clipped.isEmpty()) continue;
			// Decompose the clipped result too — intersection of two simple
			// polygons can produce at most one contour, but be defensive.
			const QList<QPolygonF> clippedPolys = clipped.toSubpathPolygons();
			for (const QPolygonF &cp : clippedPolys) {
				if (cp.size() < 3) continue;
				QPainterPath sp;
				sp.addPolygon(cp);
				sp.closeSubpath();
				result.push_back(sp);
			}
		}
		return result;
	};

	pat.score = clipScoreToOutline(pat.score, insetOutline);
	QVector<QPainterPath> clippedFillA, clippedFillB;
	if (!pat.fillA.isEmpty())
		clippedFillA = clipFillToOutline(pat.fillA);
	if (!pat.fillB.isEmpty())
		clippedFillB = clipFillToOutline(pat.fillB);

	// Merge all clipped fills and boolean-subtract from outline so the
	// laser traces each shared edge exactly once (no double-cutting).
	QPainterPath mergedFills;
	for (const QPainterPath &sp : clippedFillA) mergedFills.addPath(sp);
	for (const QPainterPath &sp : clippedFillB) mergedFills.addPath(sp);
	QPainterPath cutBody = mergedFills.isEmpty()
		? outline : outline.subtracted(mergedFills);

	// Score: pattern score + leaf veins
	QPainterPath scorePath = pat.score;
	if (styleCombo_->currentIndex() == 3) {
		const double rxv = widthSpin_->value() / 2.0;
		const double ryv = heightSpin_->value() / 2.0;
		scorePath.moveTo(0, -ryv * 0.8);
		scorePath.lineTo(0, ryv * 0.8);
		for (int i = 1; i <= 4; ++i) {
			double fy = -ryv * 0.6 + i * (ryv * 1.2 / 5.0);
			double vx = rxv * 0.5 * (1.0 - qAbs(fy) / ryv);
			scorePath.moveTo(0, fy);
			scorePath.lineTo(vx, fy - ryv * 0.1);
			scorePath.moveTo(0, fy);
			scorePath.lineTo(-vx, fy - ryv * 0.1);
		}
	}

	// Inlay pieces offset below the earring
	const double hDim = heightSpin_->value();
	const double inlayYOff = hDim + 10.0;

	// Helper: emit a vector of individual paths through addShape with a transform.
	auto addShapes = [&](const QVector<QPainterPath> &paths, const QTransform &t, int layerIdx) {
		for (const QPainterPath &sp : paths)
			addShape(t.map(sp), layerIdx);
	};

	const double w = widthSpin_->value();
	if (mirrorPairCheck_->isChecked()) {
		const double spacing = w + 5.0;
		QTransform tLeft;
		tLeft.translate(-spacing / 2.0, 0);
		QTransform tRight;
		tRight.translate(spacing / 2.0, 0);
		tRight.scale(-1, 1);

		// Cut layer: body (outline with cell cutout holes) + hook hole
		addShape(tLeft.map(cutBody), layers[0]);
		addShape(tRight.map(cutBody), layers[0]);
		addShape(tLeft.map(hookHole), layers[0]);
		addShape(tRight.map(hookHole), layers[0]);

		// Score layer
		addScoreShape(tLeft.map(scorePath), layers[1]);
		addScoreShape(tRight.map(scorePath), layers[1]);

		// Inlay layers (pieces cut from separate material)
		if (inlay > 0) {
			QTransform tInlayL;
			tInlayL.translate(-spacing / 2.0, inlayYOff);
			QTransform tInlayR;
			tInlayR.translate(spacing / 2.0, inlayYOff);
			tInlayR.scale(-1, 1);
			if (inlay == 1) {
				addShapes(clippedFillA, tInlayL, layers[2]);
				addShapes(clippedFillB, tInlayL, layers[2]);
				addShapes(clippedFillA, tInlayR, layers[2]);
				addShapes(clippedFillB, tInlayR, layers[2]);
			} else {
				addShapes(clippedFillA, tInlayL, layers[2]);
				addShapes(clippedFillA, tInlayR, layers[2]);
				addShapes(clippedFillB, tInlayL, layers[3]);
				addShapes(clippedFillB, tInlayR, layers[3]);
			}
		}
	} else {
		// Cut layer: body (outline with cell cutout holes) + hook hole
		addShape(cutBody, layers[0]);
		addShape(hookHole, layers[0]);

		// Score layer
		addScoreShape(scorePath, layers[1]);

		// Inlay layers (pieces cut from separate material)
		if (inlay > 0) {
			QTransform tInlay;
			tInlay.translate(0, inlayYOff);
			if (inlay == 1) {
				for (const QPainterPath &sp : clippedFillA)
					addShape(tInlay.map(sp), layers[2]);
				for (const QPainterPath &sp : clippedFillB)
					addShape(tInlay.map(sp), layers[2]);
			} else {
				for (const QPainterPath &sp : clippedFillA)
					addShape(tInlay.map(sp), layers[2]);
				for (const QPainterPath &sp : clippedFillB)
					addShape(tInlay.map(sp), layers[3]);
			}
		}
	}

	h->pushGeneratorCommand(QStringLiteral("Generate Earring"), before, after, newIndices);
	h->showStatusMessage(QStringLiteral("Earring created: %1 style, %2 pattern, seed %3, %4\u00D7%5 mm")
		.arg(styleCombo_->currentText())
		.arg(patternCombo_->currentText())
		.arg(seedSpin_->value())
		.arg(widthSpin_->value(), 0, 'f', 1)
		.arg(heightSpin_->value(), 0, 'f', 1), 3000);
}
