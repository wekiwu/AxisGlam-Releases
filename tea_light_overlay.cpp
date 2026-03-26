// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "tea_light_overlay.h"
#include "mainwindow.h"
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QSpinBox>
#include <QFormLayout>
#include <QtMath>

TeaLightOverlay::TeaLightOverlay(GeneratorOverlayHost *host, QWidget *canvasContainer, QWidget *parent)
	: GeneratorOverlay(host, canvasContainer, parent) {}

void TeaLightOverlay::buildForm(QFormLayout *form) {
	diaSpin_ = new QDoubleSpinBox(this);
	diaSpin_->setRange(40.0, 120.0);
	diaSpin_->setDecimals(1);
	diaSpin_->setSuffix(QStringLiteral(" mm"));
	diaSpin_->setToolTip(QStringLiteral("Overall holder diameter"));
	form->addRow(QStringLiteral("Diameter:"), diaSpin_);

	heightSpin_ = new QDoubleSpinBox(this);
	heightSpin_->setRange(30.0, 100.0);
	heightSpin_->setDecimals(1);
	heightSpin_->setSuffix(QStringLiteral(" mm"));
	heightSpin_->setToolTip(QStringLiteral("Overall holder height"));
	form->addRow(QStringLiteral("Height:"), heightSpin_);

	sidesSpin_ = new QSpinBox(this);
	sidesSpin_->setRange(4, 12);
	sidesSpin_->setToolTip(QStringLiteral("Number of sides"));
	form->addRow(QStringLiteral("Sides:"), sidesSpin_);

	wallPatternCombo_ = new QComboBox(this);
	wallPatternCombo_->addItems({QStringLiteral("Hearts"), QStringLiteral("Stars"),
								 QStringLiteral("Swirl"), QStringLiteral("Geometric"),
								 QStringLiteral("Tree")});
	wallPatternCombo_->setToolTip(QStringLiteral("Decorative wall pattern"));
	form->addRow(QStringLiteral("Wall pattern:"), wallPatternCombo_);

	baseCombo_ = new QComboBox(this);
	baseCombo_->addItems({QStringLiteral("Solid"), QStringLiteral("Vented")});
	baseCombo_->setToolTip(QStringLiteral("Base style (solid or vented)"));
	form->addRow(QStringLiteral("Base:"), baseCombo_);

	connect(diaSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged), this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(heightSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged), this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(sidesSpin_, qOverload<int>(&QSpinBox::valueChanged), this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(wallPatternCombo_, qOverload<int>(&QComboBox::currentIndexChanged), this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(baseCombo_, qOverload<int>(&QComboBox::currentIndexChanged), this, &GeneratorOverlay::schedulePreviewUpdate);
}

void TeaLightOverlay::loadSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	diaSpin_->setValue(s.value(kb + "diaMm", 70.0).toDouble());
	heightSpin_->setValue(s.value(kb + "heightMm", 50.0).toDouble());
	sidesSpin_->setValue(std::clamp(s.value(kb + "sides", 6).toInt(), 4, 12));
	wallPatternCombo_->setCurrentIndex(std::clamp(s.value(kb + "wallPattern", 0).toInt(), 0, 4));
	baseCombo_->setCurrentIndex(std::clamp(s.value(kb + "base", 0).toInt(), 0, 1));
}

void TeaLightOverlay::saveSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	s.setValue(kb + "diaMm", diaSpin_->value());
	s.setValue(kb + "heightMm", heightSpin_->value());
	s.setValue(kb + "sides", sidesSpin_->value());
	s.setValue(kb + "wallPattern", wallPatternCombo_->currentIndex());
	s.setValue(kb + "base", baseCombo_->currentIndex());
}

static void addHeart(QPainterPath &p, double cx, double cy, double sz) {
	double r = sz / 2.0;
	QPainterPath h;
	h.moveTo(cx, cy + r * 0.8);
	h.cubicTo(cx - r, cy, cx - r, cy - r * 0.6, cx, cy - r * 0.2);
	h.cubicTo(cx + r, cy - r * 0.6, cx + r, cy, cx, cy + r * 0.8);
	p.addPath(h);
}

static void addStar5(QPainterPath &p, double cx, double cy, double r) {
	QPainterPath star;
	for (int i = 0; i < 10; ++i) {
		double a = M_PI / 5.0 * i - M_PI / 2.0;
		double rr = (i % 2 == 0) ? r : r * 0.4;
		QPointF pt(cx + rr * qCos(a), cy + rr * qSin(a));
		if (i == 0) star.moveTo(pt);
		else star.lineTo(pt);
	}
	star.closeSubpath();
	p.addPath(star);
}

