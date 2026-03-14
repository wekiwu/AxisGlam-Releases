// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "shadow_box_ornament_overlay.h"
#include "mainwindow.h"

#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QPainterPath>
#include <QtMath>

// ---------- Constants ----------

static constexpr double kGap = 5.0;
static constexpr double kTabW = 3.0;
static constexpr double kTabD = 2.0;

// ---------- Theme enumeration ----------

enum ShadowTheme {
	ThemeForest = 0,
	ThemeWinterVillage,
	ThemeNativity,
	ThemeSnowscape
};

// ---------- Shape / geometry helpers ----------

/// Add a 5-pointed star polygon centred at (cx, cy) with outer radius r.
static void addStarShape(QPainterPath &path, double cx, double cy, double r)
{
	const double ir = r * 0.4;
	QPolygonF poly;
	for (int i = 0; i < 10; ++i) {
		const double a = (i * M_PI / 5.0) - M_PI / 2.0;
		const double cr = (i % 2 == 0) ? r : ir;
		poly << QPointF(cx + cr * qCos(a), cy + cr * qSin(a));
	}
	path.addPolygon(poly);
	path.closeSubpath();
}

/// Add small rectangular alignment tabs protruding from a disc edge
/// at left (180 deg), right (0 deg) and bottom (270 deg).
static void addDiscTabs(QPainterPath &path, double cx, double cy, double R)
{
	const double hw = kTabW / 2.0;
	// Right
	path.addRect(cx + R, cy - hw, kTabD, kTabW);
	// Left
	path.addRect(cx - R - kTabD, cy - hw, kTabD, kTabW);
	// Bottom
	path.addRect(cx - hw, cy + R, kTabW, kTabD);
}

/// Add notch slots in the frame ring inner edge at matching positions.
static void addRingNotches(QPainterPath &path, double cx, double cy,
						   double innerR)
{
	const double hw = kTabW / 2.0;
	path.addRect(cx + innerR, cy - hw, kTabD, kTabW);
	path.addRect(cx - innerR - kTabD, cy - hw, kTabD, kTabW);
	path.addRect(cx - hw, cy + innerR, kTabW, kTabD);
}

/// Map layer count (2-4) to abstract role indices.
/// Roles: 0 = back, 1 = mid_far, 2 = mid_near, 3 = front.
static QVector<int> sceneRoles(int numLayers)
{
	switch (numLayers) {
	case 2:  return {0, 3};
	case 4:  return {0, 1, 2, 3};
	default: return {0, 1, 3};
	}
}

/// Build a sky-cutout path: terrain profile left-to-right, then arc over
/// the top of the disc back to the start.
static QPainterPath buildSkyCutout(double cx, double cy, double R,
								   const QVector<QPointF> &terrain)
{
	if (terrain.size() < 2)
		return QPainterPath();

	QPainterPath sky;
	sky.moveTo(terrain.first());
	for (int i = 1; i < terrain.size(); ++i)
		sky.lineTo(terrain[i]);

	// Angles at left/right terrain-disc intersections (Qt arcTo convention).
	const QPointF &rp = terrain.last();
	const QPointF &lp = terrain.first();
	const double sa = qRadiansToDegrees(qAtan2(-(rp.y() - cy), rp.x() - cx));
	const double ea = qRadiansToDegrees(qAtan2(-(lp.y() - cy), lp.x() - cx));
	double sweep = ea - sa;
	if (sweep <= 0.0)
		sweep += 360.0;

	sky.arcTo(cx - R, cy - R, 2.0 * R, 2.0 * R, sa, sweep);
	sky.closeSubpath();
	return sky;
}

// ---------- Per-theme back-layer decoration ----------

