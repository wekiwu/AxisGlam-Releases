// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "math_tiles_overlay.h"
#include "mainwindow.h"
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QSpinBox>
#include <QFormLayout>
#include <QtMath>

MathTilesOverlay::MathTilesOverlay(GeneratorOverlayHost *host, QWidget *canvasContainer, QWidget *parent)
	: GeneratorOverlay(host, canvasContainer, parent) {}

void MathTilesOverlay::buildForm(QFormLayout *form) {
	tileSizeSpin_ = new QDoubleSpinBox(this);
	tileSizeSpin_->setRange(20.0, 80.0);
	tileSizeSpin_->setDecimals(1);
	tileSizeSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Tile size:"), tileSizeSpin_);

	typeCombo_ = new QComboBox(this);
	typeCombo_->addItems({QStringLiteral("Fraction Circles"),
						  QStringLiteral("Fraction Bars"),
						  QStringLiteral("Number Tiles (0-9)"),
						  QStringLiteral("Geometry Shapes"),
						  QStringLiteral("Operator Tiles")});
	form->addRow(QStringLiteral("Type:"), typeCombo_);

	countSpin_ = new QSpinBox(this);
	countSpin_->setRange(1, 3);
	form->addRow(QStringLiteral("Sets:"), countSpin_);

	connect(tileSizeSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged), this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(typeCombo_, qOverload<int>(&QComboBox::currentIndexChanged), this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(countSpin_, qOverload<int>(&QSpinBox::valueChanged), this, &GeneratorOverlay::schedulePreviewUpdate);
}

void MathTilesOverlay::loadSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	tileSizeSpin_->setValue(s.value(kb + "sizeMm", 40.0).toDouble());
	typeCombo_->setCurrentIndex(std::clamp(s.value(kb + "type", 0).toInt(), 0, 4));
	countSpin_->setValue(std::clamp(s.value(kb + "sets", 1).toInt(), 1, 3));
}

void MathTilesOverlay::saveSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	s.setValue(kb + "sizeMm", tileSizeSpin_->value());
	s.setValue(kb + "type", typeCombo_->currentIndex());
	s.setValue(kb + "sets", countSpin_->value());
}

static void addFractionCircles(QPainterPath &p, double r, double ox, double oy) {
	// Denominators: 1, 2, 3, 4, 6, 8
	int denoms[] = {1, 2, 3, 4, 6, 8};
	double spacing = r * 2.2;

	for (int d = 0; d < 6; ++d) {
		int denom = denoms[d];
		double cx = ox + (d % 3) * spacing;
		double cy = oy + (d / 3) * spacing;

		p.addEllipse(QPointF(cx, cy), r, r);

		// Division lines
		for (int i = 0; i < denom; ++i) {
			double a = 2.0 * M_PI * i / denom;
			p.moveTo(cx, cy);
			p.lineTo(cx + r * qCos(a), cy + r * qSin(a));
		}
	}
}

static void addFractionBars(QPainterPath &p, double w, double h, double ox, double oy) {
	// Bars: whole, halves, thirds, quarters, fifths, sixths
	int denoms[] = {1, 2, 3, 4, 5, 6};
	double spacing = h + 4.0;

	for (int d = 0; d < 6; ++d) {
		int denom = denoms[d];
		double cy = oy + d * spacing;
		double segW = w / denom;

		for (int i = 0; i < denom; ++i) {
			double sx = ox + i * segW;
			p.addRect(sx, cy, segW - 1.0, h);
		}
	}
}

static void addNumberTiles(QPainterPath &p, double sz, double ox, double oy) {
	// 0-9 tiles with engraved numbers represented as dot patterns
	for (int n = 0; n <= 9; ++n) {
		int col = n % 5;
		int row = n / 5;
		double cx = ox + col * (sz + 4.0);
		double cy = oy + row * (sz + 4.0);

		p.addRoundedRect(cx, cy, sz, sz, 3.0, 3.0);

		// Dot representation of number (like dice, extended)
		double dotR = sz * 0.06;
		double mid = sz / 2.0;
		double q = sz * 0.25;

		auto addDot = [&](double dx, double dy) {
			p.addEllipse(QPointF(cx + dx, cy + dy), dotR, dotR);
		};

		switch (n) {
		case 0: break; // Empty
		case 1: addDot(mid, mid); break;
		case 2: addDot(q, q); addDot(sz - q, sz - q); break;
		case 3: addDot(q, q); addDot(mid, mid); addDot(sz - q, sz - q); break;
		case 4: addDot(q, q); addDot(sz - q, q); addDot(q, sz - q); addDot(sz - q, sz - q); break;
		case 5: addDot(q, q); addDot(sz - q, q); addDot(mid, mid); addDot(q, sz - q); addDot(sz - q, sz - q); break;
		case 6: addDot(q, q); addDot(sz - q, q); addDot(q, mid); addDot(sz - q, mid); addDot(q, sz - q); addDot(sz - q, sz - q); break;
		case 7: addDot(q, q); addDot(sz - q, q); addDot(q, mid); addDot(mid, mid); addDot(sz - q, mid); addDot(q, sz - q); addDot(sz - q, sz - q); break;
		case 8: addDot(q, q); addDot(mid, q); addDot(sz - q, q); addDot(q, mid); addDot(sz - q, mid); addDot(q, sz - q); addDot(mid, sz - q); addDot(sz - q, sz - q); break;
		case 9: addDot(q, q); addDot(mid, q); addDot(sz - q, q); addDot(q, mid); addDot(mid, mid); addDot(sz - q, mid); addDot(q, sz - q); addDot(mid, sz - q); addDot(sz - q, sz - q); break;
		}
	}
}

