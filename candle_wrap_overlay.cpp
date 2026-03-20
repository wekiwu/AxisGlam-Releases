// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "candle_wrap_overlay.h"
#include "mainwindow.h"
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QtMath>

CandleWrapOverlay::CandleWrapOverlay(GeneratorOverlayHost *host, QWidget *canvasContainer, QWidget *parent)
	: GeneratorOverlay(host, canvasContainer, parent) {}

void CandleWrapOverlay::buildForm(QFormLayout *form) {
	diaSpin_ = new QDoubleSpinBox(this);
	diaSpin_->setRange(40.0, 120.0);
	diaSpin_->setDecimals(1);
	diaSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Candle Ø:"), diaSpin_);

	heightSpin_ = new QDoubleSpinBox(this);
	heightSpin_->setRange(30.0, 200.0);
	heightSpin_->setDecimals(1);
	heightSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Wrap height:"), heightSpin_);

	patternCombo_ = new QComboBox(this);
	patternCombo_->addItems({QStringLiteral("Stars"), QStringLiteral("Snowflakes"),
							 QStringLiteral("Vines"), QStringLiteral("Lattice"),
							 QStringLiteral("Lace")});
	form->addRow(QStringLiteral("Pattern:"), patternCombo_);

	connect(diaSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged), this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(heightSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged), this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(patternCombo_, qOverload<int>(&QComboBox::currentIndexChanged), this, &GeneratorOverlay::schedulePreviewUpdate);
}

void CandleWrapOverlay::loadSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	diaSpin_->setValue(s.value(kb + "diaMm", 75.0).toDouble());
	heightSpin_->setValue(s.value(kb + "heightMm", 80.0).toDouble());
	patternCombo_->setCurrentIndex(std::clamp(s.value(kb + "pattern", 0).toInt(), 0, 4));
}

void CandleWrapOverlay::saveSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	s.setValue(kb + "diaMm", diaSpin_->value());
	s.setValue(kb + "heightMm", heightSpin_->value());
	s.setValue(kb + "pattern", patternCombo_->currentIndex());
}

QVector<QPainterPath> CandleWrapOverlay::generatePreviewPaths() {
	const double dia = diaSpin_->value();
	const double h = heightSpin_->value();
	const int pattern = patternCombo_->currentIndex();

	// Flat sheet: circumference x height — wraps around the candle
	const double w = M_PI * dia;
	const double hw = w / 2.0;
	const double hh = h / 2.0;

	QPainterPath combined;
	combined.addRect(-hw, -hh, w, h);

	// Fill with pattern cutouts
	int nx = qMax(3, static_cast<int>(w / 16.0));
	int ny = qMax(3, static_cast<int>(h / 16.0));
	double cellW = (w * 0.9) / nx;
	double cellH = (h * 0.85) / ny;
	double r = qMin(cellW, cellH) * 0.3;

	for (int ix = 0; ix < nx; ++ix) {
		for (int iy = 0; iy < ny; ++iy) {
			double cx = -hw * 0.9 + (ix + 0.5) * cellW;
			double cy = -hh * 0.85 + (iy + 0.5) * cellH;

			switch (pattern) {
			case 0: { // Stars
				QPainterPath star;
				for (int s = 0; s < 10; ++s) {
					double a = M_PI / 5.0 * s - M_PI / 2.0;
					double rr = (s % 2 == 0) ? r : r * 0.4;
					QPointF pt(cx + rr * qCos(a), cy + rr * qSin(a));
					if (s == 0) star.moveTo(pt);
					else star.lineTo(pt);
				}
				star.closeSubpath();
				combined.addPath(star);
				break;
			}
			case 1: { // Snowflakes (6 spokes)
				for (int s = 0; s < 6; ++s) {
					double a = M_PI / 3.0 * s;
					combined.moveTo(cx, cy);
					combined.lineTo(cx + r * qCos(a), cy + r * qSin(a));
					// Side branches
					double mx = cx + r * 0.5 * qCos(a);
					double my = cy + r * 0.5 * qSin(a);
					double br = r * 0.3;
					combined.moveTo(mx, my);
					combined.lineTo(mx + br * qCos(a + M_PI / 3.0), my + br * qSin(a + M_PI / 3.0));
					combined.moveTo(mx, my);
					combined.lineTo(mx + br * qCos(a - M_PI / 3.0), my + br * qSin(a - M_PI / 3.0));
				}
				break;
			}
			case 2: { // Vines (sinuous lines with leaves)
				if (iy == 0) {
					// Vertical vine
					QPainterPath vine;
					vine.moveTo(cx, -hh * 0.85);
					for (int seg = 0; seg < ny * 2; ++seg) {
						double vy = -hh * 0.85 + (seg + 1) * (h * 0.85) / (ny * 2);
						double vx = cx + r * 0.5 * qSin(seg * 1.5);
						vine.lineTo(vx, vy);
						// Leaf
						if (seg % 3 == 0) {
							double lx = vx + ((seg % 2 == 0) ? r * 0.6 : -r * 0.6);
							QPainterPath leaf;
							leaf.moveTo(vx, vy);
							leaf.cubicTo(lx, vy - r * 0.3, lx, vy + r * 0.3, vx, vy);
							combined.addPath(leaf);
						}
					}
					combined.addPath(vine);
				}
				break;
			}
			case 3: { // Lattice (diamonds)
				QPainterPath d;
				d.moveTo(cx, cy - r);
				d.lineTo(cx + r * 0.7, cy);
				d.lineTo(cx, cy + r);
				d.lineTo(cx - r * 0.7, cy);
				d.closeSubpath();
				combined.addPath(d);
				break;
			}
			case 4: { // Lace (scalloped circles)
				combined.addEllipse(QPointF(cx, cy), r, r);
				int nDots = 6;
				for (int d = 0; d < nDots; ++d) {
					double a = 2.0 * M_PI * d / nDots;
					combined.addEllipse(QPointF(cx + r * 1.1 * qCos(a), cy + r * 1.1 * qSin(a)),
										r * 0.25, r * 0.25);
				}
				break;
			}
			}
		}
	}

	if (combined.isEmpty()) return {};
	return {centerInWorkArea(combined)};
}

void CandleWrapOverlay::commitToCanvas() {
	auto *h = host();
	if (!h->hasStructuredDoc()) return;

	laserapp::SvgDocument before = h->currentDocument();
	laserapp::SvgDocument after = h->makeGeneratorBaseDoc();
	auto layers = h->ensureGenLayers(after, 1, QStringLiteral("CandleWrap"));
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

	h->pushGeneratorCommand(QStringLiteral("Generate Candle Wrap"), before, after, newIndices);
	h->showStatusMessage(QStringLiteral("Candle wrap: Ø%1mm, %2")
		.arg(diaSpin_->value(), 0, 'f', 1)
		.arg(patternCombo_->currentText()), 3000);
}