static void addWallPattern(QPainterPath &wall, double w, double h, int pattern) {
	int nx = qMax(2, static_cast<int>(w / 16.0));
	int ny = qMax(2, static_cast<int>(h / 16.0));
	double cellW = (w * 0.8) / nx;
	double cellH = (h * 0.6) / ny;
	double r = qMin(cellW, cellH) * 0.35;

	for (int ix = 0; ix < nx; ++ix) {
		for (int iy = 0; iy < ny; ++iy) {
			double cx = -w * 0.4 + (ix + 0.5) * cellW;
			double cy = -h * 0.3 + (iy + 0.5) * cellH;
			switch (pattern) {
			case 0: addHeart(wall, cx, cy, r * 2.0); break;
			case 1: addStar5(wall, cx, cy, r); break;
			case 2: // Swirl
				wall.addEllipse(QPointF(cx, cy), r, r * 0.6);
				break;
			case 3: // Geometric diamond
			{
				QPainterPath d;
				d.moveTo(cx, cy - r);
				d.lineTo(cx + r * 0.7, cy);
				d.lineTo(cx, cy + r);
				d.lineTo(cx - r * 0.7, cy);
				d.closeSubpath();
				wall.addPath(d);
				break;
			}
			case 4: // Tree (triangle)
			{
				QPainterPath t;
				t.moveTo(cx, cy - r);
				t.lineTo(cx + r * 0.7, cy + r * 0.6);
				t.lineTo(cx - r * 0.7, cy + r * 0.6);
				t.closeSubpath();
				// Trunk
				t.addRect(cx - r * 0.15, cy + r * 0.6, r * 0.3, r * 0.3);
				wall.addPath(t);
				break;
			}
			}
		}
	}
}

QVector<QPainterPath> TeaLightOverlay::generatePreviewPaths() {
	const double dia = diaSpin_->value();
	const double h = heightSpin_->value();
	const int nSides = sidesSpin_->value();
	const int pattern = wallPatternCombo_->currentIndex();
	const int baseType = baseCombo_->currentIndex();

	const double circumf = M_PI * dia;
	const double sideW = circumf / nSides;
	const double spacing = 4.0;

	QPainterPath combined;

	// Wall panels laid flat
	int cols = qMin(nSides, 4);
	for (int i = 0; i < nSides; ++i) {
		int col = i % cols;
		int row = i / cols;
		double cx = (col - (cols - 1) / 2.0) * (sideW + spacing);
		double cy = row * (h + spacing);

		QPainterPath wall;
		wall.addRect(-sideW / 2.0, -h / 2.0, sideW, h);

		// Tab slots on right edge
		double tabH = h * 0.25;
		wall.addRect(sideW / 2.0 - 1.0, -tabH / 2.0, 4.0, tabH);

		addWallPattern(wall, sideW, h, pattern);

		QTransform t;
		t.translate(cx, cy);
		combined.addPath(t.map(wall));
	}

	// Base disc below wall panels
	int wallRows = (nSides + cols - 1) / cols;
	double baseY = wallRows * (h + spacing) + dia / 2.0 + spacing;
	double r = dia / 2.0;

	QPainterPath base;
	// Polygon base matching side count
	for (int i = 0; i < nSides; ++i) {
		double a = 2.0 * M_PI * i / nSides - M_PI / 2.0;
		QPointF pt(r * qCos(a), baseY + r * qSin(a));
		if (i == 0) base.moveTo(pt);
		else base.lineTo(pt);
	}
	base.closeSubpath();

	// Tea light circle cutout (standard: ~38mm)
	double teaR = 19.0;
	if (teaR < r - 3.0)
		base.addEllipse(QPointF(0, baseY), teaR, teaR);

	if (baseType == 1) { // Vented - add ventilation holes
		double ventR = 3.0;
		for (int i = 0; i < nSides; ++i) {
			double a = 2.0 * M_PI * i / nSides;
			double vr = (r + teaR) / 2.0;
			base.addEllipse(QPointF(vr * qCos(a), baseY + vr * qSin(a)), ventR, ventR);
		}
	}

	combined.addPath(base);

	if (combined.isEmpty()) return {};
	return {centerInWorkArea(combined)};
}

void TeaLightOverlay::commitToCanvas() {
	auto *h = host();
	if (!h->hasStructuredDoc()) return;

	laserapp::SvgDocument before = h->currentDocument();
	laserapp::SvgDocument after = h->makeGeneratorBaseDoc();
	auto layers = h->ensureGenLayers(after, 1, QStringLiteral("TeaLight"));
	QVector<int> newIndices;

	auto paths = generatePreviewPaths();
	if (paths.isEmpty()) return;

	laserapp::SvgShape s;
	s.type = laserapp::SvgShapeType::Path;
	s.layerIndex = layers[0];
	s.path = paths[0];
	s.style.stroke = after.layers[layers[0]].color;
	s.style.fillNone = true;
	newIndices.push_back(after.shapes.size());
	after.shapes.push_back(std::move(s));

	h->pushGeneratorCommand(QStringLiteral("Generate Tea Light Holder"), before, after, newIndices);
	h->showStatusMessage(QStringLiteral("Tea light: %1 sides, %2")
		.arg(sidesSpin_->value())
		.arg(wallPatternCombo_->currentText()), 3000);
}
