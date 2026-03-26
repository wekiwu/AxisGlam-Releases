// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "puzzle_overlay.h"
#include "mainwindow.h"

#include <QDoubleSpinBox>
#include <QSpinBox>
#include <QFormLayout>
#include <QLabel>

PuzzleOverlay::PuzzleOverlay(GeneratorOverlayHost *host,
							  QWidget *canvasContainer,
							  QWidget *parent)
	: GeneratorOverlay(host, canvasContainer, parent) {}

void PuzzleOverlay::buildForm(QFormLayout *form) {
	widthSpin_ = new QDoubleSpinBox(this);
	widthSpin_->setRange(10.0, 2000.0);
	widthSpin_->setDecimals(1);
	widthSpin_->setSuffix(QStringLiteral(" mm"));
	widthSpin_->setToolTip(QStringLiteral("Overall puzzle width"));
	form->addRow(QStringLiteral("Total width:"), widthSpin_);

	heightSpin_ = new QDoubleSpinBox(this);
	heightSpin_->setRange(10.0, 2000.0);
	heightSpin_->setDecimals(1);
	heightSpin_->setSuffix(QStringLiteral(" mm"));
	heightSpin_->setToolTip(QStringLiteral("Overall puzzle height"));
	form->addRow(QStringLiteral("Total height:"), heightSpin_);

	colsSpin_ = new QSpinBox(this);
	colsSpin_->setRange(2, 50);
	colsSpin_->setToolTip(QStringLiteral("Number of grid columns"));
	form->addRow(QStringLiteral("Columns:"), colsSpin_);

	rowsSpin_ = new QSpinBox(this);
	rowsSpin_->setRange(2, 50);
	rowsSpin_->setToolTip(QStringLiteral("Number of grid rows"));
	form->addRow(QStringLiteral("Rows:"), rowsSpin_);

	tabSizeSpin_ = new QDoubleSpinBox(this);
	tabSizeSpin_->setRange(1.0, 50.0);
	tabSizeSpin_->setDecimals(1);
	tabSizeSpin_->setSuffix(QStringLiteral(" mm"));
	tabSizeSpin_->setToolTip(QStringLiteral("How far the puzzle tabs stick out"));
	form->addRow(QStringLiteral("Tab size:"), tabSizeSpin_);

	tabNeckSpin_ = new QDoubleSpinBox(this);
	tabNeckSpin_->setRange(1.0, 30.0);
	tabNeckSpin_->setDecimals(1);
	tabNeckSpin_->setSuffix(QStringLiteral(" mm"));
	tabNeckSpin_->setToolTip(QStringLiteral("Width of the tab neck"));
	form->addRow(QStringLiteral("Tab neck:"), tabNeckSpin_);

	seedSpin_ = new QSpinBox(this);
	seedSpin_->setRange(0, 99999);
	seedSpin_->setToolTip(QStringLiteral("Random seed for tab directions"));
	form->addRow(QStringLiteral("Pattern seed:"), seedSpin_);

	piecesLabel_ = new QLabel(this);
	piecesLabel_->setStyleSheet(QStringLiteral("color: rgba(255,255,255,0.7); font-size: 10px;"));
	form->addRow(QStringLiteral("Result:"), piecesLabel_);

	connect(widthSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(heightSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(colsSpin_, qOverload<int>(&QSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(rowsSpin_, qOverload<int>(&QSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(tabSizeSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(tabNeckSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(seedSpin_, qOverload<int>(&QSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);

	// Also update the pieces label when params change
	connect(colsSpin_, qOverload<int>(&QSpinBox::valueChanged),
			this, &PuzzleOverlay::updatePiecesLabel);
	connect(rowsSpin_, qOverload<int>(&QSpinBox::valueChanged),
			this, &PuzzleOverlay::updatePiecesLabel);
	connect(widthSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &PuzzleOverlay::updatePiecesLabel);
	connect(heightSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &PuzzleOverlay::updatePiecesLabel);
}

void PuzzleOverlay::loadSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	widthSpin_->setValue(s.value(kb + QStringLiteral("widthMm"), 150.0).toDouble());
	heightSpin_->setValue(s.value(kb + QStringLiteral("heightMm"), 100.0).toDouble());
	colsSpin_->setValue(std::clamp(s.value(kb + QStringLiteral("cols"), 5).toInt(), 2, 50));
	rowsSpin_->setValue(std::clamp(s.value(kb + QStringLiteral("rows"), 4).toInt(), 2, 50));
	tabSizeSpin_->setValue(s.value(kb + QStringLiteral("tabSizeMm"), 5.0).toDouble());
	tabNeckSpin_->setValue(s.value(kb + QStringLiteral("tabNeckMm"), 4.0).toDouble());
	seedSpin_->setValue(std::clamp(s.value(kb + QStringLiteral("seed"), 12345).toInt(), 0, 99999));
	updatePiecesLabel();
}

void PuzzleOverlay::saveSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	s.setValue(kb + QStringLiteral("widthMm"), widthSpin_->value());
	s.setValue(kb + QStringLiteral("heightMm"), heightSpin_->value());
	s.setValue(kb + QStringLiteral("cols"), colsSpin_->value());
	s.setValue(kb + QStringLiteral("rows"), rowsSpin_->value());
	s.setValue(kb + QStringLiteral("tabSizeMm"), tabSizeSpin_->value());
	s.setValue(kb + QStringLiteral("tabNeckMm"), tabNeckSpin_->value());
	s.setValue(kb + QStringLiteral("seed"), seedSpin_->value());
}

void PuzzleOverlay::updatePiecesLabel() {
	if (!piecesLabel_ || !colsSpin_ || !rowsSpin_ || !widthSpin_ || !heightSpin_) return;
	const int total = colsSpin_->value() * rowsSpin_->value();
	const double pieceW = widthSpin_->value() / colsSpin_->value();
	const double pieceH = heightSpin_->value() / rowsSpin_->value();
	piecesLabel_->setText(QStringLiteral("%1 pieces (%2 x %3 mm)")
		.arg(total)
		.arg(pieceW, 0, 'f', 1)
		.arg(pieceH, 0, 'f', 1));
}

QVector<QPainterPath> PuzzleOverlay::generatePreviewPaths() {
	const double pieceW = widthSpin_->value() / colsSpin_->value();
	const double pieceH = heightSpin_->value() / rowsSpin_->value();

	QPainterPath pp = MainWindow::makePuzzleGrid(
		colsSpin_->value(), rowsSpin_->value(),
		pieceW, pieceH,
		tabSizeSpin_->value(), tabNeckSpin_->value(),
		seedSpin_->value());

	if (pp.isEmpty()) return {};
	return {centerInWorkArea(pp)};
}

void PuzzleOverlay::commitToCanvas() {
	auto *h = host();
	if (!h->hasStructuredDoc()) return;

	const double pieceW = widthSpin_->value() / colsSpin_->value();
	const double pieceH = heightSpin_->value() / rowsSpin_->value();

	laserapp::SvgDocument before = h->currentDocument();
	laserapp::SvgDocument after = h->makeGeneratorBaseDoc();
	const QVector<int> layers = h->ensureGenLayers(after, 1, QStringLiteral("Puzzle"));
	const int layerIdx = layers.isEmpty() ? 0 : layers[0];
	const QColor c = after.layers[layerIdx].color;

	QPainterPath pp = MainWindow::makePuzzleGrid(
		colsSpin_->value(), rowsSpin_->value(),
		pieceW, pieceH,
		tabSizeSpin_->value(), tabNeckSpin_->value(),
		seedSpin_->value());

	const QRectF wa = h->hostWorkAreaRect();
	const QRectF b = pp.boundingRect();
	const QPointF delta(wa.center().x() - b.center().x(), wa.center().y() - b.center().y());

	laserapp::SvgShape shape;
	shape.type = laserapp::SvgShapeType::Path;
	shape.path = pp;
	shape.translate = delta;
	shape.layerIndex = layerIdx;
	shape.style.stroke = c;
	shape.style.strokeWidth = 1.0;
	shape.style.fillNone = true;
	shape.outputEnabled = true;

	QVector<int> newIndices;
	newIndices.push_back(after.shapes.size());
	after.shapes.push_back(std::move(shape));

	h->pushGeneratorCommand(QStringLiteral("Generate Puzzle"), before, after, newIndices);
	h->showStatusMessage(QStringLiteral("Puzzle created: %1 pieces (%2x%3)")
		.arg(colsSpin_->value() * rowsSpin_->value())
		.arg(colsSpin_->value())
		.arg(rowsSpin_->value()), 3000);
}
