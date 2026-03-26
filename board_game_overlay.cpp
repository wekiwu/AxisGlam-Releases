// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "board_game_overlay.h"
#include "mainwindow.h"
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QSpinBox>
#include <QFormLayout>
#include <QtMath>

BoardGameOverlay::BoardGameOverlay(GeneratorOverlayHost *host, QWidget *canvasContainer, QWidget *parent)
	: GeneratorOverlay(host, canvasContainer, parent) {}

void BoardGameOverlay::buildForm(QFormLayout *form) {
	componentCombo_ = new QComboBox(this);
	componentCombo_->addItems({QStringLiteral("Hex Tiles"), QStringLiteral("Meeples"),
							   QStringLiteral("Tokens"), QStringLiteral("Spinner"),
							   QStringLiteral("Score Track")});
	componentCombo_->setToolTip(QStringLiteral("Game component type"));
	form->addRow(QStringLiteral("Component:"), componentCombo_);

	sizeSpin_ = new QDoubleSpinBox(this);
	sizeSpin_->setRange(15.0, 80.0);
	sizeSpin_->setDecimals(1);
	sizeSpin_->setSuffix(QStringLiteral(" mm"));
	sizeSpin_->setToolTip(QStringLiteral("Size of each piece"));
	form->addRow(QStringLiteral("Piece size:"), sizeSpin_);

	countSpin_ = new QSpinBox(this);
	countSpin_->setRange(4, 50);
	countSpin_->setToolTip(QStringLiteral("Number of pieces to generate"));
	form->addRow(QStringLiteral("Count:"), countSpin_);

	connect(componentCombo_, qOverload<int>(&QComboBox::currentIndexChanged), this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(sizeSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged), this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(countSpin_, qOverload<int>(&QSpinBox::valueChanged), this, &GeneratorOverlay::schedulePreviewUpdate);
}

void BoardGameOverlay::loadSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	componentCombo_->setCurrentIndex(std::clamp(s.value(kb + "component", 0).toInt(), 0, 4));
	sizeSpin_->setValue(s.value(kb + "sizeMm", 30.0).toDouble());
	countSpin_->setValue(std::clamp(s.value(kb + "count", 12).toInt(), 4, 50));
}

void BoardGameOverlay::saveSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	s.setValue(kb + "component", componentCombo_->currentIndex());
	s.setValue(kb + "sizeMm", sizeSpin_->value());
	s.setValue(kb + "count", countSpin_->value());
}

static QPainterPath makeHex(double cx, double cy, double r) {
	QPainterPath hex;
	for (int i = 0; i < 6; ++i) {
		double a = M_PI / 3.0 * i - M_PI / 6.0;
		QPointF pt(cx + r * qCos(a), cy + r * qSin(a));
		if (i == 0) hex.moveTo(pt);
		else hex.lineTo(pt);
	}
	hex.closeSubpath();
	return hex;
}

static QPainterPath makeMeeple(double cx, double cy, double sz) {
	double hw = sz / 2.0;
	double hh = sz * 0.6;
	QPainterPath m;
	// Head
	m.addEllipse(QPointF(cx, cy - hh * 0.6), hw * 0.35, hw * 0.35);
	// Body
	m.moveTo(cx - hw * 0.15, cy - hh * 0.3);
	// Arms
	m.lineTo(cx - hw, cy);
	m.lineTo(cx - hw * 0.8, cy + hh * 0.15);
	m.lineTo(cx - hw * 0.3, cy);
	// Legs
	m.lineTo(cx - hw * 0.5, cy + hh);
	m.lineTo(cx - hw * 0.15, cy + hh * 0.6);
	m.lineTo(cx + hw * 0.15, cy + hh * 0.6);
	m.lineTo(cx + hw * 0.5, cy + hh);
	m.lineTo(cx + hw * 0.3, cy);
	m.lineTo(cx + hw * 0.8, cy + hh * 0.15);
	m.lineTo(cx + hw, cy);
	m.lineTo(cx + hw * 0.15, cy - hh * 0.3);
	m.closeSubpath();
	return m;
}

static QPainterPath makeToken(double cx, double cy, double r) {
	QPainterPath tok;
	tok.addEllipse(QPointF(cx, cy), r, r);
	tok.addEllipse(QPointF(cx, cy), r * 0.6, r * 0.6);
	return tok;
}