static void addBackDecoration(QPainterPath &layer, double cx, double cy,
							  double discR, int theme)
{
	switch (theme) {
	case ThemeForest: {
		// Scattered stars + moon circle
		addStarShape(layer, cx - discR * 0.50, cy - discR * 0.50, discR * 0.06);
		addStarShape(layer, cx - discR * 0.20, cy - discR * 0.70, discR * 0.05);
		addStarShape(layer, cx + discR * 0.30, cy - discR * 0.55, discR * 0.07);
		addStarShape(layer, cx + discR * 0.60, cy - discR * 0.40, discR * 0.04);
		addStarShape(layer, cx - discR * 0.10, cy - discR * 0.30, discR * 0.05);
		addStarShape(layer, cx + discR * 0.10, cy - discR * 0.65, discR * 0.06);
		// Moon (simple circle hole)
		layer.addEllipse(QPointF(cx + discR * 0.45, cy - discR * 0.55),
						 discR * 0.12, discR * 0.12);
		break;
	}
	case ThemeWinterVillage: {
		// Scattered small stars
		for (int i = 0; i < 8; ++i) {
			const double sx = cx + discR * 0.65 * qCos(i * 0.8 + 0.3);
			const double sy = cy - discR * (0.30 + 0.40 * qAbs(qSin(i * 1.1)));
			addStarShape(layer, sx, sy,
						 discR * 0.04 + (i % 3) * discR * 0.015);
		}
		break;
	}
	case ThemeNativity: {
		// Large star of Bethlehem + two small flanking stars
		addStarShape(layer, cx, cy - discR * 0.55, discR * 0.15);
		addStarShape(layer, cx - discR * 0.40, cy - discR * 0.40, discR * 0.05);
		addStarShape(layer, cx + discR * 0.50, cy - discR * 0.45, discR * 0.04);
		break;
	}
	case ThemeSnowscape: {
		// Snowflake holes (small circles)
		for (int i = 0; i < 10; ++i) {
			const double sx = cx + discR * 0.55 * qCos(i * 0.63 + 0.2);
			const double sy = cy - discR * (0.20 + 0.50 * qAbs(qSin(i * 0.9 + 0.1)));
			layer.addEllipse(QPointF(sx, sy), discR * 0.03, discR * 0.03);
		}
		break;
	}
	}
}

// ---------- Terrain profile builders ----------

/// Forest terrain: pine tree silhouettes.
static void buildForestTerrain(QVector<QPointF> &pts, double cx,
							   double baseY, double xEdge, double discR,
							   int role)
{
	if (role == 1 || role == 2) {
		// Pine tree line
		const int nTrees = (role == 1) ? 5 : 4;
		const double span = 2.0 * xEdge;
		const double spacing = span / (nTrees + 1);
		for (int i = 0; i < nTrees; ++i) {
			const double tx = cx - xEdge + (i + 1) * spacing;
			const double tw = spacing * 0.50;
			const double th = discR * ((role == 1) ? 0.25 : 0.35)
							  * (0.80 + 0.40 * ((i + 1) % 2));
			pts << QPointF(tx - tw / 2.0, baseY);
			pts << QPointF(tx, baseY - th);
			pts << QPointF(tx + tw / 2.0, baseY);
		}
	} else {
		// Front: gentle ground + deer silhouette
		const double span = 2.0 * xEdge;
		for (int i = 1; i < 4; ++i) {
			const double x = cx - xEdge + i * span / 4.0;
			const double bh = discR * 0.04 * qSin(i * M_PI / 4.0);
			pts << QPointF(x, baseY - bh);
		}
		// Deer silhouette (simplified polygon bump)
		const double dx = cx + discR * 0.10;
		const double dw = discR * 0.22;
		const double dh = discR * 0.18;
		pts << QPointF(dx - dw / 2.0, baseY);
		pts << QPointF(dx - dw / 2.0, baseY - dh * 0.55);
		pts << QPointF(dx - dw / 4.0, baseY - dh * 0.55);
		pts << QPointF(dx - dw / 5.0, baseY - dh);
		pts << QPointF(dx,            baseY - dh * 0.70);
		pts << QPointF(dx + dw / 5.0, baseY - dh * 0.60);
		pts << QPointF(dx + dw / 2.0, baseY - dh * 0.45);
		pts << QPointF(dx + dw / 2.0, baseY);
	}
}

