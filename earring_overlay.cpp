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
#include "clipper2/clipper.h"

EarringOverlay::EarringOverlay(GeneratorOverlayHost *host,
								QWidget *canvasContainer,
								QWidget *parent)
	: GeneratorOverlay(host, canvasContainer, parent) {}

// ── Form ────────────────────────────────────────────────────────────

void EarringOverlay::buildForm(QFormLayout *form) {
	form_ = form;
	styleCombo_ = new QComboBox(this);
	styleCombo_->addItems({QStringLiteral("Teardrop"), QStringLiteral("Geometric"),
						   QStringLiteral("Hoop"), QStringLiteral("Leaf"),
						   QStringLiteral("Chandelier"), QStringLiteral("Crescent Moon"),
						   QStringLiteral("Butterfly"), QStringLiteral("Fan")});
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

	hookHoleYSpin_ = new QDoubleSpinBox(this);
	hookHoleYSpin_->setRange(-20.0, 20.0);
	hookHoleYSpin_->setDecimals(1);
	hookHoleYSpin_->setSuffix(QStringLiteral(" mm"));
	hookHoleYSpin_->setToolTip(QStringLiteral("Adjust hook hole position up (−) or down (+)"));
	form->addRow(QStringLiteral("Hook Y offset:"), hookHoleYSpin_);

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
	wallWidthSpin_->setRange(1.0, 6.0);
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

	// Frame-only / kerf controls (Stained Glass)
	frameOnlyCheck_ = new QCheckBox(QStringLiteral("Frame-only (stained glass)"), this);
	frameOnlyCheck_->setToolTip(QStringLiteral("Keep ribs between cutouts (stained-glass frame)"));
	form->addRow(QStringLiteral("Frame-only:"), frameOnlyCheck_);

	inlayKerfSpin_ = new QDoubleSpinBox(this);
	inlayKerfSpin_->setRange(-1.50, 1.50);
	inlayKerfSpin_->setDecimals(2);
	inlayKerfSpin_->setSingleStep(0.05);
	inlayKerfSpin_->setSuffix(QStringLiteral(" mm"));
	inlayKerfSpin_->setToolTip(QStringLiteral("Inlay kerf compensation: positive enlarges inlay pieces"));
	form->addRow(QStringLiteral("Inlay kerf:"), inlayKerfSpin_);

	// Connections
	for (auto *sb : {widthSpin_, heightSpin_, hookHoleSpin_, hookHoleYSpin_,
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

	connect(patternCombo_, qOverload<int>(&QComboBox::currentIndexChanged),
			this, &EarringOverlay::updateFrameControlsVisibility);

	connect(frameOnlyCheck_, &QCheckBox::toggled,
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(inlayKerfSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
}

	void EarringOverlay::updatePatternControlsVisibility() {
		if (!form_) return;
		const bool show = patternCombo_->currentIndex() != 0;
		for (QWidget *w : patternWidgets_)
			if (w) form_->setRowVisible(w, show);
	}

	void EarringOverlay::updateFrameControlsVisibility() {
		if (!form_) return;
		const bool show = (patternCombo_->currentIndex() == 8); // 8 == Stained Glass
		if (frameOnlyCheck_) form_->setRowVisible(frameOnlyCheck_, show);
		if (inlayKerfSpin_) form_->setRowVisible(inlayKerfSpin_, show);
	}

// ── Settings ────────────────────────────────────────────────────────

void EarringOverlay::loadSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	styleCombo_->setCurrentIndex(std::clamp(s.value(kb + "style", 0).toInt(), 0, 7));
	widthSpin_->setValue(s.value(kb + "widthMm", 25.0).toDouble());
	heightSpin_->setValue(s.value(kb + "heightMm", 45.0).toDouble());
	hookHoleSpin_->setValue(s.value(kb + "hookHoleMm", 2.0).toDouble());
	hookHoleYSpin_->setValue(s.value(kb + "hookHoleYOff", 0.0).toDouble());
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
	s.setValue(kb + "hookHoleYOff", hookHoleYSpin_->value());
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
	case 4: { // Chandelier — single connected silhouette
		// Three tiers connected by a continuous outline: small rounded top,
		// diamond middle, curved bottom — all joined by side struts.
		const double rx = w / 2.0;
		const double tierH = h / 3.0;
		const double strutW = qMin(rx * 0.08, 1.5);  // connector width

		// Key Y positions
		const double topCY = -h / 2.0 + tierH * 0.3;
		const double topRx = rx * 0.3, topRy = tierH * 0.25;
		const double midY = -h / 2.0 + tierH;
		const double midHalf = tierH * 0.4;
		const double midRx = rx * 0.5;
		const double botTop = -h / 2.0 + tierH * 2.0;
		const double botH = tierH;

		// Build as one continuous path: start at top of top tier, go
		// clockwise around the entire outline.
		// Top ellipse right half → right strut → diamond right → right
		// strut → bottom right → bottom curve → bottom left → left strut
		// → diamond left → left strut → top ellipse left half → close.

		outline.moveTo(0, topCY - topRy);  // top of top ellipse

		// Top ellipse right arc (approximate with cubics)
		outline.cubicTo(topRx * 0.55, topCY - topRy,
		                topRx, topCY - topRy * 0.55,
		                topRx, topCY);
		outline.cubicTo(topRx, topCY + topRy * 0.55,
		                topRx * 0.55, topCY + topRy,
		                strutW, topCY + topRy);

		// Right strut down to diamond top-right
		outline.lineTo(strutW, midY - midHalf);
		// Diamond right side
		outline.lineTo(midRx, midY);
		// Diamond bottom-right to strut
		outline.lineTo(strutW, midY + midHalf);

		// Right strut down to bottom tier
		outline.lineTo(strutW, botTop - botH * 0.3);
		// Bottom right curve
		outline.cubicTo(rx, botTop,
		                rx * 0.3, botTop + botH * 0.9,
		                0, botTop + botH);
		// Bottom left curve
		outline.cubicTo(-rx * 0.3, botTop + botH * 0.9,
		                -rx, botTop,
		                -strutW, botTop - botH * 0.3);

		// Left strut up to diamond bottom-left
		outline.lineTo(-strutW, midY + midHalf);
		// Diamond left side
		outline.lineTo(-midRx, midY);
		// Diamond top-left to strut
		outline.lineTo(-strutW, midY - midHalf);

		// Left strut up to top ellipse
		outline.lineTo(-strutW, topCY + topRy);

		// Top ellipse left arc
		outline.cubicTo(-topRx * 0.55, topCY + topRy,
		                -topRx, topCY + topRy * 0.55,
		                -topRx, topCY);
		outline.cubicTo(-topRx, topCY - topRy * 0.55,
		                -topRx * 0.55, topCY - topRy,
		                0, topCY - topRy);
		outline.closeSubpath();
		break;
	}
	case 5: { // Crescent Moon
		const double rx = w / 2.0;
		const double ry = h / 2.0;
		// Outer circle
		outline.addEllipse(QPointF(0, 0), rx, ry);
		// Inner circle offset to create crescent — second subpath
		// will be subtracted by the winding rule
		const double offX = rx * 0.45;
		const double innerRx = rx * 0.80;
		const double innerRy = ry * 0.80;
		outline.addEllipse(QPointF(offX, 0), innerRx, innerRy);
		break;
	}
	case 6: { // Butterfly
		const double rx = w / 2.0;
		const double ry = h / 2.0;
		const double bodyW = rx * 0.08;  // narrow body down the center

		// Right upper wing
		outline.moveTo(0, -ry * 0.15);
		outline.cubicTo(rx * 0.9, -ry * 0.8,
		                rx, -ry * 0.1,
		                rx * 0.6, ry * 0.05);
		// Right lower wing
		outline.cubicTo(rx * 0.95, ry * 0.35,
		                rx * 0.7, ry * 0.95,
		                bodyW, ry * 0.45);
		// Body right side down
		outline.lineTo(bodyW, ry * 0.5);
		// Antenna right
		outline.moveTo(bodyW * 0.5, -ry * 0.15);
		// Bottom point
		outline.lineTo(bodyW, ry * 0.5);
		// Cross to left side
		outline.lineTo(-bodyW, ry * 0.5);
		// Left lower wing
		outline.cubicTo(-rx * 0.7, ry * 0.95,
		                -rx * 0.95, ry * 0.35,
		                -rx * 0.6, ry * 0.05);
		// Left upper wing
		outline.cubicTo(-rx, -ry * 0.1,
		                -rx * 0.9, -ry * 0.8,
		                0, -ry * 0.15);
		outline.closeSubpath();
		break;
	}
	case 7: { // Fan / Scalloped
		const double rx = w / 2.0;
		const double ry = h / 2.0;
		const int scallops = qMax(3, sym + 2);
		// Fan shape: flat top edge, scalloped bottom
		outline.moveTo(-rx, -ry * 0.3);
		outline.lineTo(rx, -ry * 0.3);
		// Right edge down
		outline.lineTo(rx, 0);
		// Scalloped bottom edge
		const double scW = (2.0 * rx) / scallops;
		for (int s = 0; s < scallops; ++s) {
			double sx = rx - s * scW;
			double ex = sx - scW;
			double midX = (sx + ex) * 0.5;
			double bulge = ry * 0.5 + ry * 0.2 * qSin(M_PI * (s + 0.5) / scallops);
			outline.cubicTo(sx, bulge * 0.6,
			                midX + scW * 0.3, bulge,
			                midX, bulge);
			outline.cubicTo(midX - scW * 0.3, bulge,
			                ex, bulge * 0.6,
			                ex, 0);
		}
		// Left edge up
		outline.lineTo(-rx, -ry * 0.3);
		outline.closeSubpath();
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
	case 0: // Teardrop: close to the tip for natural hang
		holeY = -h / 2.0 + hookR * 2.0 + 4.0;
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
	case 5:  // Crescent — top of outer circle
		holeY = -h / 2.0 + hookR * 2.5 + 3.0;
		break;
	case 6:  // Butterfly — top center between wings
		holeY = -h / 2.0 * 0.15 - hookR * 2.0;
		break;
	case 7: { // Fan — flat top edge
		const double ry = h / 2.0;
		holeY = -ry * 0.3 + hookR + 1.5;
		break;
	}
	default:
		holeY = -h / 2.0 + hookR * 3.0 + 4.0;
		break;
	}
	holeY += hookHoleYSpin_->value();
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
// Uses Clipper2 InflatePaths with negative delta for robust polygon
// insetting that correctly handles self-intersections at large offsets.

static constexpr double kEarringClipperScale = 10000.0;

static QPainterPath insetPath(const QPainterPath &path, double insetMm) {
	if (insetMm <= 0.0 || path.isEmpty()) return path;
	using namespace Clipper2Lib;

	// Convert QPainterPath → Clipper2 Paths64
	const QList<QPolygonF> polys = path.toSubpathPolygons();
	Paths64 clPaths;
	clPaths.reserve(polys.size());
	for (const QPolygonF &poly : polys) {
		int last = poly.size();
		if (last >= 2 &&
		    std::abs(poly[0].x() - poly[last - 1].x()) < 1e-9 &&
		    std::abs(poly[0].y() - poly[last - 1].y()) < 1e-9)
			--last;
		if (last < 3) continue;
		Path64 p;
		p.reserve(last);
		for (int i = 0; i < last; ++i)
			p.push_back(Point64(
				static_cast<int64_t>(poly[i].x() * kEarringClipperScale),
				static_cast<int64_t>(poly[i].y() * kEarringClipperScale)));
		clPaths.push_back(std::move(p));
	}
	if (clPaths.empty()) return {};

	// Negative delta = inset (shrink)
	Paths64 result64 = InflatePaths(clPaths,
		-insetMm * kEarringClipperScale,
		JoinType::Round, EndType::Polygon);

	// Convert back to QPainterPath
	QPainterPath result;
	for (const Path64 &p : result64) {
		if (p.empty()) continue;
		result.moveTo(p[0].x / kEarringClipperScale,
		              p[0].y / kEarringClipperScale);
		for (size_t i = 1; i < p.size(); ++i)
			result.lineTo(p[i].x / kEarringClipperScale,
			              p[i].y / kEarringClipperScale);
		result.closeSubpath();
	}
	return result;
}

// ── Offset (inset/outset) helper using Clipper2 (positive = outset)
static QPainterPath offsetPath(const QPainterPath &path, double deltaMm) {
	if (qAbs(deltaMm) < 1e-9 || path.isEmpty()) return path;
	using namespace Clipper2Lib;

	const QList<QPolygonF> polys = path.toSubpathPolygons();
	Paths64 clPaths;
	clPaths.reserve(polys.size());
	for (const QPolygonF &poly : polys) {
		int last = poly.size();
		if (last >= 2 &&
			std::abs(poly[0].x() - poly[last - 1].x()) < 1e-9 &&
			std::abs(poly[0].y() - poly[last - 1].y()) < 1e-9)
			--last;
		if (last < 3) continue;
		Path64 p;
		p.reserve(last);
		for (int i = 0; i < last; ++i)
			p.push_back(Point64(
				static_cast<int64_t>(poly[i].x() * kEarringClipperScale),
				static_cast<int64_t>(poly[i].y() * kEarringClipperScale)));
		clPaths.push_back(std::move(p));
	}
	if (clPaths.empty()) return {};

	Paths64 result64 = InflatePaths(clPaths,
									deltaMm * kEarringClipperScale,
									JoinType::Round, EndType::Polygon);

	QPainterPath result;
	for (const Path64 &p : result64) {
		if (p.empty()) continue;
		result.moveTo(p[0].x / kEarringClipperScale,
					  p[0].y / kEarringClipperScale);
		for (size_t i = 1; i < p.size(); ++i)
			result.lineTo(p[i].x / kEarringClipperScale,
						  p[i].y / kEarringClipperScale);
		result.closeSubpath();
	}
	return result;
}

// ── Small polygon filter ─────────────────────────────────────────────
// Remove tiny polygons that would produce micro-cuts or visual artifacts.
static QPainterPath filterSmallPolygons(const QPainterPath &path, double minDimMm) {
	if (path.isEmpty()) return {};
	QPainterPath out;
	const QList<QPolygonF> polys = path.toSubpathPolygons();
	for (const QPolygonF &poly : polys) {
		if (poly.size() < 3) continue;
		const QRectF bb = poly.boundingRect();
		if (bb.width() < minDimMm || bb.height() < minDimMm)
			continue;
		QPainterPath p;
		p.addPolygon(poly);
		p.closeSubpath();
		out.addPath(p);
	}
	return out;
}

// ── Gap filler: detect large uncut regions inside the inset area and
// populate them with simple dot/circle fills to avoid large, empty
// islands. This is a lightweight approach that complements the
// procedural patterns by adding filler elements when big areas remain.
static QPainterPath fillHolesWithDots(const QPainterPath &inset,
									 const QPainterPath &existingFills,
									 int density, double ww) {
	if (inset.isEmpty()) return {};
	// Areas not covered by existing fills
	QPainterPath holes = inset.subtracted(existingFills);
	if (holes.isEmpty()) return {};

	const double kGapFillerMinHole = 1.0; // local min hole diameter for filler logic (mm)
	QPainterPath extra;
	const QList<QPolygonF> holePolys = holes.toSubpathPolygons();
	for (const QPolygonF &hp : holePolys) {
		if (hp.size() < 3) continue;
		const QRectF bb = hp.boundingRect();
		// Only target reasonably large regions (avoid overfilling small gaps)
		if (bb.width() < 8.0 || bb.height() < 8.0) continue;

		const double minDim = qMin(bb.width(), bb.height());
		// Spacing scales with hole size and density: higher density -> finer spacing
		double spacing = qMax(kGapFillerMinHole * 2.0, minDim / (2.5 + density));
		// Cap spacing so we don't create too many tiny dots
		spacing = qMin(spacing, minDim * 0.5);
		const double r = qMax(kGapFillerMinHole * 0.5, spacing * 0.35);

		const double startX = bb.left() + spacing * 0.5;
		const double startY = bb.top() + spacing * 0.5;

		for (double x = startX; x <= bb.right(); x += spacing) {
			for (double y = startY; y <= bb.bottom(); y += spacing) {
				const QPointF p(x, y);
				// ensure the sample point lies within the actual hole region
				if (!holes.contains(p)) continue;
				QPainterPath dot;
				dot.addEllipse(p, r, r);
				// Clip the dot to the hole so it does not extend into filled areas
				QPainterPath clipped = holes.intersected(dot);
				if (clipped.isEmpty()) continue;
				const QRectF cbb = clipped.boundingRect();
				if (cbb.width() < kGapFillerMinHole || cbb.height() < kGapFillerMinHole)
					continue;
				extra.addPath(clipped);
			}
		}
	}
	return filterSmallPolygons(extra, kGapFillerMinHole);
}

// ── Seed-driven interior patterns ───────────────────────────────────

EarringPatterns EarringOverlay::buildPattern() const {
	const int pattern = patternCombo_->currentIndex();
	const int style = styleCombo_->currentIndex();
	if (pattern == 0) return {};
	if (style == 2) return {};  // Hoop is annular — no interior space for patterns

	const double w = widthSpin_->value();
	const double h = heightSpin_->value();
	const int sym = qMax(3, symmetrySpin_->value());
	const int density = densitySpin_->value();
	const int seed = seedSpin_->value();
	const double ww = wallWidth();
	const double scl = (style == 0) ? 0.50 : 0.55;
	double rx = w / 2.0 * scl;
	double ry = h / 2.0 * scl;
	double minR = qMin(rx, ry);
	const double patCy = (style == 0) ? h * 0.08 : 0.0;

	QRandomGenerator rng(static_cast<quint32>(seed));

	EarringPatterns r;

	switch (pattern) {
	case 1: { // ── Mandala ──
		// Radially-symmetric petals placed at circular tier radii for proper
		// mandala symmetry.  All petals are unioned, inset by ww/2 for bridges,
		// then clipped to the earring outline (not to circles).  Petals that
		// extend into the narrow teardrop top get shaped by the outline clip.

		const QPainterPath outline = buildOutline();
		const double ww = wallWidth();
		const int n = sym;

		// ── 1. Inset outline (border) ──
		QPainterPath inner = insetPath(outline, ww);
		if (inner.isEmpty()) break;

		// ── 2. Centroid ──
		QPointF ctr;
		{
			const QList<QPolygonF> polys = inner.toSubpathPolygons();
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

		// For teardrop: pull center upward so petals reach the top
		if (style == 0) {
			QRectF bb = inner.boundingRect();
			ctr.setY(ctr.y() * 0.5 + bb.center().y() * 0.5);
		}

		// ── 3. Max radius from centroid to outline boundary ──
		double maxR = 0;
		{
			const QList<QPolygonF> polys = inner.toSubpathPolygons();
			for (const QPolygonF &poly : polys)
				for (const QPointF &pt : poly) {
					double d = QLineF(ctr, pt).length();
					if (d > maxR) maxR = d;
				}
		}
		if (maxR < kMinHoleDiaMm * 3) break;

		// ── 4. Seed-driven parameters ──
		double splitFrac = 0.30 + rng.generateDouble() * 0.25;
		int numTiers = (rng.generateDouble() < 0.3) ? 3
		             : (rng.generateDouble() < 0.2) ? 1 : 2;
		int outerShape = rng.bounded(4);
		int innerShape = rng.bounded(4);
		int midShape   = rng.bounded(4);
		int outerMult = 1 + rng.bounded(3);
		int innerMult = 1 + rng.bounded(2);
		int midMult   = 1 + rng.bounded(2);
		bool outerDots = rng.generateDouble() < 0.6;
		bool innerDots = rng.generateDouble() < 0.5;
		double seedOff = rng.generateDouble() * 2.0 * M_PI / n;
		double staggerFrac = 0.3 + rng.generateDouble() * 0.4;
		double centerFrac = 0.06 + rng.generateDouble() * 0.10;

		double centerR = qMax(kMinHoleDiaMm, maxR * centerFrac);

		// ── 5. Petal shape library ──
		auto makePetal = [](int shape, double semiW, double semiH) {
			QPainterPath p;
			switch (shape) {
			case 0: // Teardrop
				p.moveTo(0, -semiH);
				p.quadTo( semiW, -semiH * 0.3,  semiW, 0);
				p.quadTo( semiW * 0.9,  semiH * 0.7, 0, semiH);
				p.quadTo(-semiW * 0.9,  semiH * 0.7, -semiW, 0);
				p.quadTo(-semiW, -semiH * 0.3, 0, -semiH);
				p.closeSubpath();
				break;
			case 1: { // Leaf
				double cpx = semiW * 2.0;
				p.moveTo(0, -semiH);
				p.quadTo( cpx, 0, 0, semiH);
				p.quadTo(-cpx, 0, 0, -semiH);
				p.closeSubpath();
				break;
			}
			case 2: // Almond
				p.moveTo(0, -semiH);
				p.quadTo( semiW, -semiH * 0.15,  semiW, 0);
				p.quadTo( semiW,  semiH * 0.15, 0, semiH);
				p.quadTo(-semiW,  semiH * 0.15, -semiW, 0);
				p.quadTo(-semiW, -semiH * 0.15, 0, -semiH);
				p.closeSubpath();
				break;
			case 3: // Round
				p.addEllipse(QPointF(0, 0), semiW, semiH);
				break;
			}
			return p;
		};

		// ── 6. Build tier petals using circular radii ──
		// Petals are placed at circular radii but NOT clipped to circles.
		// Instead, all petals are collected, unioned, inset for bridges,
		// then clipped to the outline.  This preserves mandala symmetry
		// while letting petals extend into the teardrop top.

		auto capPetalCount = [&](int count, double rStart, double rEnd) -> int {
			double midR = (rStart + rEnd) / 2.0;
			double circ = 2.0 * M_PI * midR;
			int maxN = qMax(3, static_cast<int>(circ / (kMinHoleDiaMm + ww)));
			return qMin(count, maxN);
		};

		// Collect petals into two groups for fillA / fillB
		QPainterPath petalsA, petalsB;

		auto placeTierPetals = [&](double tierStart, double tierEnd,
		                           int petalN, int shapeIdx,
		                           double angOffset, QPainterPath &dest) {
			double tierLen = tierEnd - tierStart;
			if (tierLen < kMinHoleDiaMm * 2) return;

			double sectorAng = 2.0 * M_PI / petalN;
			double semiH = tierLen * 0.62;
			double midR = (tierStart + tierEnd) / 2.0;
			double arcW = midR * sectorAng;
			double semiW = qMin((arcW - ww) / 2.0, semiH * 0.60);
			if (semiW < kMinHoleDiaMm / 2.0)
				semiW = kMinHoleDiaMm / 2.0;

			for (int s = 0; s < petalN; ++s) {
				double ang = -M_PI_2 + angOffset + s * sectorAng;
				double px = ctr.x() + midR * qCos(ang);
				double py = ctr.y() + midR * qSin(ang);
				QTransform xf;
				xf.translate(px, py);
				xf.rotate(ang * 180.0 / M_PI + 90.0);
				dest.addPath(xf.map(makePetal(shapeIdx, semiW, semiH)));
			}
		};

		// Overshoot: extend outer tier end beyond maxR so petals reach into
		// the border region and teardrop top (they get clipped by outline).
		double outerEnd = maxR * 1.2;

		if (numTiers == 1) {
			double tStart = centerR + ww * 0.5;
			int petalN = capPetalCount(n * outerMult, tStart, outerEnd);
			placeTierPetals(tStart, outerEnd, petalN, outerShape, seedOff, petalsA);
		} else if (numTiers == 2) {
			double splitR = maxR * splitFrac;
			double oStart = splitR + ww * 0.5;
			int outerN = capPetalCount(n * outerMult, oStart, outerEnd);
			placeTierPetals(oStart, outerEnd, outerN, outerShape, seedOff, petalsA);
			double iStart = centerR + ww * 0.5;
			double iEnd = splitR - ww * 0.5;
			int iN = capPetalCount(n * innerMult, iStart, iEnd);
			double iOff = seedOff + staggerFrac * 2.0 * M_PI / (n * innerMult);
			placeTierPetals(iStart, iEnd, iN, innerShape, iOff, petalsB);
		} else {
			double split1 = maxR * 0.30;
			double split2 = maxR * 0.60;
			double o1 = split2 + ww * 0.5;
			int oN = capPetalCount(n * outerMult, o1, outerEnd);
			placeTierPetals(o1, outerEnd, oN, outerShape, seedOff, petalsA);
			double m1 = split1 + ww * 0.5;
			double m2 = split2 - ww * 0.5;
			int mN = capPetalCount(n * midMult, m1, m2);
			double mOff = seedOff + staggerFrac * 2.0 * M_PI / (n * midMult);
			placeTierPetals(m1, m2, mN, midShape, mOff, petalsB);
			double i1 = centerR + ww * 0.5;
			double i2 = split1 - ww * 0.5;
			int iN = capPetalCount(n * innerMult, i1, i2);
			placeTierPetals(i1, i2, iN, innerShape, seedOff, petalsA);
		}

		// ── 7. Union all petals, inset for bridges, clip to outline ──
		auto processGroup = [&](QPainterPath &petals) -> QPainterPath {
			if (petals.isEmpty()) return {};
			// Clip raw petals to inner outline
			QPainterPath clipped = inner.intersected(petals);
			if (clipped.isEmpty()) return {};
			// Inset to create bridges at petal overlaps
			QPainterPath bridged = insetPath(clipped, ww * 0.4);
			// Re-clip to inner (inset can push edges slightly outside)
			bridged = inner.intersected(bridged);
			// Filter tiny fragments
			QPainterPath result;
			for (const QPolygonF &poly : bridged.toSubpathPolygons()) {
				if (poly.size() < 3) continue;
				QPainterPath one;
				one.addPolygon(poly);
				one.closeSubpath();
				QRectF bb = one.boundingRect();
				if (bb.width() < kMinHoleDiaMm || bb.height() < kMinHoleDiaMm)
					continue;
				result.addPath(one);
			}
			return result;
		};

		r.fillA = processGroup(petalsA);
		r.fillB = processGroup(petalsB);

		// ── 8. Accent dots between outer petals ──
		if (outerDots) {
			double splitR = (numTiers == 1) ? centerR
			              : (numTiers == 3) ? maxR * 0.60
			              : maxR * splitFrac;
			double oStart = splitR + ww * 0.5;
			double outerLen = maxR - oStart;
			if (outerLen > kMinHoleDiaMm * 2) {
				int outerN = capPetalCount(n * outerMult, oStart, maxR);
				double sectorAng = 2.0 * M_PI / outerN;
				double dotR = qBound(kMinHoleDiaMm / 2.0, ww * 0.6, outerLen * 0.15);
				double dotPosR = oStart + outerLen * 0.08;
				for (int s = 0; s < outerN; ++s) {
					double ang = -M_PI_2 + seedOff + (s + 0.5) * sectorAng;
					double dx = ctr.x() + dotPosR * qCos(ang);
					double dy = ctr.y() + dotPosR * qSin(ang);
					QPainterPath dot;
					dot.addEllipse(QPointF(dx, dy), dotR, dotR);
					QPainterPath cl = inner.intersected(dot);
					QRectF bb = cl.boundingRect();
					if (bb.width() >= kMinHoleDiaMm && bb.height() >= kMinHoleDiaMm)
						r.fillB.addPath(cl);
				}
			}
		}

		// ── 9. Accent dots near center ──
		if (innerDots && numTiers >= 2) {
			double splitR = (numTiers == 3) ? maxR * 0.30 : maxR * splitFrac;
			double iEnd = splitR - ww * 0.5;
			double iStart = centerR + ww * 0.5;
			double innerLen = iEnd - iStart;
			if (innerLen > kMinHoleDiaMm * 2) {
				int iN = capPetalCount(n * innerMult, iStart, iEnd);
				double sectorAng = 2.0 * M_PI / iN;
				double dotR = qMax(kMinHoleDiaMm / 2.0, ww * 0.65);
				double dotPosR = iEnd - innerLen * 0.12;
				for (int s = 0; s < iN; ++s) {
					double ang = -M_PI_2 + seedOff + staggerFrac * sectorAng
					           + (s + 0.5) * sectorAng;
					double dx = ctr.x() + dotPosR * qCos(ang);
					double dy = ctr.y() + dotPosR * qSin(ang);
					QPainterPath dot;
					dot.addEllipse(QPointF(dx, dy), dotR, dotR);
					QPainterPath cl = inner.intersected(dot);
					QRectF bb = cl.boundingRect();
					if (bb.width() >= kMinHoleDiaMm && bb.height() >= kMinHoleDiaMm)
						r.fillA.addPath(cl);
				}
			}
		}

		// ── 10. Hook hole exclusion ──
		{
			QPainterPath hh = buildHookHole();
			if (!hh.isEmpty()) {
				QPointF hc = hh.boundingRect().center();
				double clearR = hookHoleSpin_->value() * 0.5 + ww * 1.5;
				QPainterPath clearZone;
				clearZone.addEllipse(hc, clearR, clearR);
				auto removeSafe = [&clearZone](QPainterPath &fill) {
					if (fill.isEmpty()) return;
					QPainterPath kept;
					for (const QPolygonF &poly : fill.toSubpathPolygons()) {
						if (poly.size() < 3) continue;
						QPainterPath p;
						p.addPolygon(poly);
						p.closeSubpath();
						if (!p.intersects(clearZone))
							kept.addPath(p);
					}
					fill = kept;
				};
				removeSafe(r.fillA);
				removeSafe(r.fillB);
			}
		}

		// ── 11. Score circles at tier boundaries ──
		{
			auto addScoreCircle = [&](double radius) {
				if (radius < kMinHoleDiaMm) return;
				QPainterPath sc;
				sc.addEllipse(ctr, radius, radius);
				QPainterPath cs = inner.intersected(sc);
				if (!cs.isEmpty()) r.score.addPath(cs);
			};
			addScoreCircle(centerR);
			if (numTiers == 2) {
				addScoreCircle(maxR * splitFrac);
			} else if (numTiers == 3) {
				addScoreCircle(maxR * 0.30);
				addScoreCircle(maxR * 0.60);
			}
		}

		// ── 12. Center cutout ──
		{
			double cR = centerR - ww * 0.5;
			if (cR >= kMinHoleDiaMm / 2.0)
				r.fillA.addEllipse(ctr, cR, cR);
		}

		break;
	}

	case 2: { // ── Starburst ──
		// Elongated diamond-shaped ray cutouts radiating from center,
		// with an optional concentric ring of circular cutouts.
		const int rays = sym * (1 + density / 3);
		const double baseAngle = rng.generateDouble() * M_PI;
		const double rayWidth = qMax(kMinHoleDiaMm, minR * 0.06 + ww * 0.2);
		for (int i = 0; i < rays; ++i) {
			const double a = 2.0 * M_PI * i / rays + baseAngle;
			const double lenFactor = 0.6 + rng.generateDouble() * 0.35;
			const double len = minR * lenFactor;
			const double startR = minR * 0.12;  // gap from center
			// Build diamond ray: pointed ends, wider in middle
			const double ca = qCos(a), sa_ = qSin(a);
			const double pa = a + M_PI_2;
			const double cpa = qCos(pa), spa = qSin(pa);
			QPainterPath ray;
			ray.moveTo(startR * ca, startR * sa_);  // inner tip
			ray.lineTo((startR + len * 0.5) * ca + rayWidth * cpa,
			           (startR + len * 0.5) * sa_ + rayWidth * spa);
			ray.lineTo((startR + len) * ca, (startR + len) * sa_);  // outer tip
			ray.lineTo((startR + len * 0.5) * ca - rayWidth * cpa,
			           (startR + len * 0.5) * sa_ - rayWidth * spa);
			ray.closeSubpath();
			auto &tgt = (i % 2 == 0) ? r.fillA : r.fillB;
			tgt.addPath(ray);
		}
		// Concentric ring of round cutouts
		if (density >= 2) {
			const double ringR = minR * (0.55 + rng.generateDouble() * 0.2);
			const double dotR = qMax(kMinHoleDiaMm * 0.5, minR * 0.04);
			const int dots = rays * 2;
			for (int d = 0; d < dots; ++d) {
				const double da = 2.0 * M_PI * d / dots + baseAngle + M_PI / rays;
				auto &tgt = (d % 2 == 0) ? r.fillB : r.fillA;
				tgt.addEllipse(QPointF(ringR * qCos(da), ringR * qSin(da)),
				               dotR, dotR);
			}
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
		// Elegant cubic-bezier flower petals with smooth, organic shapes.
		// Two layers: larger outer petals and smaller inner petals rotated
		// for a full bloom look.  Center hole + decorative dot ring.
		const int petals = sym + rng.bounded(3);
		const double petalLen = minR * (0.55 + density * 0.08);
		const double petalW = minR * (0.22 + rng.generateDouble() * 0.12);
		const double baseAngle = rng.generateDouble() * 2.0 * M_PI / petals;

		auto makePetal = [](QPainterPath &tgt, double angle, double len,
		                    double width, double startR) {
			const double ca = qCos(angle), sa_ = qSin(angle);
			const double pa = angle + M_PI_2;
			const double cpa = qCos(pa), spa = qSin(pa);
			// Base center
			const double bx = startR * ca, by = startR * sa_;
			// Tip
			const double tx = (startR + len) * ca, ty = (startR + len) * sa_;
			// Base left/right
			const double blx = bx + width * 0.4 * cpa, bly = by + width * 0.4 * spa;
			const double brx = bx - width * 0.4 * cpa, bry = by - width * 0.4 * spa;
			// Shoulder control points (widest part at 40% of length)
			const double sR = startR + len * 0.40;
			const double slx = sR * ca + width * cpa, sly = sR * sa_ + width * spa;
			const double srx = sR * ca - width * cpa, sry = sR * sa_ - width * spa;
			// Tip approach control points
			const double tR = startR + len * 0.82;
			const double tlx = tR * ca + width * 0.35 * cpa;
			const double tly = tR * sa_ + width * 0.35 * spa;
			const double trx = tR * ca - width * 0.35 * cpa;
			const double try_ = tR * sa_ - width * 0.35 * spa;

			tgt.moveTo(blx, bly);
			tgt.cubicTo(slx, sly, tlx, tly, tx, ty);
			tgt.cubicTo(trx, try_, srx, sry, brx, bry);
			// Close with a slight inward-curved base
			const double baseMidR = startR * 0.92;
			tgt.cubicTo(baseMidR * ca - width * 0.15 * cpa,
			            baseMidR * sa_ - width * 0.15 * spa,
			            baseMidR * ca + width * 0.15 * cpa,
			            baseMidR * sa_ + width * 0.15 * spa,
			            blx, bly);
			tgt.closeSubpath();
		};

		// Outer petals
		for (int p = 0; p < petals; ++p) {
			double a = 2.0 * M_PI * p / petals + baseAngle;
			makePetal(r.fillA, a, petalLen, petalW, minR * 0.1);
		}
		// Inner petals (rotated, shorter, narrower)
		if (density >= 2) {
			const double innerOff = M_PI / petals;  // half-petal stagger
			for (int p = 0; p < petals; ++p) {
				double a = 2.0 * M_PI * p / petals + baseAngle + innerOff;
				makePetal(r.fillB, a, petalLen * 0.6, petalW * 0.7, minR * 0.08);
			}
		}
		// Center hole
		r.fillB.addEllipse(QPointF(0, 0), minR * 0.12, minR * 0.12);
		// Decorative dot ring
		if (density >= 3) {
			const double dotRingR = minR * 0.35;
			const double dotR = qMax(0.3, minR * 0.04);
			const int dots = petals * 2;
			for (int d = 0; d < dots; ++d) {
				const double da = 2.0 * M_PI * d / dots + baseAngle + M_PI / petals;
				auto &tgt = (d % 2 == 0) ? r.fillB : r.fillA;
				tgt.addEllipse(QPointF(dotRingR * qCos(da), dotRingR * qSin(da)),
				               dotR, dotR);
			}
		}
		break;
	}

	case 5: { // ── Filigree ──
		// Concentric ring cutouts with C-shaped scroll cutouts between
		// them, evoking classical metalwork filigree.
		const int rings = 2 + density / 2;
		const double ringW = ww * 0.5;  // width of each ring band

		for (int i = 1; i <= rings; ++i) {
			const double frac = 1.0 - i * (0.7 / (rings + 1));
			const double outerR = minR * frac;
			const double innerR = outerR - ringW;
			if (innerR < kMinHoleDiaMm) continue;
			// Ring as two circles (outer + inner hole)
			auto &tgt = (i % 2 == 1) ? r.fillA : r.fillB;
			tgt.addEllipse(QPointF(0, 0), outerR, outerR);
			tgt.addEllipse(QPointF(0, 0), innerR, innerR);
		}

		// C-scroll cutouts between rings
		const int curls = sym + rng.bounded(4);
		for (int c = 0; c < curls; ++c) {
			const double a = 2.0 * M_PI * c / curls + rng.generateDouble() * 0.3;
			const double scrollR = minR * (0.08 + rng.generateDouble() * 0.06);
			const double dist = minR * (0.3 + 0.3 * (c % 2));
			const double cx_ = dist * qCos(a);
			const double cy_ = dist * qSin(a);
			// Build a crescent/C-shape: outer circle minus offset inner
			const double offX = scrollR * 0.3 * qCos(a);
			const double offY = scrollR * 0.3 * qSin(a);
			if (scrollR < kMinHoleDiaMm * 0.5) continue;
			auto &tgt = (c % 2 == 0) ? r.fillA : r.fillB;
			tgt.addEllipse(QPointF(cx_, cy_), scrollR, scrollR);
			tgt.addEllipse(QPointF(cx_ + offX, cy_ + offY),
			               scrollR * 0.65, scrollR * 0.65);
		}

		// Center hole
		r.fillB.addEllipse(QPointF(0, 0), minR * 0.1, minR * 0.1);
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
		// Diamond-shaped cutout cells formed by two sets of parallel lines
		// at an angle.  Each cell is a closed rhombus cutout, creating
		// a proper lattice/trellis pattern.  Clipped to earring outline
		// later by the fill clipping pipeline.
		const double angle = rng.generateDouble() * M_PI / 4.0;
		const double step = qMin(w, h) * (0.2 - density * 0.025);
		const double gapHalf = ww * 0.45;  // half the wall between cells
		const double cosA = qCos(angle), sinA = qSin(angle);
		const double extent = qMax(rx, ry) * 1.3;

		// Generate grid of diamond cells
		int cellIdx = 0;
		for (double u = -extent; u <= extent; u += step) {
			for (double v = -extent; v <= extent; v += step) {
				// Cell center in rotated space → world
				const double cx_ = u * cosA - v * sinA;
				const double cy_ = u * sinA + v * cosA;
				// Quick reject: outside bounding circle
				if (cx_ * cx_ + cy_ * cy_ > extent * extent) continue;

				const double hs = step * 0.5 - gapHalf;  // half-side of diamond
				if (hs < kMinHoleDiaMm * 0.5) continue;

				// Rotated diamond vertices
				const double dx1 = hs * cosA, dy1 = hs * sinA;
				const double dx2 = hs * (-sinA), dy2 = hs * cosA;

				QPainterPath diamond;
				diamond.moveTo(cx_ + dx1, cy_ + dy1);
				diamond.lineTo(cx_ + dx2, cy_ + dy2);
				diamond.lineTo(cx_ - dx1, cy_ - dy1);
				diamond.lineTo(cx_ - dx2, cy_ - dy2);
				diamond.closeSubpath();

				auto &tgt = (cellIdx % 2 == 0) ? r.fillA : r.fillB;
				tgt.addPath(diamond);
				++cellIdx;
			}
		}
		break;
	}

	case 8: { // ── Stained Glass ──
		// Organic irregular cell cutouts with varied sizes, creating a
		// stained-glass / mosaic look.  Uses relaxed seed points with
		// varied-radius circular cutouts for each cell.
		const int nPts = density * 4 + sym + 2;
		struct Pt { double x, y; };
		QVector<Pt> pts;
		pts.reserve(nPts);

		// Place seed points with Poisson-ish rejection for even spacing
		const double spacing = minR * 0.7 / qSqrt(double(nPts));
		for (int i = 0; i < nPts; ++i) {
			for (int attempt = 0; attempt < 40; ++attempt) {
				double px = (rng.generateDouble() * 2.0 - 1.0) * rx * 0.82;
				double py = (rng.generateDouble() * 2.0 - 1.0) * ry * 0.82;
				if ((px * px) / (rx * rx) + (py * py) / (ry * ry) > 0.70)
					continue;
				// Check min distance from existing points
				bool tooClose = false;
				for (const auto &ep : pts) {
					double ddx = px - ep.x, ddy = py - ep.y;
					if (ddx * ddx + ddy * ddy < spacing * spacing * 0.6) {
						tooClose = true;
						break;
					}
				}
				if (!tooClose) {
					pts.push_back({px, py});
					break;
				}
			}
		}

		// Each cell is an organic blob: slightly randomized polygon
		for (int i = 0; i < pts.size(); ++i) {
			const double baseR = spacing * (0.35 + rng.generateDouble() * 0.25);
			if (baseR < kMinHoleDiaMm * 0.5) continue;
			// Build a soft polygon with ~8 vertices
			const int verts = 7 + rng.bounded(4);
			QPainterPath cell;
			for (int v = 0; v < verts; ++v) {
				double va = 2.0 * M_PI * v / verts;
				double vr = baseR * (0.8 + rng.generateDouble() * 0.4);
				double vx = pts[i].x + vr * qCos(va);
				double vy = pts[i].y + vr * qSin(va);
				if (v == 0) cell.moveTo(vx, vy);
				else cell.lineTo(vx, vy);
			}
			cell.closeSubpath();
			auto &tgt = (i % 2 == 0) ? r.fillA : r.fillB;
			tgt.addPath(cell);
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
		// Interlocking oval loops arranged radially with overlapping
		// intersections to create the classic Celtic knot weave look.
		// Each loop is an annular ring (two ellipses).  Loops overlap
		// their neighbors by ~30% of their width.
		const int lobes = qMax(3, sym);
		const double lobeRx = minR * (0.28 + density * 0.03);
		const double lobeRy = lobeRx * (0.55 + density * 0.05);
		const double ringDist = minR * (0.35 + density * 0.02);
		const double bandW = qMax(kMinHoleDiaMm, minR * 0.07);
		const double lobeAngleOff = rng.generateDouble() * 2.0 * M_PI / lobes;

		for (int i = 0; i < lobes; ++i) {
			const double a = 2.0 * M_PI * i / lobes + lobeAngleOff;
			const double lcx = ringDist * qCos(a);
			const double lcy = ringDist * qSin(a);

			// Build rotated oval band (outer - inner ellipse)
			// Rotate the oval to point radially outward
			auto &tgt = (i % 2 == 0) ? r.fillA : r.fillB;

			auto addRotatedOval = [&](double crx, double cry) {
				const int nverts = 36;
				QPainterPath oval;
				for (int v = 0; v < nverts; ++v) {
					double va = 2.0 * M_PI * v / nverts;
					// Oval in local space
					double lx = crx * qCos(va);
					double ly = cry * qSin(va);
					// Rotate by angle 'a' then translate
					double wx = lcx + lx * qCos(a) - ly * qSin(a);
					double wy = lcy + lx * qSin(a) + ly * qCos(a);
					if (v == 0) oval.moveTo(wx, wy);
					else oval.lineTo(wx, wy);
				}
				oval.closeSubpath();
				tgt.addPath(oval);
			};

			addRotatedOval(lobeRx, lobeRy);
			if (lobeRx - bandW > kMinHoleDiaMm * 0.5 &&
			    lobeRy - bandW > kMinHoleDiaMm * 0.5)
				addRotatedOval(lobeRx - bandW, lobeRy - bandW);
		}

		// Central ring
		const double centerOuter = ringDist * 0.45;
		const double centerInner = centerOuter - bandW;
		if (centerInner > kMinHoleDiaMm * 0.5) {
			r.fillB.addEllipse(QPointF(0, 0), centerOuter, centerOuter);
			r.fillB.addEllipse(QPointF(0, 0), centerInner, centerInner);
		}

		// Small accent dots at the intersections of adjacent loops
		if (density >= 3) {
			const double dotR = qMax(0.3, bandW * 0.35);
			for (int i = 0; i < lobes; ++i) {
				double a1 = 2.0 * M_PI * i / lobes + lobeAngleOff;
				double a2 = 2.0 * M_PI * ((i + 1) % lobes) / lobes + lobeAngleOff;
				double midA = (a1 + a2) * 0.5;
				double dx = ringDist * qCos(midA);
				double dy = ringDist * qSin(midA);
				r.fillA.addEllipse(QPointF(dx, dy), dotR, dotR);
			}
		}
		break;
	}

	case 11: { // ── Art Deco ──
		// Fan-shaped cutout cells radiating from center with concentric
		// arc bands and stepped geometric borders — all as fill cutouts.
		const int fans = sym + rng.bounded(3);
		const double fanAngle = M_PI / fans;
		const double baseAngle = rng.generateDouble() * fanAngle - M_PI_2;
		const int arcs = 2 + density / 2;

		// Build fan-cell cutouts: arc segments between radial lines
		for (int a = 0; a < arcs; ++a) {
			const double rInner = minR * 0.85 * a / (arcs + 1) + minR * 0.1;
			const double rOuter = minR * 0.85 * (a + 1) / (arcs + 1) + minR * 0.1;
			if (rOuter - rInner < kMinHoleDiaMm) continue;
			// Shrink to leave wall between cells
			const double ri = rInner + ww * 0.3;
			const double ro = rOuter - ww * 0.3;
			if (ro - ri < kMinHoleDiaMm) continue;

			for (int f = 0; f < fans; ++f) {
				const double a1 = baseAngle + fanAngle * f + fanAngle * 0.08;
				const double a2 = baseAngle + fanAngle * (f + 1) - fanAngle * 0.08;
				if (a2 - a1 < 0.05) continue;

				// Build fan cell as a closed path: outer arc → right radial
				// → inner arc (reversed) → left radial
				QPainterPath cell;
				const int segs = 12;
				// Outer arc
				for (int s = 0; s <= segs; ++s) {
					double t = a1 + (a2 - a1) * s / segs;
					double px = ro * qCos(t), py = ro * qSin(t);
					if (s == 0) cell.moveTo(px, py);
					else cell.lineTo(px, py);
				}
				// Inner arc reversed
				for (int s = segs; s >= 0; --s) {
					double t = a1 + (a2 - a1) * s / segs;
					cell.lineTo(ri * qCos(t), ri * qSin(t));
				}
				cell.closeSubpath();
				auto &tgt = ((a + f) % 2 == 0) ? r.fillA : r.fillB;
				tgt.addPath(cell);
			}
		}

		// Stepped border rectangles as cutouts (Art Deco keyline motif)
		if (density >= 3) {
			const int steps = density - 1;
			for (int s = 1; s <= steps; ++s) {
				const double frac = 0.3 + 0.5 * s / steps;
				const double bxO = rx * frac;
				const double byO = ry * frac;
				const double bxI = bxO - ww * 0.4;
				const double byI = byO - ww * 0.4;
				if (bxI < kMinHoleDiaMm || byI < kMinHoleDiaMm) continue;
				QPainterPath frame;
				frame.addRect(-bxO, -byO, bxO * 2, byO * 2);
				frame.addRect(-bxI, -byI, bxI * 2, byI * 2);
				r.fillB.addPath(frame);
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

	QPainterPath patFillA, patFillB;
	if (!pat.fillA.isEmpty())
		patFillA = inset.intersected(pat.fillA);
	if (!pat.fillB.isEmpty())
		patFillB = inset.intersected(pat.fillB);

	QPainterPath fillAll;
	// If Frame-only mode is active for Stained Glass, shrink the holes
	// before subtracting so ribs remain. Otherwise subtract original shapes.
	if (frameOnlyCheck_ && frameOnlyCheck_->isChecked() && patternCombo_->currentIndex() == 8) {
		double ww = wallWidth();
		double shrinkAmt = qMax(kMinHoleDiaMm * 0.5, ww * 0.45);
		QPainterPath aShr = offsetPath(patFillA, -shrinkAmt);
		QPainterPath bShr = offsetPath(patFillB, -shrinkAmt);
		fillAll.addPath(aShr);
		fillAll.addPath(bShr);
	} else {
		fillAll.addPath(patFillA);
		fillAll.addPath(patFillB);
	}

	// If large regions remain unfilled, add a lightweight dot-fill
	// to reduce big islands of uncut material. Density affects spacing.
	// Gap-fill dots for patterns that leave large empty areas (skip Mandala — it handles fill itself)
	if (patternCombo_->currentIndex() != 1) {
		QPainterPath gapExtra = fillHolesWithDots(inset, fillAll, densitySpin_->value(), wallWidth());
		if (!gapExtra.isEmpty())
			fillAll.addPath(gapExtra);
	}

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
	// +1 layer for hook hole (cut last, after inlay assembly)
	const int layerCount = (inlay == 2) ? 5 : 4;
	auto layers = h->ensureGenLayers(after, layerCount, QStringLiteral("Earring"));
	const int hookLayer = layerCount - 1;

	after.layers[layers[0]].opType = laserapp::LayerOperationType::Cut;
	after.layers[layers[1]].opType = laserapp::LayerOperationType::Engrave; // Score (vector trace, low power)
	if (inlay == 0) {
		after.layers[layers[2]].opType = laserapp::LayerOperationType::Engrave;
	} else {
		after.layers[layers[2]].opType = laserapp::LayerOperationType::Cut;
		if (inlay == 2)
			after.layers[layers[3]].opType = laserapp::LayerOperationType::Cut;
	}
	after.layers[layers[hookLayer]].opType = laserapp::LayerOperationType::Cut; // Hook hole (cut after assembly)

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
	if (patternCombo_->currentIndex() == 8 && frameOnlyCheck_ && frameOnlyCheck_->isChecked()) {
		double shrinkAmt = qMax(kMinHoleDiaMm * 0.5, wallWidth() * 0.45);
		for (const QPainterPath &sp : clippedFillA) {
			QPainterPath s = offsetPath(sp, -shrinkAmt);
			if (!s.isEmpty()) mergedFills.addPath(s);
		}
		for (const QPainterPath &sp : clippedFillB) {
			QPainterPath s = offsetPath(sp, -shrinkAmt);
			if (!s.isEmpty()) mergedFills.addPath(s);
		}
	} else {
		for (const QPainterPath &sp : clippedFillA) mergedFills.addPath(sp);
		for (const QPainterPath &sp : clippedFillB) mergedFills.addPath(sp);
	}

	// Detect large holes left after primary clipping and add small
	// dot/circle fills to reduce big uncut islands. Alternate placement
	// between A/B to keep inlay distribution balanced.
	// Gap-fill dots (skip Mandala — it handles fill itself)
	if (patternCombo_->currentIndex() != 1) {
		QPainterPath gapExtra = fillHolesWithDots(insetOutline, mergedFills, densitySpin_->value(), wallWidth());
		if (!gapExtra.isEmpty()) {
			const QList<QPolygonF> extras = gapExtra.toSubpathPolygons();
			int eidx = 0;
			for (const QPolygonF &poly : extras) {
				if (poly.size() < 3) continue;
				QPainterPath sp;
				sp.addPolygon(poly);
				sp.closeSubpath();
				if (eidx % 2 == 0) clippedFillA.push_back(sp);
				else clippedFillB.push_back(sp);
				++eidx;
			}
			// Rebuild merged fills including extras
			mergedFills = QPainterPath();
			if (patternCombo_->currentIndex() == 8 && frameOnlyCheck_ && frameOnlyCheck_->isChecked()) {
				double shrinkAmt = qMax(kMinHoleDiaMm * 0.5, wallWidth() * 0.45);
				for (const QPainterPath &sp : clippedFillA) {
					QPainterPath s = offsetPath(sp, -shrinkAmt);
					if (!s.isEmpty()) mergedFills.addPath(s);
				}
				for (const QPainterPath &sp : clippedFillB) {
					QPainterPath s = offsetPath(sp, -shrinkAmt);
					if (!s.isEmpty()) mergedFills.addPath(s);
				}
			} else {
				for (const QPainterPath &sp : clippedFillA) mergedFills.addPath(sp);
				for (const QPainterPath &sp : clippedFillB) mergedFills.addPath(sp);
			}
		}
	}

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

	// Helper that applies kerf compensation to each path before emitting.
	auto addShapesWithKerf = [&](const QVector<QPainterPath> &paths, const QTransform &t, int layerIdx, double kerf) {
		for (const QPainterPath &sp : paths) {
			QPainterPath out = (qAbs(kerf) < 1e-9) ? sp : offsetPath(sp, kerf);
			if (out.isEmpty()) continue;
			addShape(t.map(out), layerIdx);
		}
	};

	const double w = widthSpin_->value();
	if (mirrorPairCheck_->isChecked()) {
		const double spacing = w + 5.0;
		QTransform tLeft;
		tLeft.translate(-spacing / 2.0, 0);
		QTransform tRight;
		tRight.translate(spacing / 2.0, 0);
		tRight.scale(-1, 1);

		// Cut layer: body (outline with cell cutout holes)
		addShape(tLeft.map(cutBody), layers[0]);
		addShape(tRight.map(cutBody), layers[0]);
		// Hook hole on dedicated layer (cut last, after inlay assembly)
		addShape(tLeft.map(hookHole), layers[hookLayer]);
		addShape(tRight.map(hookHole), layers[hookLayer]);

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
			double kerf = inlayKerfSpin_ ? inlayKerfSpin_->value() : 0.0;
			if (inlay == 1) {
				addShapesWithKerf(clippedFillA, tInlayL, layers[2], kerf);
				addShapesWithKerf(clippedFillB, tInlayL, layers[2], kerf);
				addShapesWithKerf(clippedFillA, tInlayR, layers[2], kerf);
				addShapesWithKerf(clippedFillB, tInlayR, layers[2], kerf);
			} else {
				addShapesWithKerf(clippedFillA, tInlayL, layers[2], kerf);
				addShapesWithKerf(clippedFillA, tInlayR, layers[2], kerf);
				addShapesWithKerf(clippedFillB, tInlayL, layers[3], kerf);
				addShapesWithKerf(clippedFillB, tInlayR, layers[3], kerf);
			}
		}
	} else {
		// Cut layer: body (outline with cell cutout holes)
		addShape(cutBody, layers[0]);
		// Hook hole on dedicated layer (cut last, after inlay assembly)
		addShape(hookHole, layers[hookLayer]);

		// Score layer
		addScoreShape(scorePath, layers[1]);

		// Inlay layers (pieces cut from separate material)
		if (inlay > 0) {
			QTransform tInlay;
			tInlay.translate(0, inlayYOff);
			double kerf = inlayKerfSpin_ ? inlayKerfSpin_->value() : 0.0;
			if (inlay == 1) {
				addShapesWithKerf(clippedFillA, tInlay, layers[2], kerf);
				addShapesWithKerf(clippedFillB, tInlay, layers[2], kerf);
			} else {
				addShapesWithKerf(clippedFillA, tInlay, layers[2], kerf);
				addShapesWithKerf(clippedFillB, tInlay, layers[3], kerf);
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
