// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "lampshade_overlay.h"
#include "mainwindow.h"
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QSpinBox>
#include <QFormLayout>
#include <QtMath>

LampshadeOverlay::LampshadeOverlay(GeneratorOverlayHost *host, QWidget *canvasContainer, QWidget *parent)
	: GeneratorOverlay(host, canvasContainer, parent) {}

void LampshadeOverlay::buildForm(QFormLayout *form) {
	topDiaSpin_ = new QDoubleSpinBox(this);
	topDiaSpin_->setRange(40.0, 200.0);
	topDiaSpin_->setDecimals(1);
	topDiaSpin_->setSuffix(QStringLiteral(" mm"));	topDiaSpin_->setToolTip(QStringLiteral("Diameter of the top opening"));	form->addRow(QStringLiteral("Top Ø:"), topDiaSpin_);

	botDiaSpin_ = new QDoubleSpinBox(this);
	botDiaSpin_->setRange(60.0, 300.0);
	botDiaSpin_->setDecimals(1);
	botDiaSpin_->setSuffix(QStringLiteral(" mm"));	botDiaSpin_->setToolTip(QStringLiteral("Diameter of the bottom opening"));	form->addRow(QStringLiteral("Bottom Ø:"), botDiaSpin_);

	heightSpin_ = new QDoubleSpinBox(this);
	heightSpin_->setRange(40.0, 250.0);
	heightSpin_->setDecimals(1);
	heightSpin_->setSuffix(QStringLiteral(" mm"));
	heightSpin_->setToolTip(QStringLiteral("Overall shade height"));
	form->addRow(QStringLiteral("Height:"), heightSpin_);

	panelCountSpin_ = new QSpinBox(this);
	panelCountSpin_->setRange(3, 12);
	panelCountSpin_->setToolTip(QStringLiteral("Number of panels around the shade"));
	form->addRow(QStringLiteral("Panels:"), panelCountSpin_);

	patternCombo_ = new QComboBox(this);
	patternCombo_->addItems({QStringLiteral("None"), QStringLiteral("Stars"),
							 QStringLiteral("Circles"), QStringLiteral("Lattice"),
							 QStringLiteral("Moroccan")});
	patternCombo_->setToolTip(QStringLiteral("Decorative pattern cut into panels"));
	form->addRow(QStringLiteral("Pattern:"), patternCombo_);

	connect(topDiaSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged), this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(botDiaSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged), this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(heightSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged), this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(panelCountSpin_, qOverload<int>(&QSpinBox::valueChanged), this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(patternCombo_, qOverload<int>(&QComboBox::currentIndexChanged), this, &GeneratorOverlay::schedulePreviewUpdate);
}

void LampshadeOverlay::loadSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	topDiaSpin_->setValue(s.value(kb + "topDiaMm", 80.0).toDouble());
	botDiaSpin_->setValue(s.value(kb + "botDiaMm", 120.0).toDouble());
	heightSpin_->setValue(s.value(kb + "heightMm", 100.0).toDouble());
	panelCountSpin_->setValue(std::clamp(s.value(kb + "panelCount", 6).toInt(), 3, 12));
	patternCombo_->setCurrentIndex(std::clamp(s.value(kb + "pattern", 0).toInt(), 0, 4));
}

void LampshadeOverlay::saveSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	s.setValue(kb + "topDiaMm", topDiaSpin_->value());
	s.setValue(kb + "botDiaMm", botDiaSpin_->value());
	s.setValue(kb + "heightMm", heightSpin_->value());
	s.setValue(kb + "panelCount", panelCountSpin_->value());
	s.setValue(kb + "pattern", patternCombo_->currentIndex());
}