static QPainterPath makeSpinner(double cx, double cy, double r, int sections) {
	QPainterPath sp;
	sp.addEllipse(QPointF(cx, cy), r, r);
	// Section dividers
	for (int i = 0; i < sections; ++i) {
		double a = 2.0 * M_PI * i / sections;
		sp.moveTo(cx, cy);
		sp.lineTo(cx + r * qCos(a), cy + r * qSin(a));
	}
	// Center pin hole
	sp.addEllipse(QPointF(cx, cy), 2.0, 2.0);

	// Arrow piece
	double arrowLen = r * 0.8;
	double arrowW = 3.0;
	double ay = cy + r + 8.0;
	QPainterPath arrow;
	arrow.moveTo(cx, ay - arrowLen / 2.0);
	arrow.lineTo(cx + arrowW, ay);
	arrow.lineTo(cx + arrowW / 2.0, ay);
	arrow.lineTo(cx + arrowW / 2.0, ay + arrowLen / 2.0);
	arrow.lineTo(cx - arrowW / 2.0, ay + arrowLen / 2.0);
	arrow.lineTo(cx - arrowW / 2.0, ay);
	arrow.lineTo(cx - arrowW, ay);
	arrow.closeSubpath();
	arrow.addEllipse(QPointF(cx, ay + arrowLen / 2.0 - 2.0), 1.5, 1.5);
	sp.addPath(arrow);

	return sp;
}

static QPainterPath makeScoreTrack(double cx, double cy, double cellSz, int cells) {
	QPainterPath track;
	// Rectangular track around perimeter
	int side = static_cast<int>(qCeil(qSqrt(cells)));
	int perimeter = side * 4 - 4;
	if (perimeter < cells) side++;

	double totalW = side * cellSz;
	double ox = cx - totalW / 2.0;
	double oy = cy - totalW / 2.0;

	int cellNum = 0;
	// Top row
	for (int i = 0; i < side && cellNum < cells; ++i, ++cellNum)
		track.addRect(ox + i * cellSz, oy, cellSz, cellSz);
	// Right column
	for (int i = 1; i < side && cellNum < cells; ++i, ++cellNum)
		track.addRect(ox + (side - 1) * cellSz, oy + i * cellSz, cellSz, cellSz);
	// Bottom row
	for (int i = side - 2; i >= 0 && cellNum < cells; --i, ++cellNum)
		track.addRect(ox + i * cellSz, oy + (side - 1) * cellSz, cellSz, cellSz);
	// Left column
	for (int i = side - 2; i >= 1 && cellNum < cells; --i, ++cellNum)
		track.addRect(ox, oy + i * cellSz, cellSz, cellSz);

	return track;
}

QVector<QPainterPath> BoardGameOverlay::generatePreviewPaths() {
	const int component = componentCombo_->currentIndex();
	const double sz = sizeSpin_->value();
	const int count = countSpin_->value();
	const double spacing = 3.0;

	QPainterPath combined;

	switch (component) {
	case 0: { // Hex tiles
		double r = sz / 2.0;
		double hexW = r * qSqrt(3.0);
		int cols = qMax(1, static_cast<int>(qSqrt(count)));
		for (int i = 0; i < count; ++i) {
			int col = i % cols;
			int row = i / cols;
			double cx = col * (hexW + spacing) + (row % 2 == 1 ? (hexW + spacing) / 2.0 : 0);
			double cy = row * (r * 1.5 + spacing);
			combined.addPath(makeHex(cx, cy, r));
		}
		break;
	}
	case 1: { // Meeples
		int cols = qMin(count, 8);
		for (int i = 0; i < count; ++i) {
			int col = i % cols;
			int row = i / cols;
			combined.addPath(makeMeeple(col * (sz + spacing), row * (sz * 1.2 + spacing), sz));
		}
		break;
	}
	case 2: { // Tokens
		double r = sz / 2.0;
		int cols = qMin(count, 8);
		for (int i = 0; i < count; ++i) {
			int col = i % cols;
			int row = i / cols;
			combined.addPath(makeToken(col * (sz + spacing), row * (sz + spacing), r));
		}
		break;
	}
	case 3: { // Spinner
		combined.addPath(makeSpinner(0, 0, sz, qMax(3, count)));
		break;
	}
	case 4: { // Score track
		combined.addPath(makeScoreTrack(0, 0, sz * 0.5, count));
		break;
	}
	}

	if (combined.isEmpty()) return {};
	return {centerInWorkArea(combined)};
}

void BoardGameOverlay::commitToCanvas() {
	auto *h = host();
	if (!h->hasStructuredDoc()) return;

	laserapp::SvgDocument before = h->currentDocument();
	laserapp::SvgDocument after = h->makeGeneratorBaseDoc();
	auto layers = h->ensureGenLayers(after, 1, QStringLiteral("BoardGame"));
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

	h->pushGeneratorCommand(QStringLiteral("Generate Board Game Kit"), before, after, newIndices);
	h->showStatusMessage(QStringLiteral("Board game: %1 × %2")
		.arg(componentCombo_->currentText())
		.arg(countSpin_->value()), 3000);
}