/// Winter Village terrain: houses / church / fence / snowman.
static void buildVillageTerrain(QVector<QPointF> &pts, double cx,
								double baseY, double xEdge, double discR,
								int role)
{
	if (role == 1 || role == 2) {
		// Houses (rectangles with triangle roofs)
		const int nHouses = (role == 1) ? 3 : 4;
		const double span = 2.0 * xEdge;
		const double spacing = span / (nHouses + 1);
		for (int i = 0; i < nHouses; ++i) {
			const double hx = cx - xEdge + (i + 1) * spacing;
			const double hw = spacing * 0.40;
			double wallH = discR * ((role == 1) ? 0.15 : 0.22)
						   * (0.80 + 0.30 * (i % 2));
			double roofH = wallH * 0.50;
			// Central house is a taller church in the near-mid layer
			if (role == 2 && i == nHouses / 2) {
				wallH *= 1.30;
				roofH *= 1.50;
			}
			pts << QPointF(hx - hw / 2.0, baseY);
			pts << QPointF(hx - hw / 2.0, baseY - wallH);
			pts << QPointF(hx, baseY - wallH - roofH);
			pts << QPointF(hx + hw / 2.0, baseY - wallH);
			pts << QPointF(hx + hw / 2.0, baseY);
		}
	} else {
		// Front: fence posts + snowman
		const double span = 2.0 * xEdge;
		const int nPosts = 6;
		const double fenceEnd = cx - xEdge + span * 0.55;
		const double postSpacing = (fenceEnd - (cx - xEdge)) / (nPosts + 1);
		const double fenceH = discR * 0.10;

		for (int i = 0; i < nPosts; ++i) {
			const double px = cx - xEdge + (i + 1) * postSpacing;
			pts << QPointF(px - postSpacing * 0.12, baseY);
			pts << QPointF(px, baseY - fenceH);
			pts << QPointF(px + postSpacing * 0.12, baseY);
		}
		// Gap before snowman
		const double sx = cx + discR * 0.20;
		const double bodyR = discR * 0.10;
		pts << QPointF(sx - bodyR, baseY);
		pts << QPointF(sx - bodyR * 0.90, baseY - bodyR * 0.80);
		pts << QPointF(sx - bodyR * 0.55, baseY - bodyR * 1.30);
		pts << QPointF(sx - bodyR * 0.35, baseY - bodyR * 1.80);
		pts << QPointF(sx, baseY - bodyR * 2.20);
		pts << QPointF(sx + bodyR * 0.35, baseY - bodyR * 1.80);
		pts << QPointF(sx + bodyR * 0.55, baseY - bodyR * 1.30);
		pts << QPointF(sx + bodyR * 0.90, baseY - bodyR * 0.80);
		pts << QPointF(sx + bodyR, baseY);
	}
}

