// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "christmas_tree_3d_overlay.h"
#include "mainwindow.h"

#include <QCheckBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QPainterPath>
#include <QSpinBox>
#include <QtMath>

ChristmasTree3dOverlay::ChristmasTree3dOverlay(GeneratorOverlayHost *host,
												QWidget *canvasContainer,
												QWidget *parent)
	: GeneratorOverlay(host, canvasContainer, parent)
{
	setPreviewDebounceMs(50);
}

// ---------- Form / Settings ----------

void ChristmasTree3dOverlay::buildForm(QFormLayout *form) {
	heightSpin_ = new QDoubleSpinBox(this);
	heightSpin_->setRange(50.0, 300.0);
	heightSpin_->setDecimals(1);
	heightSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Overall height:"), heightSpin_);

	baseWidthSpin_ = new QDoubleSpinBox(this);
	baseWidthSpin_->setRange(30.0, 200.0);
	baseWidthSpin_->setDecimals(1);
	baseWidthSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Base width:"), baseWidthSpin_);

	tiersSpin_ = new QSpinBox(this);
	tiersSpin_->setRange(2, 6);
	form->addRow(QStringLiteral("Number of tiers:"), tiersSpin_);

	trunkWidthSpin_ = new QDoubleSpinBox(this);
	trunkWidthSpin_->setRange(5.0, 30.0);
	trunkWidthSpin_->setDecimals(1);
	trunkWidthSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Trunk width:"), trunkWidthSpin_);

	trunkHeightSpin_ = new QDoubleSpinBox(this);
	trunkHeightSpin_->setRange(10.0, 50.0);
	trunkHeightSpin_->setDecimals(1);
	trunkHeightSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Trunk height:"), trunkHeightSpin_);

	materialThickSpin_ = new QDoubleSpinBox(this);
	materialThickSpin_->setRange(1.0, 10.0);
	materialThickSpin_->setDecimals(1);
	materialThickSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Material thickness:"), materialThickSpin_);

	starCheck_ = new QCheckBox(QStringLiteral("Star topper"), this);
	form->addRow(QString(), starCheck_);

	starSizeSpin_ = new QDoubleSpinBox(this);
	starSizeSpin_->setRange(10.0, 40.0);
	starSizeSpin_->setDecimals(1);
	starSizeSpin_->setSuffix(QStringLiteral(" mm"));
	starSizeSpin_->setEnabled(false);
	form->addRow(QStringLiteral("Star size:"), starSizeSpin_);

	ornamentCheck_ = new QCheckBox(QStringLiteral("Ornament holes"), this);
	form->addRow(QString(), ornamentCheck_);

	ornamentDiaSpin_ = new QDoubleSpinBox(this);
	ornamentDiaSpin_->setRange(2.0, 6.0);
	ornamentDiaSpin_->setDecimals(1);
	ornamentDiaSpin_->setSuffix(QStringLiteral(" mm"));
	ornamentDiaSpin_->setEnabled(false);
	form->addRow(QStringLiteral("Ornament hole dia:"), ornamentDiaSpin_);

	connect(heightSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(baseWidthSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(tiersSpin_, qOverload<int>(&QSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(trunkWidthSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(trunkHeightSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(materialThickSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(starCheck_, &QCheckBox::toggled,
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(starSizeSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(ornamentCheck_, &QCheckBox::toggled,
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(ornamentDiaSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);

	connect(starCheck_, &QCheckBox::toggled,
			starSizeSpin_, &QWidget::setEnabled);
	connect(ornamentCheck_, &QCheckBox::toggled,
			ornamentDiaSpin_, &QWidget::setEnabled);
}

void ChristmasTree3dOverlay::loadSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	heightSpin_->setValue(s.value(kb + QStringLiteral("heightMm"), 120.0).toDouble());
	baseWidthSpin_->setValue(s.value(kb + QStringLiteral("baseWidthMm"), 80.0).toDouble());
	tiersSpin_->setValue(std::clamp(s.value(kb + QStringLiteral("tiers"), 3).toInt(), 2, 6));
	trunkWidthSpin_->setValue(s.value(kb + QStringLiteral("trunkWidthMm"), 10.0).toDouble());
	trunkHeightSpin_->setValue(s.value(kb + QStringLiteral("trunkHeightMm"), 20.0).toDouble());
	materialThickSpin_->setValue(s.value(kb + QStringLiteral("materialThickMm"), 3.0).toDouble());
	starCheck_->setChecked(s.value(kb + QStringLiteral("starTopper"), true).toBool());
	starSizeSpin_->setValue(s.value(kb + QStringLiteral("starSizeMm"), 20.0).toDouble());
	ornamentCheck_->setChecked(s.value(kb + QStringLiteral("ornamentHoles"), false).toBool());
	ornamentDiaSpin_->setValue(s.value(kb + QStringLiteral("ornamentHoleDiaMm"), 3.0).toDouble());
}

void ChristmasTree3dOverlay::saveSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	s.setValue(kb + QStringLiteral("heightMm"), heightSpin_->value());
	s.setValue(kb + QStringLiteral("baseWidthMm"), baseWidthSpin_->value());
	s.setValue(kb + QStringLiteral("tiers"), tiersSpin_->value());
	s.setValue(kb + QStringLiteral("trunkWidthMm"), trunkWidthSpin_->value());
	s.setValue(kb + QStringLiteral("trunkHeightMm"), trunkHeightSpin_->value());
	s.setValue(kb + QStringLiteral("materialThickMm"), materialThickSpin_->value());
	s.setValue(kb + QStringLiteral("starTopper"), starCheck_->isChecked());
	s.setValue(kb + QStringLiteral("starSizeMm"), starSizeSpin_->value());
	s.setValue(kb + QStringLiteral("ornamentHoles"), ornamentCheck_->isChecked());
	s.setValue(kb + QStringLiteral("ornamentHoleDiaMm"), ornamentDiaSpin_->value());
}

// ---------- Geometry helpers ----------

/// Build a single tree profile piece.
///
/// Coordinate system: y=0 at the very top of the piece (star tip or crown top),
/// y=overallHeight at trunk bottom.  x=0 is the centre axis.
///
/// @param slotFromTop  true  -> slot runs from y=0 down to y=overallHeight/2  (Piece A)
///                     false -> slot runs from y=overallHeight/2 to y=overallHeight (Piece B)
static QPainterPath buildTreeProfile(double overallHeight, double baseWidth,
									  int tiers, double trunkWidth,
									  double trunkHeight, double materialThick,
									  bool starTopper, double starSize,
									  bool ornamentHoles, double ornamentDia,
									  bool slotFromTop)
{
	QPainterPath path;

	const double slotWidth = materialThick + 0.2;
	const double slotHalfW = slotWidth / 2.0;
	const double trunkHalfW = trunkWidth / 2.0;

	// --- Star space ---
	double starOuterR = 0;
	double starInnerR = 0;
	double starSpaceY = 0; // vertical space reserved for the star at the top
	if (starTopper) {
		starOuterR = starSize / 2.0;
		starInnerR = starOuterR * 0.38;
		starSpaceY = starOuterR + starInnerR;
	}

	// --- Crown / tier geometry ---
	// crownStartY = top of crown (just below star region)
	// crownEndY   = bottom of crown (where trunk begins)
	const double crownStartY = starSpaceY;
	const double crownEndY = overallHeight - trunkHeight;
	const double crownHeight = crownEndY - crownStartY;
	if (crownHeight <= 0) return path;

	const double tierHeight = crownHeight / tiers;
	const double lip = crownHeight * 0.025; // horizontal lip at each tier step

	// Tier i (0 = bottom / widest, tiers-1 = top / narrowest)
	// In screen coordinates tier 0 is near the trunk, tier tiers-1 near the top.
	auto tierHalfWidBottom = [&](int i) -> double {
		double hw = (baseWidth / 2.0) * (1.0 - static_cast<double>(i) / (tiers + 1));
		if (i > 0) hw += lip;
		return hw;
	};
	auto tierHalfWidTop = [&](int i) -> double {
		return (baseWidth / 2.0) * (1.0 - static_cast<double>(i + 1) / (tiers + 1));
	};
	auto tierBottomY = [&](int i) -> double {
		return crownEndY - i * tierHeight;
	};
	auto tierTopY = [&](int i) -> double {
		return crownEndY - (i + 1) * tierHeight;
	};

	// ============================================================
	// 1.  Outline
	// ============================================================

	// --- Left side, bottom-to-top ---
	path.moveTo(-trunkHalfW, overallHeight);          // bottom-left of trunk
	path.lineTo(-trunkHalfW, crownEndY);              // top-left of trunk
	path.lineTo(-tierHalfWidBottom(0), crownEndY);    // step out to tier 0 bottom

	for (int i = 0; i < tiers; ++i) {
		path.lineTo(-tierHalfWidTop(i), tierTopY(i));          // diagonal up the tier
		if (i < tiers - 1)
			path.lineTo(-tierHalfWidBottom(i + 1), tierTopY(i)); // step out to next tier
	}

	// --- Star or flat top ---
	if (starTopper && starOuterR > 1.0) {
		// Star centre is at (0, starOuterR) so the tip vertex sits at y=0.
		const double starCx = 0;
		const double starCy = starOuterR;

		// Compute all 10 star vertices (alternating outer / inner).
		QVector<QPointF> sv(10);
		for (int j = 0; j < 10; ++j) {
			const double angle = -M_PI / 2.0 + j * M_PI / 5.0;
			const double r = (j % 2 == 0) ? starOuterR : starInnerR;
			sv[j] = QPointF(starCx + r * qCos(angle),
							starCy + r * qSin(angle));
		}

		// Trace the upper portion of the star (vertices 7-8-9-0-1-2-3).
		// Vertices 4,5,6 are below crownStartY and merge into the crown body.
		path.lineTo(sv[7]);
		path.lineTo(sv[8]);
		path.lineTo(sv[9]);
		path.lineTo(sv[0]);
		path.lineTo(sv[1]);
		path.lineTo(sv[2]);
		path.lineTo(sv[3]);

		// Connect to right crown edge
		path.lineTo(tierHalfWidTop(tiers - 1), crownStartY);
	} else {
		// Flat top
		path.lineTo(tierHalfWidTop(tiers - 1), crownStartY);
	}

	// --- Right side, top-to-bottom (mirror) ---
	for (int i = tiers - 1; i >= 0; --i) {
		path.lineTo(tierHalfWidTop(i), tierTopY(i));
		path.lineTo(tierHalfWidBottom(i), tierBottomY(i));
	}

	path.lineTo(trunkHalfW, crownEndY);               // top-right of trunk
	path.lineTo(trunkHalfW, overallHeight);            // bottom-right of trunk
	path.closeSubpath();

	// ============================================================
	// 2.  Centre slot (interlocking)
	// ============================================================
	const double slotTop = slotFromTop ? 0.0 : overallHeight / 2.0;
	const double slotBot = slotFromTop ? overallHeight / 2.0 : overallHeight;
	path.addRect(-slotHalfW, slotTop, slotWidth, slotBot - slotTop);

	// ============================================================
	// 3.  Ornament holes
	// ============================================================
	if (ornamentHoles && ornamentDia > 0) {
		const double ornR = ornamentDia / 2.0;
		const double margin = ornR + 2.0; // min distance from edges / slot

		const double yFracs[] = {0.30, 0.70};
		const double xFracs[] = {-0.65, -0.35, 0.35, 0.65};

		for (int i = 0; i < tiers; ++i) {
			const double yBot = tierBottomY(i);
			const double yTop = tierTopY(i);
			const double hwBot = tierHalfWidBottom(i);
			const double hwTop = tierHalfWidTop(i);

			for (double yf : yFracs) {
				// Interpolate y within the tier (yBot > yTop in screen coords)
				const double y = yBot + (yTop - yBot) * yf;
				if (y < yTop + margin || y > yBot - margin) continue;

				// Half-width at this y
				const double frac = (yBot - y) / (yBot - yTop);
				const double hw = hwBot + (hwTop - hwBot) * frac;

				for (double xf : xFracs) {
					const double x = xf * hw;
					if (qAbs(x) < slotHalfW + margin) continue; // too close to slot
					if (qAbs(x) > hw - margin) continue;        // too close to edge
					path.addEllipse(QPointF(x, y), ornR, ornR);
				}
			}
		}
	}

	return path;
}

/// Build both tree pieces side by side with a 5 mm gap.
static QPainterPath buildTreePieces(double overallHeight, double baseWidth,
									 int tiers, double trunkWidth,
									 double trunkHeight, double materialThick,
									 bool starTopper, double starSize,
									 bool ornamentHoles, double ornamentDia)
{
	QPainterPath pieceA = buildTreeProfile(
		overallHeight, baseWidth, tiers, trunkWidth, trunkHeight,
		materialThick, starTopper, starSize, ornamentHoles, ornamentDia,
		/*slotFromTop=*/true);

	QPainterPath pieceB = buildTreeProfile(
		overallHeight, baseWidth, tiers, trunkWidth, trunkHeight,
		materialThick, starTopper, starSize, ornamentHoles, ornamentDia,
		/*slotFromTop=*/false);

	if (pieceA.isEmpty()) return {};

	const double gap = 5.0;
	const QRectF bounds = pieceA.boundingRect();
	const double halfSpan = (bounds.width() + gap) / 2.0;

	QPainterPath combined;
	combined.addPath(pieceA.translated(-halfSpan, 0));
	combined.addPath(pieceB.translated(halfSpan, 0));
	return combined;
}

// ---------- Preview / Commit ----------

QVector<QPainterPath> ChristmasTree3dOverlay::generatePreviewPaths() {
	QPainterPath combined = buildTreePieces(
		heightSpin_->value(), baseWidthSpin_->value(),
		tiersSpin_->value(), trunkWidthSpin_->value(),
		trunkHeightSpin_->value(), materialThickSpin_->value(),
		starCheck_->isChecked(), starSizeSpin_->value(),
		ornamentCheck_->isChecked(), ornamentDiaSpin_->value());

	if (combined.isEmpty()) return {};
	return {centerInWorkArea(combined)};
}

void ChristmasTree3dOverlay::commitToCanvas() {
	auto *h = host();
	if (!h->hasStructuredDoc()) return;

	QPainterPath treePath = buildTreePieces(
		heightSpin_->value(), baseWidthSpin_->value(),
		tiersSpin_->value(), trunkWidthSpin_->value(),
		trunkHeightSpin_->value(), materialThickSpin_->value(),
		starCheck_->isChecked(), starSizeSpin_->value(),
		ornamentCheck_->isChecked(), ornamentDiaSpin_->value());

	if (treePath.isEmpty()) return;

	// Centre in work area
	const QRectF wa = h->hostWorkAreaRect();
	const QRectF b = treePath.boundingRect();
	const QPointF delta(wa.center().x() - b.center().x(),
						wa.center().y() - b.center().y());

	laserapp::SvgDocument before = h->currentDocument();
	laserapp::SvgDocument after = h->makeGeneratorBaseDoc();
	auto layers = h->ensureGenLayers(after, 1, QStringLiteral("Christmas Tree 3D"));

	QVector<int> newIndices;

	// Single layer with both pieces
	{
		laserapp::SvgShape s;
		s.type = laserapp::SvgShapeType::Path;
		s.layerIndex = layers[0];
		s.path = treePath;
		s.translate = delta;
		s.style.stroke = after.layers[layers[0]].color;
		s.style.strokeWidth = 1.0;
		s.style.fillNone = true;
		s.outputEnabled = true;
		newIndices.push_back(after.shapes.size());
		after.shapes.push_back(std::move(s));
	}

	h->pushGeneratorCommand(QStringLiteral("Generate 3D Christmas Tree"), before, after, newIndices);
	h->showStatusMessage(QStringLiteral("3D Christmas tree created: %1 mm tall, %2 tiers")
		.arg(heightSpin_->value(), 0, 'f', 1)
		.arg(tiersSpin_->value()), 3000);
}
