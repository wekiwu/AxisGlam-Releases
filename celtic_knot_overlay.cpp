// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "celtic_knot_overlay.h"
#include "mainwindow.h"

#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QSpinBox>

#include <cmath>

CelticKnotOverlay::CelticKnotOverlay(GeneratorOverlayHost *host,
									   QWidget *canvasContainer,
									   QWidget *parent)
	: GeneratorOverlay(host, canvasContainer, parent) {}

void CelticKnotOverlay::buildForm(QFormLayout *form) {
	gridSizeSpin_ = new QSpinBox(this);
	gridSizeSpin_->setRange(2, 12);
	gridSizeSpin_->setToolTip(QStringLiteral("Number of crossings per side"));
	form->addRow(QStringLiteral("Grid size:"), gridSizeSpin_);

	knotTypeCombo_ = new QComboBox(this);
	knotTypeCombo_->addItems({QStringLiteral("Basic"),
							   QStringLiteral("Ring"),
							   QStringLiteral("Cross")});
	form->addRow(QStringLiteral("Knot type:"), knotTypeCombo_);

	strandWidthSpin_ = new QDoubleSpinBox(this);
	strandWidthSpin_->setRange(0.5, 10.0);
	strandWidthSpin_->setDecimals(1);
	strandWidthSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Strand width:"), strandWidthSpin_);

	overallSizeSpin_ = new QDoubleSpinBox(this);
	overallSizeSpin_->setRange(20.0, 500.0);
	overallSizeSpin_->setDecimals(1);
	overallSizeSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Overall size:"), overallSizeSpin_);

	cornerRoundingSpin_ = new QDoubleSpinBox(this);
	cornerRoundingSpin_->setRange(0.0, 1.0);
	cornerRoundingSpin_->setDecimals(2);
	cornerRoundingSpin_->setSingleStep(0.1);
	cornerRoundingSpin_->setToolTip(QStringLiteral("Corner rounding ratio (0=sharp, 1=full)"));
	form->addRow(QStringLiteral("Rounding:"), cornerRoundingSpin_);

	connect(gridSizeSpin_, qOverload<int>(&QSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(knotTypeCombo_, qOverload<int>(&QComboBox::currentIndexChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(strandWidthSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(overallSizeSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(cornerRoundingSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
}

void CelticKnotOverlay::loadSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	gridSizeSpin_->setValue(std::clamp(s.value(kb + QStringLiteral("gridSize"), 4).toInt(), 2, 12));
	knotTypeCombo_->setCurrentIndex(std::clamp(s.value(kb + QStringLiteral("knotType"), 0).toInt(), 0, 2));
	strandWidthSpin_->setValue(s.value(kb + QStringLiteral("strandWidth"), 2.0).toDouble());
	overallSizeSpin_->setValue(s.value(kb + QStringLiteral("overallSize"), 100.0).toDouble());
	cornerRoundingSpin_->setValue(s.value(kb + QStringLiteral("cornerRounding"), 0.5).toDouble());
}

void CelticKnotOverlay::saveSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	s.setValue(kb + QStringLiteral("gridSize"), gridSizeSpin_->value());
	s.setValue(kb + QStringLiteral("knotType"), knotTypeCombo_->currentIndex());
	s.setValue(kb + QStringLiteral("strandWidth"), strandWidthSpin_->value());
	s.setValue(kb + QStringLiteral("overallSize"), overallSizeSpin_->value());
	s.setValue(kb + QStringLiteral("cornerRounding"), cornerRoundingSpin_->value());
}

QPainterPath CelticKnotOverlay::buildKnotPath() const {
	const int n = gridSizeSpin_->value();
	const double size = overallSizeSpin_->value();
	const double gap = strandWidthSpin_->value() * 0.6; // gap at crossings
	const double rounding = cornerRoundingSpin_->value();
	const int knotType = knotTypeCombo_->currentIndex();

	const double cellSize = size / n;
	const double halfCell = cellSize * 0.5;

	QPainterPath path;

	// Build crossing grid: each crossing at (col+0.5, row+0.5)*cellSize
	// direction[row][col] == true means the NW-SE strand goes over
	QVector<QVector<bool>> overNWSE(n, QVector<bool>(n, false));
	for (int r = 0; r < n; ++r)
		for (int c = 0; c < n; ++c)
			overNWSE[r][c] = ((r + c) % 2 == 0);

	// For "Ring" type, skip crossings outside a circle
	// For "Cross" type, skip crossings outside a cross shape
	auto isActive = [&](int r, int c) -> bool {
		if (knotType == 1) { // Ring
			double cx = (c + 0.5) / n - 0.5;
			double cy = (r + 0.5) / n - 0.5;
			return (cx * cx + cy * cy) <= 0.25;
		} else if (knotType == 2) { // Cross
			double cx = std::abs((c + 0.5) / n - 0.5);
			double cy = std::abs((r + 0.5) / n - 0.5);
			return (cx < 0.2 || cy < 0.2);
		}
		return true; // Basic: all active
	};

	// Draw the weave strands as Bezier curves
	// At each crossing point, draw two curve segments:
	//   - The "over" strand connects from one diagonal corner to the other through the center
	//   - The "under" strand breaks with a gap at the center

	const double cp = halfCell * rounding; // control point offset for smoothness

	for (int r = 0; r < n; ++r) {
		for (int c = 0; c < n; ++c) {
			if (!isActive(r, c)) continue;

			const double cx = (c + 0.5) * cellSize;
			const double cy = (r + 0.5) * cellSize;

			// Four corners of the cell
			const QPointF nw(cx - halfCell, cy - halfCell);
			const QPointF ne(cx + halfCell, cy - halfCell);
			const QPointF se(cx + halfCell, cy + halfCell);
			const QPointF sw(cx - halfCell, cy + halfCell);
			const QPointF center(cx, cy);

			// Gap direction perpendicular to the strand
			const double gapOffs = gap * 0.5;

			if (overNWSE[r][c]) {
				// NW-SE strand goes over (continuous)
				path.moveTo(nw);
				path.cubicTo(QPointF(nw.x() + cp, nw.y() + cp),
							  QPointF(cx - cp, cy - cp), center);
				path.cubicTo(QPointF(cx + cp, cy + cp),
							  QPointF(se.x() - cp, se.y() - cp), se);

				// NE-SW strand goes under (broken at crossing)
				path.moveTo(ne);
				path.cubicTo(QPointF(ne.x() - cp, ne.y() + cp),
							  QPointF(cx + cp, cy - cp),
							  QPointF(cx + gapOffs, cy - gapOffs));

				path.moveTo(QPointF(cx - gapOffs, cy + gapOffs));
				path.cubicTo(QPointF(cx - cp, cy + cp),
							  QPointF(sw.x() + cp, sw.y() - cp), sw);
			} else {
				// NE-SW strand goes over (continuous)
				path.moveTo(ne);
				path.cubicTo(QPointF(ne.x() - cp, ne.y() + cp),
							  QPointF(cx + cp, cy - cp), center);
				path.cubicTo(QPointF(cx - cp, cy + cp),
							  QPointF(sw.x() + cp, sw.y() - cp), sw);

				// NW-SE strand goes under (broken at crossing)
				path.moveTo(nw);
				path.cubicTo(QPointF(nw.x() + cp, nw.y() + cp),
							  QPointF(cx - cp, cy - cp),
							  QPointF(cx - gapOffs, cy - gapOffs));

				path.moveTo(QPointF(cx + gapOffs, cy + gapOffs));
				path.cubicTo(QPointF(cx + cp, cy + cp),
							  QPointF(se.x() - cp, se.y() - cp), se);
			}
		}
	}

	return path;
}

QVector<QPainterPath> CelticKnotOverlay::generatePreviewPaths() {
	QPainterPath pp = buildKnotPath();
	if (pp.isEmpty()) return {};
	return {centerInWorkArea(pp)};
}

void CelticKnotOverlay::commitToCanvas() {
	auto *h = host();
	if (!h->hasStructuredDoc()) return;

	QPainterPath pp = buildKnotPath();
	if (pp.isEmpty()) return;

	laserapp::SvgDocument before = h->currentDocument();
	laserapp::SvgDocument after = h->makeGeneratorBaseDoc();
	const QVector<int> layers = h->ensureGenLayers(after, 1, QStringLiteral("Celtic Knot"));
	const int layerIdx = layers.isEmpty() ? 0 : layers[0];
	const QColor c = after.layers[layerIdx].color;

	const QRectF wa = h->hostWorkAreaRect();
	const QRectF b = pp.boundingRect();
	const QPointF delta(wa.center().x() - b.center().x(),
						 wa.center().y() - b.center().y());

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

	h->pushGeneratorCommand(QStringLiteral("Generate Celtic Knot"), before, after, newIndices);
	h->showStatusMessage(QStringLiteral("Celtic knot created: %1x%1 grid")
		.arg(gridSizeSpin_->value()), 3000);
}