/// Nativity terrain: stable roof / manger scene.
static void buildNativityTerrain(QVector<QPointF> &pts, double cx,
								 double baseY, double xEdge, double discR,
								 int role)
{
	if (role == 1 || role == 2) {
		// Stable roof (wide triangle / trapezoid)
		const double roofW = xEdge * ((role == 1) ? 1.00 : 1.20);
		const double roofH = discR * ((role == 1) ? 0.35 : 0.45);
		pts << QPointF(cx - roofW, baseY);
		pts << QPointF(cx - roofW, baseY - roofH * 0.55);
		pts << QPointF(cx, baseY - roofH);
		pts << QPointF(cx + roofW, baseY - roofH * 0.55);
		pts << QPointF(cx + roofW, baseY);
	} else {
		// Front: manger scene (simplified figures)
		const double figW = discR * 0.09;
		const double figH = discR * 0.22;
		const double headR = discR * 0.04;

		// Figure 1 (left)
		const double f1 = cx - discR * 0.22;
		pts << QPointF(f1 - figW / 2.0, baseY);
		pts << QPointF(f1 - figW / 2.0, baseY - figH);
		pts << QPointF(f1, baseY - figH - headR);
		pts << QPointF(f1 + figW / 2.0, baseY - figH);
		pts << QPointF(f1 + figW / 2.0, baseY);

		// Manger (low rectangular bump in the centre)
		const double mhw = discR * 0.12;
		const double mh  = discR * 0.08;
		pts << QPointF(cx - mhw, baseY);
		pts << QPointF(cx - mhw, baseY - mh);
		pts << QPointF(cx + mhw, baseY - mh);
		pts << QPointF(cx + mhw, baseY);

		// Figure 2 (right)
		const double f2 = cx + discR * 0.25;
		pts << QPointF(f2 - figW / 2.0, baseY);
		pts << QPointF(f2 - figW / 2.0, baseY - figH * 0.80);
		pts << QPointF(f2, baseY - figH * 0.80 - headR);
		pts << QPointF(f2 + figW / 2.0, baseY - figH * 0.80);
		pts << QPointF(f2 + figW / 2.0, baseY);
	}
}

/// Snowscape terrain: rolling hills / trees + cabin.
static void buildSnowscapeTerrain(QVector<QPointF> &pts, double cx,
								  double baseY, double xEdge, double discR,
								  int role)
{
	if (role == 1 || role == 2) {
		// Rolling hills (sinusoidal bumps)
		const int nHills = (role == 1) ? 2 : 3;
		const double span = 2.0 * xEdge;
		const double hillW = span / nHills;
		for (int h = 0; h < nHills; ++h) {
			const double hcx = cx - xEdge + h * hillW + hillW / 2.0;
			const double hh = discR * ((role == 1) ? 0.20 : 0.15)
							  * (1.0 + 0.30 * (h % 2));
			const int segs = 8;
			for (int s = 0; s <= segs; ++s) {
				const double t = static_cast<double>(s) / segs;
				const double x = hcx - hillW / 2.0 + t * hillW;
				const double y = baseY - hh * qSin(t * M_PI);
				pts << QPointF(x, y);
			}
		}
	} else {
		// Front: cabin + pine trees
		const double cabX = cx - discR * 0.18;
		const double cabW = discR * 0.24;
		const double wallH = discR * 0.14;
		const double roofH = discR * 0.10;
		pts << QPointF(cabX - cabW / 2.0, baseY);
		pts << QPointF(cabX - cabW / 2.0, baseY - wallH);
		pts << QPointF(cabX, baseY - wallH - roofH);
		pts << QPointF(cabX + cabW / 2.0, baseY - wallH);
		pts << QPointF(cabX + cabW / 2.0, baseY);

		// Three pine trees to the right
		for (int i = 0; i < 3; ++i) {
			const double tx = cx + discR * (0.12 + i * 0.18);
			const double tw = discR * 0.10;
			const double th = discR * 0.18 * (1.0 + 0.20 * i);
			if (tx + tw / 2.0 < cx + xEdge - 2.0) {
				pts << QPointF(tx - tw / 2.0, baseY);
				pts << QPointF(tx, baseY - th);
				pts << QPointF(tx + tw / 2.0, baseY);
			}
		}
	}
}

// ---------- Scene layer builder ----------

