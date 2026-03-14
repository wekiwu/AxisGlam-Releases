// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "nesting_ornament_overlay.h"
#include "mainwindow.h"

#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QPainterPath>
#include <QPainterPathStroker>
#include <QSpinBox>
#include <QtMath>

NestingOrnamentOverlay::NestingOrnamentOverlay(GeneratorOverlayHost *host,
											   QWidget *canvasContainer,
											   QWidget *parent)
	: GeneratorOverlay(host, canvasContainer, parent) {}

// ---------- Form / Settings ----------

void NestingOrnamentOverlay::buildForm(QFormLayout *form) {
	shapeCombo_ = new QComboBox(this);
	shapeCombo_->addItem(QStringLiteral("Star"));
	shapeCombo_->addItem(QStringLiteral("Christmas Tree"));
	shapeCombo_->addItem(QStringLiteral("Snowflake"));
	shapeCombo_->addItem(QStringLiteral("Circle"));
	shapeCombo_->addItem(QStringLiteral("Heart"));
	form->addRow(QStringLiteral("Shape:"), shapeCombo_);

	outerSizeSpin_ = new QDoubleSpinBox(this);
	outerSizeSpin_->setRange(40.0, 200.0);
	outerSizeSpin_->setDecimals(1);
	outerSizeSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Outermost size:"), outerSizeSpin_);

	levelsSpin_ = new QSpinBox(this);
	levelsSpin_->setRange(2, 5);
	form->addRow(QStringLiteral("Nesting levels:"), levelsSpin_);

	decrementSpin_ = new QDoubleSpinBox(this);
	decrementSpin_->setRange(5.0, 20.0);
	decrementSpin_->setDecimals(1);
	decrementSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Size decrement:"), decrementSpin_);

	bridgeStyleCombo_ = new QComboBox(this);
	bridgeStyleCombo_->addItem(QStringLiteral("Connected"));
	bridgeStyleCombo_->addItem(QStringLiteral("Free"));
	form->addRow(QStringLiteral("Bridge style:"), bridgeStyleCombo_);

	hangingHoleSpin_ = new QDoubleSpinBox(this);
	hangingHoleSpin_->setRange(0.0, 8.0);
	hangingHoleSpin_->setDecimals(1);
	hangingHoleSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Hanging hole dia:"), hangingHoleSpin_);

	connect(shapeCombo_, qOverload<int>(&QComboBox::currentIndexChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(outerSizeSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(levelsSpin_, qOverload<int>(&QSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(decrementSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(bridgeStyleCombo_, qOverload<int>(&QComboBox::currentIndexChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(hangingHoleSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
}

void NestingOrnamentOverlay::loadSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	shapeCombo_->setCurrentIndex(std::clamp(s.value(kb + QStringLiteral("shape"), 0).toInt(), 0, 4));
	outerSizeSpin_->setValue(s.value(kb + QStringLiteral("outerSizeMm"), 100.0).toDouble());
	levelsSpin_->setValue(std::clamp(s.value(kb + QStringLiteral("levels"), 3).toInt(), 2, 5));
	decrementSpin_->setValue(s.value(kb + QStringLiteral("decrementMm"), 12.0).toDouble());
	bridgeStyleCombo_->setCurrentIndex(std::clamp(s.value(kb + QStringLiteral("bridgeStyle"), 1).toInt(), 0, 1));
	hangingHoleSpin_->setValue(s.value(kb + QStringLiteral("hangingHoleDiaMm"), 3.0).toDouble());
}

void NestingOrnamentOverlay::saveSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	s.setValue(kb + QStringLiteral("shape"), shapeCombo_->currentIndex());
	s.setValue(kb + QStringLiteral("outerSizeMm"), outerSizeSpin_->value());
	s.setValue(kb + QStringLiteral("levels"), levelsSpin_->value());
	s.setValue(kb + QStringLiteral("decrementMm"), decrementSpin_->value());
	s.setValue(kb + QStringLiteral("bridgeStyle"), bridgeStyleCombo_->currentIndex());
	s.setValue(kb + QStringLiteral("hangingHoleDiaMm"), hangingHoleSpin_->value());
}

// ---------- Shape geometry helpers ----------

/// 5-pointed star: 5 outer points at R, 5 inner points at R*0.4,
/// alternating at 36-degree intervals starting from the top.
static QPainterPath makeStarShape(double R)
{
	QPainterPath path;
	for (int i = 0; i < 10; ++i) {
		const double angleDeg = i * 36.0 - 90.0;
		const double angleRad = qDegreesToRadians(angleDeg);
		const double r = (i % 2 == 0) ? R : R * 0.4;
		const double x = r * qCos(angleRad);
		const double y = r * qSin(angleRad);
		if (i == 0)
			path.moveTo(x, y);
		else
			path.lineTo(x, y);
	}
	path.closeSubpath();
	return path;
}

/// Simple triangular Christmas tree (single triangle tier + small
/// rectangle trunk) centered at origin with total height 2*R.
static QPainterPath makeTreeShape(double R)
{
	QPainterPath path;
	// Triangle foliage: apex to base
	path.moveTo(0, -R);                     // apex
	path.lineTo(R * 0.7, R * 0.4);          // base right
	// Transition to trunk
	path.lineTo(R * 0.12, R * 0.4);         // trunk top-right
	path.lineTo(R * 0.12, R);               // trunk bottom-right
	path.lineTo(-R * 0.12, R);              // trunk bottom-left
	path.lineTo(-R * 0.12, R * 0.4);        // trunk top-left
	// Back to base left then close
	path.lineTo(-R * 0.7, R * 0.4);         // base left
	path.closeSubpath();
	return path;
}

/// 6-fold snowflake: 6 radial arms with short perpendicular barbs at
/// 2/3 length, converted to an outline with QPainterPathStroker.
static QPainterPath makeSnowflakeShape(double R)
{
	QPainterPath skeleton;
	const double barbLen = R * 0.2;
	const double barbPos = R * 2.0 / 3.0;
	const double perpDeg = 90.0;

	for (int i = 0; i < 6; ++i) {
		const double angleDeg = i * 60.0 - 90.0;
		const double angleRad = qDegreesToRadians(angleDeg);
		const double cs = qCos(angleRad);
		const double sn = qSin(angleRad);

		// Main arm from center to tip
		skeleton.moveTo(0, 0);
		skeleton.lineTo(R * cs, R * sn);

		// Perpendicular barbs at 2/3 of the arm length
		const double bx = barbPos * cs;
		const double by = barbPos * sn;
		const double perpRad = qDegreesToRadians(angleDeg + perpDeg);
		const double pcs = qCos(perpRad);
		const double psn = qSin(perpRad);

		skeleton.moveTo(bx + barbLen * pcs, by + barbLen * psn);
		skeleton.lineTo(bx - barbLen * pcs, by - barbLen * psn);
	}

	QPainterPathStroker stroker;
	stroker.setWidth(qBound(1.5, R * 0.08, 6.0));
	stroker.setCapStyle(Qt::RoundCap);
	stroker.setJoinStyle(Qt::RoundJoin);
	return stroker.createStroke(skeleton);
}

/// Simple concentric circle of radius R.
static QPainterPath makeCircleShape(double R)
{
	QPainterPath path;
	path.addEllipse(QPointF(0, 0), R, R);
	return path;
}

/// Heart shape built from two circular arcs meeting at a bottom point.
/// Uses cubic Bezier curves to approximate the two arcs smoothly.
static QPainterPath makeHeartShape(double R)
{
	QPainterPath path;
	// Bottom point
	path.moveTo(0, R * 0.9);

	// Right side rising to the right hump
	path.cubicTo(R * 0.1, R * 0.7,
				 R * 0.8, R * 0.2,
				 R * 0.8, -R * 0.15);

	// Right hump arcing over to center dip
	path.cubicTo(R * 0.8, -R * 0.7,
				 R * 0.4, -R * 0.9,
				 0, -R * 0.5);

	// Left hump arcing from center dip
	path.cubicTo(-R * 0.4, -R * 0.9,
				 -R * 0.8, -R * 0.7,
				 -R * 0.8, -R * 0.15);

	// Left side descending back to bottom point
	path.cubicTo(-R * 0.8, R * 0.2,
				 -R * 0.1, R * 0.7,
				 0, R * 0.9);

	return path;
}

/// Dispatch to the shape-specific builder.
static QPainterPath makeShape(int shapeType, double R)
{
	switch (shapeType) {
	case 0: return makeStarShape(R);
	case 1: return makeTreeShape(R);
	case 2: return makeSnowflakeShape(R);
	case 3: return makeCircleShape(R);
	case 4: return makeHeartShape(R);
	default: return makeCircleShape(R);
	}
}

/// Return a Y coordinate for the hanging hole that is safely inside
/// the shape body near the top.
static double hangingHoleY(int shapeType, double R)
{
	switch (shapeType) {
	case 0: return -R * 0.60;    // Star:      inside the top spike
	case 1: return -R * 0.65;    // Tree:      upper portion of triangle
	case 2: return -R * 0.45;    // Snowflake: upper arm area
	case 3: return -R * 0.85;    // Circle:    near top edge
	case 4: return -R * 0.25;    // Heart:     below the center dip
	}
	return -R * 0.5;
}

// ---------- Main build function ----------

/// Build the complete nesting ornament geometry centered around the origin.
/// Connected mode: concentric shapes with 1 mm bridges at top/bottom.
/// Free mode:      shapes laid side-by-side with 5 mm gaps.
static QPainterPath buildNestingOrnamentPaths(int shapeType, double outerSize,
											  int levels, double decrement,
											  int bridgeStyle, double holeDia)
{
	QPainterPath combined;
	const double holeR = holeDia / 2.0;
	const double minSize = 10.0;

	// Generate each nesting level
	QVector<QPainterPath> levelPaths;
	QVector<QRectF> levelBounds;

	for (int i = 0; i < levels; ++i) {
		const double levelSize = outerSize - i * decrement;
		if (levelSize < minSize)
			break;
		const double levelR = levelSize / 2.0;
		QPainterPath sp = makeShape(shapeType, levelR);
		levelBounds.push_back(sp.boundingRect());
		levelPaths.push_back(std::move(sp));
	}

	if (levelPaths.isEmpty())
		return combined;

	if (bridgeStyle == 0) {
		// ---- Connected mode: concentric with bridges ----
		for (int i = 0; i < levelPaths.size(); ++i)
			combined.addPath(levelPaths[i]);

		// 1 mm wide bridge rectangles between adjacent levels
		for (int i = 0; i < levelPaths.size() - 1; ++i) {
			const double topOuter = levelBounds[i].top();
			const double topInner = levelBounds[i + 1].top();
			const double botOuter = levelBounds[i].bottom();
			const double botInner = levelBounds[i + 1].bottom();

			// Top bridge
			if (topInner > topOuter)
				combined.addRect(-0.5, topOuter, 1.0, topInner - topOuter);

			// Bottom bridge
			if (botOuter > botInner)
				combined.addRect(-0.5, botInner, 1.0, botOuter - botInner);
		}

		// Single hanging hole at top of the outermost shape
		if (holeDia > 0.5) {
			const double outerR = outerSize / 2.0;
			const double hy = hangingHoleY(shapeType, outerR);
			combined.addEllipse(QPointF(0, hy), holeR, holeR);
		}
	} else {
		// ---- Free mode: side-by-side with 5 mm gaps ----
		double xOffset = 0;

		for (int i = 0; i < levelPaths.size(); ++i) {
			const QRectF &bounds = levelBounds[i];

			// Shift shape so its left edge sits at xOffset
			const double dx = xOffset - bounds.left();
			const QPainterPath translated = levelPaths[i].translated(dx, 0);
			combined.addPath(translated);

			// Hanging hole for this piece
			if (holeDia > 0.5) {
				const double levelR = (outerSize - i * decrement) / 2.0;
				const double holeCx = xOffset + bounds.width() / 2.0;
				const double holeCy = hangingHoleY(shapeType, levelR);
				combined.addEllipse(QPointF(holeCx, holeCy), holeR, holeR);
			}

			xOffset += bounds.width() + 5.0;
		}

		// Center the whole assembly at the origin
		const QRectF cb = combined.boundingRect();
		if (!cb.isEmpty())
			combined = combined.translated(-cb.center().x(), -cb.center().y());
	}

	return combined;
}

// ---------- Preview / Commit ----------

QVector<QPainterPath> NestingOrnamentOverlay::generatePreviewPaths() {
	const int shapeType = shapeCombo_->currentIndex();
	const double outerSize = outerSizeSpin_->value();
	const int levels = levelsSpin_->value();
	const double decrement = decrementSpin_->value();
	const int bridgeStyle = bridgeStyleCombo_->currentIndex();
	const double holeDia = hangingHoleSpin_->value();

	QPainterPath combined = buildNestingOrnamentPaths(
		shapeType, outerSize, levels, decrement, bridgeStyle, holeDia);

	if (combined.isEmpty()) return {};
	return {centerInWorkArea(combined)};
}

void NestingOrnamentOverlay::commitToCanvas() {
	auto *h = host();
	if (!h->hasStructuredDoc()) return;

	const int shapeType = shapeCombo_->currentIndex();
	const double outerSize = outerSizeSpin_->value();
	const int levels = levelsSpin_->value();
	const double decrement = decrementSpin_->value();
	const int bridgeStyle = bridgeStyleCombo_->currentIndex();
	const double holeDia = hangingHoleSpin_->value();

	QPainterPath ornamentPath = buildNestingOrnamentPaths(
		shapeType, outerSize, levels, decrement, bridgeStyle, holeDia);

	if (ornamentPath.isEmpty()) return;

	// Center in work area
	const QRectF wa = h->hostWorkAreaRect();
	const QRectF b = ornamentPath.boundingRect();
	const QPointF delta(wa.center().x() - b.center().x(),
						wa.center().y() - b.center().y());

	laserapp::SvgDocument before = h->currentDocument();
	laserapp::SvgDocument after = h->makeGeneratorBaseDoc();
	auto layers = h->ensureGenLayers(after, 1, QStringLiteral("Nesting Ornament"));

	QVector<int> newIndices;

	// Single layer with all ornament geometry
	{
		laserapp::SvgShape s;
		s.type = laserapp::SvgShapeType::Path;
		s.layerIndex = layers[0];
		s.path = ornamentPath;
		s.translate = delta;
		s.style.stroke = after.layers[layers[0]].color;
		s.style.strokeWidth = 1.0;
		s.style.fillNone = true;
		s.outputEnabled = true;
		newIndices.push_back(after.shapes.size());
		after.shapes.push_back(std::move(s));
	}

	h->pushGeneratorCommand(QStringLiteral("Generate Nesting Ornament"), before, after, newIndices);
	h->showStatusMessage(QStringLiteral("Nesting ornament created: %1 %2 mm, %3 levels, %4")
		.arg(shapeCombo_->currentText())
		.arg(outerSize, 0, 'f', 1)
		.arg(levels)
		.arg(bridgeStyle == 0 ? QStringLiteral("connected") : QStringLiteral("free")), 3000);
}