static void addGeometryShapes(QPainterPath &p, double sz, double ox, double oy) {
	double spacing = sz + 5.0;
	double r = sz / 2.0;

	// Triangle
	QPainterPath tri;
	tri.moveTo(ox + r, oy);
	tri.lineTo(ox + sz, oy + sz);
	tri.lineTo(ox, oy + sz);
	tri.closeSubpath();
	p.addPath(tri);

	// Square
	p.addRect(ox + spacing, oy, sz, sz);

	// Pentagon
	QPainterPath pent;
	for (int i = 0; i < 5; ++i) {
		double a = 2.0 * M_PI * i / 5 - M_PI / 2.0;
		QPointF pt(ox + 2 * spacing + r + r * qCos(a), oy + r + r * qSin(a));
		if (i == 0) pent.moveTo(pt);
		else pent.lineTo(pt);
	}
	pent.closeSubpath();
	p.addPath(pent);

	// Hexagon
	QPainterPath hex;
	for (int i = 0; i < 6; ++i) {
		double a = 2.0 * M_PI * i / 6 - M_PI / 2.0;
		QPointF pt(ox + 3 * spacing + r + r * qCos(a), oy + r + r * qSin(a));
		if (i == 0) hex.moveTo(pt);
		else hex.lineTo(pt);
	}
	hex.closeSubpath();
	p.addPath(hex);

	// Circle
	p.addEllipse(QPointF(ox + r, oy + spacing + r), r, r);

	// Octagon
	QPainterPath oct;
	for (int i = 0; i < 8; ++i) {
		double a = 2.0 * M_PI * i / 8 - M_PI / 2.0;
		QPointF pt(ox + spacing + r + r * qCos(a), oy + spacing + r + r * qSin(a));
		if (i == 0) oct.moveTo(pt);
		else oct.lineTo(pt);
	}
	oct.closeSubpath();
	p.addPath(oct);
}

static void addOperatorTiles(QPainterPath &p, double sz, double ox, double oy) {
	// +, -, ×, ÷, = tiles with symbol cutouts
	double spacing = sz + 4.0;
	double lineW = sz * 0.08;
	double armLen = sz * 0.3;

	for (int i = 0; i < 5; ++i) {
		double cx = ox + i * spacing;
		p.addRoundedRect(cx, oy, sz, sz, 3.0, 3.0);

		double midX = cx + sz / 2.0;
		double midY = oy + sz / 2.0;

		switch (i) {
		case 0: // +
			p.addRect(midX - armLen, midY - lineW, armLen * 2, lineW * 2);
			p.addRect(midX - lineW, midY - armLen, lineW * 2, armLen * 2);
			break;
		case 1: // -
			p.addRect(midX - armLen, midY - lineW, armLen * 2, lineW * 2);
			break;
		case 2: // × (two diagonal bars as small rects)
		{
			QPainterPath bar;
			bar.addRect(-armLen, -lineW, armLen * 2, lineW * 2);
			QTransform t1, t2;
			t1.translate(midX, midY);
			t1.rotate(45);
			p.addPath(t1.map(bar));
			t2.translate(midX, midY);
			t2.rotate(-45);
			p.addPath(t2.map(bar));
			break;
		}
		case 3: // ÷
			p.addRect(midX - armLen, midY - lineW, armLen * 2, lineW * 2);
			p.addEllipse(QPointF(midX, midY - armLen * 0.7), lineW * 1.5, lineW * 1.5);
			p.addEllipse(QPointF(midX, midY + armLen * 0.7), lineW * 1.5, lineW * 1.5);
			break;
		case 4: // =
			p.addRect(midX - armLen, midY - lineW * 2.5, armLen * 2, lineW * 2);
			p.addRect(midX - armLen, midY + lineW * 0.5, armLen * 2, lineW * 2);
			break;
		}
	}
}

QVector<QPainterPath> MathTilesOverlay::generatePreviewPaths() {
	const double sz = tileSizeSpin_->value();
	const int type = typeCombo_->currentIndex();
	const int sets = countSpin_->value();

	QPainterPath combined;

	for (int s = 0; s < sets; ++s) {
		double setOffsetY = s * (sz * 6 + 20.0);

		switch (type) {
		case 0: addFractionCircles(combined, sz / 2.0, 0, setOffsetY); break;
		case 1: addFractionBars(combined, sz * 4, sz * 0.6, 0, setOffsetY); break;
		case 2: addNumberTiles(combined, sz, 0, setOffsetY); break;
		case 3: addGeometryShapes(combined, sz, 0, setOffsetY); break;
		case 4: addOperatorTiles(combined, sz, 0, setOffsetY); break;
		}
	}

	if (combined.isEmpty()) return {};
	return {centerInWorkArea(combined)};
}

void MathTilesOverlay::commitToCanvas() {
	auto *h = host();
	if (!h->hasStructuredDoc()) return;

	laserapp::SvgDocument before = h->currentDocument();
	laserapp::SvgDocument after = h->makeGeneratorBaseDoc();
	auto layers = h->ensureGenLayers(after, 1, QStringLiteral("MathTiles"));
	QVector<int> newIndices;

	auto paths = generatePreviewPaths();
	if (paths.isEmpty()) return;

	laserapp::SvgShape shape;
	shape.type = laserapp::SvgShapeType::Path;
	shape.layerIndex = layers[0];
	shape.path = paths[0];
	shape.style.stroke = after.layers[layers[0]].color;
	shape.style.fillNone = true;
	newIndices.push_back(after.shapes.size());
	after.shapes.push_back(std::move(shape));

	h->pushGeneratorCommand(QStringLiteral("Generate Math Tiles"), before, after, newIndices);
	h->showStatusMessage(QStringLiteral("Math tiles: %1, %2 set(s)")
		.arg(typeCombo_->currentText())
		.arg(countSpin_->value()), 3000);
}