/// Build one scene-layer disc with its silhouette or decorative holes.
static QPainterPath buildSceneLayer(double cx, double cy, double discR,
									int theme, int role)
{
	QPainterPath layer;

	// Disc outline
	layer.addEllipse(QPointF(cx, cy), discR, discR);

	// Alignment tabs
	addDiscTabs(layer, cx, cy, discR);

	if (role == 0) {
		// Back layer: full disc with decorative punch-through holes
		addBackDecoration(layer, cx, cy, discR, theme);
		return layer;
	}

	// --- Mid / front layers: disc with sky cutout ---
	double groundFrac;
	switch (role) {
	case 1:  groundFrac = 0.20; break;
	case 2:  groundFrac = 0.35; break;
	default: groundFrac = 0.50; break;  // front
	}

	const double baseY = cy + discR * groundFrac;
	const double gY = discR * groundFrac;
	const double xEdge = qSqrt(discR * discR - gY * gY);

	QVector<QPointF> terrain;
	terrain << QPointF(cx - xEdge, baseY); // left disc intersection

	switch (theme) {
	case ThemeForest:
		buildForestTerrain(terrain, cx, baseY, xEdge, discR, role);
		break;
	case ThemeWinterVillage:
		buildVillageTerrain(terrain, cx, baseY, xEdge, discR, role);
		break;
	case ThemeNativity:
		buildNativityTerrain(terrain, cx, baseY, xEdge, discR, role);
		break;
	case ThemeSnowscape:
		buildSnowscapeTerrain(terrain, cx, baseY, xEdge, discR, role);
		break;
	}

	terrain << QPointF(cx + xEdge, baseY); // right disc intersection

	QPainterPath skyCut = buildSkyCutout(cx, cy, discR, terrain);
	if (!skyCut.isEmpty())
		layer.addPath(skyCut);

	return layer;
}

// ---------- Complete shadow-box piece assembly ----------

struct ShadowBoxPieces {
	QPainterPath frame;             // frame ring + spacer rings
	QVector<QPainterPath> layers;   // N scene-layer discs
};

static ShadowBoxPieces buildShadowBoxPieces(double diameter, double borderW,
											int numLayers, int theme,
											double holeR)
{
	ShadowBoxPieces result;

	const double outerR = diameter / 2.0;
	const double innerR = qMax(outerR - borderW, 10.0);
	const double step = diameter + kGap;

	double xPos = 0.0;

	// --- Frame ring ---
	result.frame.addEllipse(QPointF(xPos, 0), outerR, outerR);
	result.frame.addEllipse(QPointF(xPos, 0), innerR, innerR);
	addRingNotches(result.frame, xPos, 0, innerR);

	if (holeR > 0.5) {
		const double holeCY = -outerR + borderW / 2.0;
		result.frame.addEllipse(QPointF(xPos, holeCY), holeR, holeR);
	}

	xPos += step;

	// --- Spacer rings (numLayers - 1, plain concentric circles) ---
	const int numSpacers = numLayers - 1;
	for (int i = 0; i < numSpacers; ++i) {
		result.frame.addEllipse(QPointF(xPos, 0), outerR, outerR);
		result.frame.addEllipse(QPointF(xPos, 0), innerR, innerR);
		xPos += step;
	}

	// --- Scene layers ---
	const QVector<int> roles = sceneRoles(numLayers);
	for (int i = 0; i < numLayers; ++i) {
		result.layers.push_back(
			buildSceneLayer(xPos, 0, innerR, theme, roles[i]));
		xPos += step;
	}

	return result;
}

// =========================================================================
// ShadowBoxOrnamentOverlay implementation
// =========================================================================

ShadowBoxOrnamentOverlay::ShadowBoxOrnamentOverlay(GeneratorOverlayHost *host,
												   QWidget *canvasContainer,
												   QWidget *parent)
	: GeneratorOverlay(host, canvasContainer, parent)
{
	setPreviewDebounceMs(100);
}

QVector<QColor> ShadowBoxOrnamentOverlay::previewColors() const
{
	const int n = layerCountCombo_->currentIndex() + 2;
	QVector<QColor> colors;
	// Frame colour (accent-derived)
	colors << QColor(120, 80, 160, 220);
	// Scene layers: spread across hues for visual distinction
	static const int kHues[] = {200, 160, 120, 40};
	for (int i = 0; i < n; ++i)
		colors << QColor::fromHsv(kHues[i % 4], 150, 200, 220);
	return colors;
}