// Each panel is a flattened trapezoid (unrolled cone frustum slice)
static QPainterPath makePanel(double topArc, double botArc, double h, int pattern) {
	QPainterPath p;
	// Trapezoid: top edge = topArc, bottom edge = botArc, height = h
	double halfTop = topArc / 2.0;
	double halfBot = botArc / 2.0;
	p.moveTo(-halfTop, -h / 2.0);
	p.lineTo(halfTop, -h / 2.0);
	p.lineTo(halfBot, h / 2.0);
	p.lineTo(-halfBot, h / 2.0);
	p.closeSubpath();

	// Tab slots on sides for assembly
	const double tabW = 4.0;
	const double tabH = h * 0.3;
	// Right side tab
	p.addRect(halfBot - 1.0, -tabH / 2.0, tabW, tabH);

	// Cutout patterns
	if (pattern == 1) { // Stars
		int nx = qMax(2, static_cast<int>(botArc / 20.0));
		int ny = qMax(2, static_cast<int>(h / 20.0));
		for (int ix = 0; ix < nx; ++ix) {
			for (int iy = 0; iy < ny; ++iy) {
				double cx = -halfBot * 0.7 + (ix + 0.5) * (halfBot * 1.4) / nx;
				double cy = -h * 0.35 + (iy + 0.5) * (h * 0.7) / ny;
				double r = qMin(botArc / nx, h / ny) * 0.3;
				QPainterPath star;
				for (int s = 0; s < 10; ++s) {
					double a = M_PI / 5.0 * s - M_PI / 2.0;
					double rr = (s % 2 == 0) ? r : r * 0.4;
					QPointF pt(cx + rr * qCos(a), cy + rr * qSin(a));
					if (s == 0) star.moveTo(pt);
					else star.lineTo(pt);
				}
				star.closeSubpath();
				p.addPath(star);
			}
		}
	} else if (pattern == 2) { // Circles
		int nx = qMax(2, static_cast<int>(botArc / 18.0));
		int ny = qMax(2, static_cast<int>(h / 18.0));
		double r = qMin(botArc / nx, h / ny) * 0.3;
		for (int ix = 0; ix < nx; ++ix) {
			for (int iy = 0; iy < ny; ++iy) {
				double cx = -halfBot * 0.7 + (ix + 0.5) * (halfBot * 1.4) / nx;
				double cy = -h * 0.35 + (iy + 0.5) * (h * 0.7) / ny;
				p.addEllipse(QPointF(cx, cy), r, r);
			}
		}
	} else if (pattern == 3) { // Lattice
		int n = qMax(3, static_cast<int>(botArc / 12.0));
		double margin = botArc * 0.15;
		for (int i = 0; i <= n; ++i) {
			double x = -halfBot * 0.7 + i * (halfBot * 1.4) / n;
			p.moveTo(x, -h * 0.35);
			p.lineTo(x, h * 0.35);
			double y = -h * 0.35 + i * (h * 0.7) / n;
			p.moveTo(-halfBot * 0.7, y);
			p.lineTo(halfBot * 0.7, y);
		}
	} else if (pattern == 4) { // Moroccan
		int nx = qMax(2, static_cast<int>(botArc / 22.0));
		int ny = qMax(2, static_cast<int>(h / 22.0));
		double cellW = (halfBot * 1.4) / nx;
		double cellH = (h * 0.7) / ny;
		double r = qMin(cellW, cellH) * 0.35;
		for (int ix = 0; ix < nx; ++ix) {
			for (int iy = 0; iy < ny; ++iy) {
				double cx = -halfBot * 0.7 + (ix + 0.5) * cellW;
				double cy = -h * 0.35 + (iy + 0.5) * cellH;
				// Pointed arch shape
				QPainterPath arch;
				arch.moveTo(cx - r, cy + r);
				arch.lineTo(cx - r, cy);
				arch.cubicTo(cx - r, cy - r * 1.2, cx, cy - r * 1.4, cx, cy - r * 1.4);
				arch.cubicTo(cx, cy - r * 1.4, cx + r, cy - r * 1.2, cx + r, cy);
				arch.lineTo(cx + r, cy + r);
				arch.closeSubpath();
				p.addPath(arch);
			}
		}
	}

	return p;
}

QVector<QPainterPath> LampshadeOverlay::generatePreviewPaths() {
	const double topDia = topDiaSpin_->value();
	const double botDia = botDiaSpin_->value();
	const double h = heightSpin_->value();
	const int nPanels = panelCountSpin_->value();
	const int pattern = patternCombo_->currentIndex();

	const double topArc = (M_PI * topDia) / nPanels;
	const double botArc = (M_PI * botDia) / nPanels;
	const double spacing = 4.0;

	QPainterPath combined;
	int cols = qMin(nPanels, 4);
	for (int i = 0; i < nPanels; ++i) {
		int col = i % cols;
		int row = i / cols;
		double cx = (col - (cols - 1) / 2.0) * (botArc + spacing);
		double cy = (row * (h + spacing));

		QPainterPath panel = makePanel(topArc, botArc, h, pattern);
		QTransform t;
		t.translate(cx, cy);
		combined.addPath(t.map(panel));
	}

	if (combined.isEmpty()) return {};
	return {centerInWorkArea(combined)};
}

void LampshadeOverlay::commitToCanvas() {
	auto *h = host();
	if (!h->hasStructuredDoc()) return;

	laserapp::SvgDocument before = h->currentDocument();
	laserapp::SvgDocument after = h->makeGeneratorBaseDoc();
	auto layers = h->ensureGenLayers(after, 1, QStringLiteral("Lampshade"));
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

	h->pushGeneratorCommand(QStringLiteral("Generate Lampshade"), before, after, newIndices);
	h->showStatusMessage(QStringLiteral("Lampshade: %1 panels, %2 pattern")
		.arg(panelCountSpin_->value())
		.arg(patternCombo_->currentText()), 3000);
}
