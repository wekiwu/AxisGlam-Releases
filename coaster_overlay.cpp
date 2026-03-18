// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "coaster_overlay.h"
#include "mainwindow.h"
#include "main_helpers.h"

#include <QComboBox>
#include <QCheckBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QtMath>

CoasterOverlay::CoasterOverlay(GeneratorOverlayHost *host,
								QWidget *canvasContainer,
								QWidget *parent)
	: GeneratorOverlay(host, canvasContainer, parent) {}

void CoasterOverlay::buildForm(QFormLayout *form) {
	diameterSpin_ = new QDoubleSpinBox(this);
	diameterSpin_->setRange(50.0, 200.0);
	diameterSpin_->setDecimals(1);
	diameterSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Diameter:"), diameterSpin_);

	shapeCombo_ = new QComboBox(this);
	shapeCombo_->addItem(QStringLiteral("Round"));
	shapeCombo_->addItem(QStringLiteral("Square"));
	shapeCombo_->addItem(QStringLiteral("Hexagon"));
	shapeCombo_->addItem(QStringLiteral("Octagon"));
	form->addRow(QStringLiteral("Shape:"), shapeCombo_);

	borderWidthSpin_ = new QDoubleSpinBox(this);
	borderWidthSpin_->setRange(0.0, 20.0);
	borderWidthSpin_->setDecimals(1);
	borderWidthSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Border width:"), borderWidthSpin_);

	patternCombo_ = new QComboBox(this);
	patternCombo_->addItem(QStringLiteral("None"));
	patternCombo_->addItem(QStringLiteral("Concentric"));
	patternCombo_->addItem(QStringLiteral("Radial"));
	patternCombo_->addItem(QStringLiteral("Grid"));
	form->addRow(QStringLiteral("Pattern:"), patternCombo_);

	corkHoleCheck_ = new QCheckBox(QStringLiteral("Add cork hole"), this);
	form->addRow(QString(), corkHoleCheck_);

	corkHoleDiaSpin_ = new QDoubleSpinBox(this);
	corkHoleDiaSpin_->setRange(3.0, 20.0);
	corkHoleDiaSpin_->setDecimals(1);
	corkHoleDiaSpin_->setSuffix(QStringLiteral(" mm"));
	corkHoleDiaSpin_->setEnabled(false);
	form->addRow(QStringLiteral("Cork hole dia:"), corkHoleDiaSpin_);

	connect(diameterSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(shapeCombo_, qOverload<int>(&QComboBox::currentIndexChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(borderWidthSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(patternCombo_, qOverload<int>(&QComboBox::currentIndexChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(corkHoleCheck_, &QCheckBox::toggled,
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(corkHoleDiaSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);

	connect(corkHoleCheck_, &QCheckBox::toggled,
			corkHoleDiaSpin_, &QWidget::setEnabled);
}

void CoasterOverlay::loadSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	diameterSpin_->setValue(s.value(kb + QStringLiteral("diameterMm"), 90.0).toDouble());
	shapeCombo_->setCurrentIndex(std::clamp(s.value(kb + QStringLiteral("shape"), 0).toInt(), 0, 3));
	borderWidthSpin_->setValue(s.value(kb + QStringLiteral("borderWidthMm"), 5.0).toDouble());
	patternCombo_->setCurrentIndex(std::clamp(s.value(kb + QStringLiteral("pattern"), 0).toInt(), 0, 3));
	corkHoleCheck_->setChecked(s.value(kb + QStringLiteral("corkHole"), false).toBool());
	corkHoleDiaSpin_->setValue(s.value(kb + QStringLiteral("corkHoleDiaMm"), 6.0).toDouble());
}

void CoasterOverlay::saveSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	s.setValue(kb + QStringLiteral("diameterMm"), diameterSpin_->value());
	s.setValue(kb + QStringLiteral("shape"), shapeCombo_->currentIndex());
	s.setValue(kb + QStringLiteral("borderWidthMm"), borderWidthSpin_->value());
	s.setValue(kb + QStringLiteral("pattern"), patternCombo_->currentIndex());
	s.setValue(kb + QStringLiteral("corkHole"), corkHoleCheck_->isChecked());
	s.setValue(kb + QStringLiteral("corkHoleDiaMm"), corkHoleDiaSpin_->value());
}

// Helper: build a regular polygon path centered at origin with given radius and vertex count
static QPainterPath makeRegularPolygon(double radius, int sides) {
	QPainterPath poly;
	for (int i = 0; i < sides; ++i) {
		const double angle = 2.0 * M_PI * i / sides - M_PI / 2.0;
		const QPointF pt(radius * qCos(angle), radius * qSin(angle));
		if (i == 0)
			poly.moveTo(pt);
		else
			poly.lineTo(pt);
	}
	poly.closeSubpath();
	return poly;
}

// Helper: build a shape path centered at origin with the given radius
static QPainterPath makeShapePath(int shapeIndex, double radius) {
	QPainterPath path;
	switch (shapeIndex) {
	case 0: // Round
		path.addEllipse(QPointF(0, 0), radius, radius);
		break;
	case 1: { // Square with small rounding (2 mm corner radius)
		const double side = radius * 2.0;
		const double cornerR = qMin(2.0, radius * 0.2);
		path.addRoundedRect(-radius, -radius, side, side, cornerR, cornerR);
		break;
	}
	case 2: // Hexagon
		path = makeRegularPolygon(radius, 6);
		break;
	case 3: // Octagon
		path = makeRegularPolygon(radius, 8);
		break;
	default:
		path.addEllipse(QPointF(0, 0), radius, radius);
		break;
	}
	return path;
}

QVector<QPainterPath> CoasterOverlay::generatePreviewPaths() {
	const double diameter = diameterSpin_->value();
	const double radius = diameter / 2.0;
	const int shapeIdx = shapeCombo_->currentIndex();
	const double borderW = borderWidthSpin_->value();
	const int patternIdx = patternCombo_->currentIndex();
	const bool addCork = corkHoleCheck_->isChecked();
	const double corkR = corkHoleDiaSpin_->value() / 2.0;

	// Outer shape
	QPainterPath outer = makeShapePath(shapeIdx, radius);

	QPainterPath combined = outer;

	// Inner shape (if border > 0)
	const double innerRadius = radius - borderW;
	QPainterPath inner;
	if (borderW > 0.0 && innerRadius > 0.0) {
		inner = makeShapePath(shapeIdx, innerRadius);
	}

	// Pattern fills the inner area
	if (patternIdx > 0 && innerRadius > 0.0) {
		QPainterPath patternPath;
		switch (patternIdx) {
		case 1: { // Concentric
			const int rings = qBound(3, static_cast<int>(innerRadius / (innerRadius / 5.0)), 5);
			const double spacing = innerRadius / rings;
			for (int i = 1; i < rings; ++i) {
				const double r = innerRadius - spacing * i;
				if (r > 1.0)
					patternPath.addPath(makeShapePath(shapeIdx, r));
			}
			break;
		}
		case 2: { // Radial - 12 lines from center to edge
			for (int i = 0; i < 12; ++i) {
				const double angle = 2.0 * M_PI * i / 12.0;
				patternPath.moveTo(0, 0);
				patternPath.lineTo(innerRadius * qCos(angle), innerRadius * qSin(angle));
			}
			// Clip to inner shape
			if (!inner.isEmpty())
				patternPath = main_helpers::safeClipOpenPaths(patternPath, inner);
			break;
		}
		case 3: { // Grid
			const double spacing = qMax(5.0, innerRadius / 4.0);
			QPainterPath gridLines;
			for (double y = -innerRadius; y <= innerRadius; y += spacing) {
				gridLines.moveTo(-innerRadius, y);
				gridLines.lineTo(innerRadius, y);
			}
			for (double x = -innerRadius; x <= innerRadius; x += spacing) {
				gridLines.moveTo(x, -innerRadius);
				gridLines.lineTo(x, innerRadius);
			}
			if (!inner.isEmpty())
				patternPath = main_helpers::safeClipOpenPaths(gridLines, inner);
			else
				patternPath = gridLines;
			break;
		}
		}

		if (!patternPath.isEmpty())
			combined.addPath(patternPath);
	}

	// Cork hole
	if (addCork && corkR > 0.5) {
		QPainterPath corkPath;
		corkPath.addEllipse(QPointF(0, 0), corkR, corkR);
		combined.addPath(corkPath);
	}

	if (combined.isEmpty()) return {};
	return {centerInWorkArea(combined)};
}

void CoasterOverlay::commitToCanvas() {
	auto *h = host();
	if (!h->hasStructuredDoc()) return;

	const double diameter = diameterSpin_->value();
	const double radius = diameter / 2.0;
	const int shapeIdx = shapeCombo_->currentIndex();
	const double borderW = borderWidthSpin_->value();
	const int patternIdx = patternCombo_->currentIndex();
	const bool addCork = corkHoleCheck_->isChecked();
	const double corkR = corkHoleDiaSpin_->value() / 2.0;

	// Build cut path: outer outline + cork hole
	QPainterPath cutPath = makeShapePath(shapeIdx, radius);
	if (addCork && corkR > 0.5) {
		QPainterPath corkPath;
		corkPath.addEllipse(QPointF(0, 0), corkR, corkR);
		cutPath.addPath(corkPath);
	}

	// Build engrave path: pattern inside border
	QPainterPath engravePath;
	const double innerRadius = radius - borderW;
	QPainterPath inner;
	if (borderW > 0.0 && innerRadius > 0.0)
		inner = makeShapePath(shapeIdx, innerRadius);

	if (patternIdx > 0 && innerRadius > 0.0) {
		switch (patternIdx) {
		case 1: { // Concentric
			const int rings = qBound(3, static_cast<int>(innerRadius / (innerRadius / 5.0)), 5);
			const double spacing = innerRadius / rings;
			for (int i = 1; i < rings; ++i) {
				const double r = innerRadius - spacing * i;
				if (r > 1.0)
					engravePath.addPath(makeShapePath(shapeIdx, r));
			}
			break;
		}
		case 2: { // Radial
			for (int i = 0; i < 12; ++i) {
				const double angle = 2.0 * M_PI * i / 12.0;
				engravePath.moveTo(0, 0);
				engravePath.lineTo(innerRadius * qCos(angle), innerRadius * qSin(angle));
			}
			if (!inner.isEmpty())
				engravePath = main_helpers::safeClipOpenPaths(engravePath, inner);
			break;
		}
		case 3: { // Grid
			const double spacing = qMax(5.0, innerRadius / 4.0);
			QPainterPath gridLines;
			for (double y = -innerRadius; y <= innerRadius; y += spacing) {
				gridLines.moveTo(-innerRadius, y);
				gridLines.lineTo(innerRadius, y);
			}
			for (double x = -innerRadius; x <= innerRadius; x += spacing) {
				gridLines.moveTo(x, -innerRadius);
				gridLines.lineTo(x, innerRadius);
			}
			if (!inner.isEmpty())
				engravePath = main_helpers::safeClipOpenPaths(gridLines, inner);
			else
				engravePath = gridLines;
			break;
		}
		}
	}

	// Also add the inner border outline to engrave if border > 0
	if (borderW > 0.0 && !inner.isEmpty())
		engravePath.addPath(inner);

	laserapp::SvgDocument before = h->currentDocument();
	laserapp::SvgDocument after = h->makeGeneratorBaseDoc();
	auto layers = h->ensureGenLayers(after, 2, QStringLiteral("Coaster"));
	const QRectF wa = h->hostWorkAreaRect();
	QPointF delta(wa.center());
	QVector<int> newIndices;

	// Layer 0 = cut (outer outline + cork hole)
	{
		laserapp::SvgShape s;
		s.type = laserapp::SvgShapeType::Path;
		s.layerIndex = layers[0];
		s.path = cutPath;
		s.translate = delta;
		s.style.stroke = after.layers[layers[0]].color;
		s.style.fillNone = true;
		newIndices.push_back(after.shapes.size());
		after.shapes.push_back(std::move(s));
	}

	// Layer 1 = engrave (pattern)
	if (!engravePath.isEmpty()) {
		laserapp::SvgShape s;
		s.type = laserapp::SvgShapeType::Path;
		s.layerIndex = layers[1];
		s.path = engravePath;
		s.translate = delta;
		s.style.stroke = after.layers[layers[1]].color;
		s.style.fillNone = true;
		newIndices.push_back(after.shapes.size());
		after.shapes.push_back(std::move(s));
	}

	h->pushGeneratorCommand(QStringLiteral("Generate Coaster"), before, after, newIndices);
	h->showStatusMessage(QStringLiteral("Coaster created: %1 %2 mm, %3 pattern")
		.arg(shapeCombo_->currentText())
		.arg(diameter, 0, 'f', 1)
		.arg(patternCombo_->currentText()), 3000);
}