void ShadowBoxOrnamentOverlay::buildForm(QFormLayout *form)
{
	diameterSpin_ = new QDoubleSpinBox(this);
	diameterSpin_->setRange(50.0, 200.0);
	diameterSpin_->setDecimals(1);
	diameterSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Frame diameter:"), diameterSpin_);

	borderWidthSpin_ = new QDoubleSpinBox(this);
	borderWidthSpin_->setRange(3.0, 15.0);
	borderWidthSpin_->setDecimals(1);
	borderWidthSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Border width:"), borderWidthSpin_);

	layerCountCombo_ = new QComboBox(this);
	layerCountCombo_->addItem(QStringLiteral("2"));
	layerCountCombo_->addItem(QStringLiteral("3"));
	layerCountCombo_->addItem(QStringLiteral("4"));
	form->addRow(QStringLiteral("Layers:"), layerCountCombo_);

	themeCombo_ = new QComboBox(this);
	themeCombo_->addItem(QStringLiteral("Forest"));
	themeCombo_->addItem(QStringLiteral("Winter Village"));
	themeCombo_->addItem(QStringLiteral("Nativity"));
	themeCombo_->addItem(QStringLiteral("Snowscape"));
	form->addRow(QStringLiteral("Scene theme:"), themeCombo_);

	hangingHoleSpin_ = new QDoubleSpinBox(this);
	hangingHoleSpin_->setRange(0.0, 8.0);
	hangingHoleSpin_->setDecimals(1);
	hangingHoleSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Hanging hole dia:"), hangingHoleSpin_);

	spacerThickSpin_ = new QDoubleSpinBox(this);
	spacerThickSpin_->setRange(2.0, 10.0);
	spacerThickSpin_->setDecimals(1);
	spacerThickSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Spacer thickness:"), spacerThickSpin_);

	// Connect all controls to live preview
	connect(diameterSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(borderWidthSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(layerCountCombo_, qOverload<int>(&QComboBox::currentIndexChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(themeCombo_, qOverload<int>(&QComboBox::currentIndexChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(hangingHoleSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(spacerThickSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
}

void ShadowBoxOrnamentOverlay::loadSettings(QSettings &s)
{
	const QString kb = settingsKeyBase();
	diameterSpin_->setValue(
		s.value(kb + QStringLiteral("diameterMm"), 100.0).toDouble());
	borderWidthSpin_->setValue(
		s.value(kb + QStringLiteral("borderWidthMm"), 5.0).toDouble());
	layerCountCombo_->setCurrentIndex(
		std::clamp(s.value(kb + QStringLiteral("layerCount"), 1).toInt(), 0, 2));
	themeCombo_->setCurrentIndex(
		std::clamp(s.value(kb + QStringLiteral("theme"), 0).toInt(), 0, 3));
	hangingHoleSpin_->setValue(
		s.value(kb + QStringLiteral("hangingHoleMm"), 3.0).toDouble());
	spacerThickSpin_->setValue(
		s.value(kb + QStringLiteral("spacerThickMm"), 3.0).toDouble());
}

void ShadowBoxOrnamentOverlay::saveSettings(QSettings &s)
{
	const QString kb = settingsKeyBase();
	s.setValue(kb + QStringLiteral("diameterMm"), diameterSpin_->value());
	s.setValue(kb + QStringLiteral("borderWidthMm"), borderWidthSpin_->value());
	s.setValue(kb + QStringLiteral("layerCount"), layerCountCombo_->currentIndex());
	s.setValue(kb + QStringLiteral("theme"), themeCombo_->currentIndex());
	s.setValue(kb + QStringLiteral("hangingHoleMm"), hangingHoleSpin_->value());
	s.setValue(kb + QStringLiteral("spacerThickMm"), spacerThickSpin_->value());
}

// ---------- Preview ----------

QVector<QPainterPath> ShadowBoxOrnamentOverlay::generatePreviewPaths()
{
	const int numLayers = layerCountCombo_->currentIndex() + 2;
	const double holeR = hangingHoleSpin_->value() / 2.0;

	ShadowBoxPieces pieces = buildShadowBoxPieces(
		diameterSpin_->value(), borderWidthSpin_->value(),
		numLayers, themeCombo_->currentIndex(), holeR);

	// Compute combined bounding rect for centred preview
	QPainterPath combined;
	combined.addPath(pieces.frame);
	for (const auto &lp : pieces.layers)
		combined.addPath(lp);

	if (combined.isEmpty())
		return {};

	const QRectF wa = host()->hostWorkAreaRect();
	const QRectF b = combined.boundingRect();
	const QPointF delta(wa.center().x() - b.center().x(),
						wa.center().y() - b.center().y());
	const QTransform tr = QTransform::fromTranslate(delta.x(), delta.y());

	QVector<QPainterPath> result;
	result << tr.map(pieces.frame);
	for (const auto &lp : pieces.layers)
		result << tr.map(lp);
	return result;
}

// ---------- Commit ----------

void ShadowBoxOrnamentOverlay::commitToCanvas()
{
	auto *h = host();
	if (!h->hasStructuredDoc())
		return;

	const int numLayers = layerCountCombo_->currentIndex() + 2;
	const double holeR = hangingHoleSpin_->value() / 2.0;

	ShadowBoxPieces pieces = buildShadowBoxPieces(
		diameterSpin_->value(), borderWidthSpin_->value(),
		numLayers, themeCombo_->currentIndex(), holeR);

	// Combined bounding rect for centring
	QPainterPath combined;
	combined.addPath(pieces.frame);
	for (const auto &lp : pieces.layers)
		combined.addPath(lp);

	if (combined.isEmpty())
		return;

	const QRectF wa = h->hostWorkAreaRect();
	const QRectF b = combined.boundingRect();
	const QPointF delta(wa.center().x() - b.center().x(),
						wa.center().y() - b.center().y());

	laserapp::SvgDocument before = h->currentDocument();
	laserapp::SvgDocument after = h->makeGeneratorBaseDoc();
	const QVector<int> layers =
		h->ensureGenLayers(after, numLayers + 1, QStringLiteral("Shadow Box"));

	QVector<int> newIndices;

	// Layer 0: Frame ring + spacer rings
	{
		laserapp::SvgShape s;
		s.type = laserapp::SvgShapeType::Path;
		s.path = pieces.frame;
		s.translate = delta;
		s.layerIndex = layers[0];
		s.style.stroke = after.layers[layers[0]].color;
		s.style.strokeWidth = 1.0;
		s.style.fillNone = true;
		s.outputEnabled = true;
		newIndices.push_back(after.shapes.size());
		after.shapes.push_back(std::move(s));
	}

	// Layers 1..N: scene discs
	for (int i = 0; i < numLayers; ++i) {
		laserapp::SvgShape s;
		s.type = laserapp::SvgShapeType::Path;
		s.path = pieces.layers[i];
		s.translate = delta;
		s.layerIndex = layers[i + 1];
		s.style.stroke = after.layers[layers[i + 1]].color;
		s.style.strokeWidth = 1.0;
		s.style.fillNone = true;
		s.outputEnabled = true;
		newIndices.push_back(after.shapes.size());
		after.shapes.push_back(std::move(s));
	}

	h->pushGeneratorCommand(QStringLiteral("Generate Shadow Box Ornament"),
							before, after, newIndices);
	h->showStatusMessage(
		QStringLiteral("Shadow box ornament: %1 mm, %2 layers, %3 theme, %4 spacer(s)")
			.arg(diameterSpin_->value(), 0, 'f', 1)
			.arg(numLayers)
			.arg(themeCombo_->currentText())
			.arg(numLayers - 1),
		3000);
}
