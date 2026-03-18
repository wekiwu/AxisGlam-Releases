// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "voronoi_overlay.h"
#include "mainwindow.h"
#include "main_helpers.h"

#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QSpinBox>

#include <algorithm>
#include <random>

VoronoiOverlay::VoronoiOverlay(GeneratorOverlayHost *host,
								 QWidget *canvasContainer,
								 QWidget *parent)
	: GeneratorOverlay(host, canvasContainer, parent)
{
	setPreviewDebounceMs(80);
}

void VoronoiOverlay::buildForm(QFormLayout *form) {
	widthSpin_ = new QDoubleSpinBox(this);
	widthSpin_->setRange(10.0, 2000.0);
	widthSpin_->setDecimals(1);
	widthSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Width:"), widthSpin_);

	heightSpin_ = new QDoubleSpinBox(this);
	heightSpin_->setRange(10.0, 2000.0);
	heightSpin_->setDecimals(1);
	heightSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Height:"), heightSpin_);

	pointCountSpin_ = new QSpinBox(this);
	pointCountSpin_->setRange(5, 500);
	form->addRow(QStringLiteral("Point count:"), pointCountSpin_);

	seedSpin_ = new QSpinBox(this);
	seedSpin_->setRange(0, 99999);
	form->addRow(QStringLiteral("Seed:"), seedSpin_);

	borderShapeCombo_ = new QComboBox(this);
	borderShapeCombo_->addItems({QStringLiteral("Rectangle"),
								  QStringLiteral("Circle"),
								  QStringLiteral("None")});
	form->addRow(QStringLiteral("Border:"), borderShapeCombo_);

	relaxationSpin_ = new QSpinBox(this);
	relaxationSpin_->setRange(0, 20);
	relaxationSpin_->setToolTip(QStringLiteral("Lloyd relaxation iterations (0 = no smoothing)"));
	form->addRow(QStringLiteral("Relaxation:"), relaxationSpin_);

	connect(widthSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(heightSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(pointCountSpin_, qOverload<int>(&QSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(seedSpin_, qOverload<int>(&QSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(borderShapeCombo_, qOverload<int>(&QComboBox::currentIndexChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(relaxationSpin_, qOverload<int>(&QSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
}

void VoronoiOverlay::loadSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	widthSpin_->setValue(s.value(kb + QStringLiteral("widthMm"), 150.0).toDouble());
	heightSpin_->setValue(s.value(kb + QStringLiteral("heightMm"), 100.0).toDouble());
	pointCountSpin_->setValue(std::clamp(s.value(kb + QStringLiteral("pointCount"), 40).toInt(), 5, 500));
	seedSpin_->setValue(std::clamp(s.value(kb + QStringLiteral("seed"), 42).toInt(), 0, 99999));
	borderShapeCombo_->setCurrentIndex(std::clamp(s.value(kb + QStringLiteral("borderShape"), 0).toInt(), 0, 2));
	relaxationSpin_->setValue(std::clamp(s.value(kb + QStringLiteral("relaxation"), 3).toInt(), 0, 20));
}

void VoronoiOverlay::saveSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	s.setValue(kb + QStringLiteral("widthMm"), widthSpin_->value());
	s.setValue(kb + QStringLiteral("heightMm"), heightSpin_->value());
	s.setValue(kb + QStringLiteral("pointCount"), pointCountSpin_->value());
	s.setValue(kb + QStringLiteral("seed"), seedSpin_->value());
	s.setValue(kb + QStringLiteral("borderShape"), borderShapeCombo_->currentIndex());
	s.setValue(kb + QStringLiteral("relaxation"), relaxationSpin_->value());
}

// Clip a convex polygon by a half-plane defined by the perpendicular bisector of p1-p2.
// Keeps the side closer to p1.
static QPolygonF clipPolygonByBisector(const QPolygonF &poly, const QPointF &p1, const QPointF &p2) {
	// Bisector midpoint and normal
	const QPointF mid((p1.x() + p2.x()) * 0.5, (p1.y() + p2.y()) * 0.5);
	const double nx = p2.x() - p1.x();
	const double ny = p2.y() - p1.y();

	auto dot = [&](const QPointF &pt) -> double {
		return (pt.x() - mid.x()) * nx + (pt.y() - mid.y()) * ny;
	};

	QPolygonF result;
	const int n = poly.size();
	for (int i = 0; i < n; ++i) {
		const QPointF &a = poly[i];
		const QPointF &b = poly[(i + 1) % n];
		const double da = dot(a);
		const double db = dot(b);

		if (da <= 0) result.append(a);

		if ((da < 0 && db > 0) || (da > 0 && db < 0)) {
			// Intersection
			const double t = da / (da - db);
			result.append(QPointF(a.x() + t * (b.x() - a.x()),
								   a.y() + t * (b.y() - a.y())));
		}
	}
	return result;
}

static QPointF polygonCentroid(const QPolygonF &poly) {
	if (poly.isEmpty()) return {};
	double cx = 0, cy = 0, area = 0;
	const int n = poly.size();
	for (int i = 0; i < n; ++i) {
		const double x0 = poly[i].x(), y0 = poly[i].y();
		const double x1 = poly[(i + 1) % n].x(), y1 = poly[(i + 1) % n].y();
		const double cross = x0 * y1 - x1 * y0;
		area += cross;
		cx += (x0 + x1) * cross;
		cy += (y0 + y1) * cross;
	}
	if (std::abs(area) < 1e-10) {
		// Degenerate; return average
		double sx = 0, sy = 0;
		for (auto &p : poly) { sx += p.x(); sy += p.y(); }
		return {sx / n, sy / n};
	}
	area *= 0.5;
	cx /= (6.0 * area);
	cy /= (6.0 * area);
	return {cx, cy};
}

QVector<QPolygonF> VoronoiOverlay::generateVoronoiCells() const {
	const double w = widthSpin_->value();
	const double h = heightSpin_->value();
	const int count = pointCountSpin_->value();
	const int seed = seedSpin_->value();
	const int relaxSteps = relaxationSpin_->value();

	// Generate random seed points
	std::mt19937 rng(static_cast<unsigned>(seed));
	std::uniform_real_distribution<double> distX(0.0, w);
	std::uniform_real_distribution<double> distY(0.0, h);

	QVector<QPointF> points(count);
	for (int i = 0; i < count; ++i)
		points[i] = QPointF(distX(rng), distY(rng));

	// Bounding rectangle polygon
	const QPolygonF bounds({QPointF(0, 0), QPointF(w, 0), QPointF(w, h), QPointF(0, h)});

	// Lloyd relaxation + Voronoi computation
	QVector<QPolygonF> cells;
	for (int iter = 0; iter <= relaxSteps; ++iter) {
		cells.clear();
		cells.resize(count);

		for (int i = 0; i < count; ++i) {
			QPolygonF cell = bounds;
			for (int j = 0; j < count; ++j) {
				if (i == j) continue;
				cell = clipPolygonByBisector(cell, points[i], points[j]);
				if (cell.isEmpty()) break;
			}
			cells[i] = cell;
		}

		// Move points to centroids for relaxation (skip last iteration)
		if (iter < relaxSteps) {
			for (int i = 0; i < count; ++i) {
				if (!cells[i].isEmpty())
					points[i] = polygonCentroid(cells[i]);
			}
		}
	}

	// Clip to border shape
	const int borderIdx = borderShapeCombo_->currentIndex();
	if (borderIdx == 1) {
		// Circle clip
		QPainterPath circle;
		circle.addEllipse(QRectF(0, 0, w, h));
		for (auto &cell : cells) {
			if (cell.isEmpty()) continue;
			QPainterPath cellPath;
			cellPath.addPolygon(cell);
			cellPath.closeSubpath();
			QPainterPath clipped = main_helpers::safeIntersect(cellPath, circle);
			cell = clipped.toFillPolygon();
		}
	}

	return cells;
}

QVector<QPainterPath> VoronoiOverlay::generatePreviewPaths() {
	auto cells = generateVoronoiCells();

	QPainterPath combined;
	for (const auto &cell : cells) {
		if (cell.size() < 3) continue;
		combined.addPolygon(cell);
		combined.closeSubpath();
	}

	if (combined.isEmpty()) return {};
	return {centerInWorkArea(combined)};
}

void VoronoiOverlay::commitToCanvas() {
	auto *h = host();
	if (!h->hasStructuredDoc()) return;

	auto cells = generateVoronoiCells();

	laserapp::SvgDocument before = h->currentDocument();
	laserapp::SvgDocument after = h->makeGeneratorBaseDoc();
	const QVector<int> layers = h->ensureGenLayers(after, 1, QStringLiteral("Voronoi"));
	const int layerIdx = layers.isEmpty() ? 0 : layers[0];
	const QColor c = after.layers[layerIdx].color;

	const QRectF wa = h->hostWorkAreaRect();
	QPainterPath combined;
	for (const auto &cell : cells) {
		if (cell.size() < 3) continue;
		combined.addPolygon(cell);
		combined.closeSubpath();
	}

	const QRectF b = combined.boundingRect();
	const QPointF delta(wa.center().x() - b.center().x(),
						 wa.center().y() - b.center().y());

	QVector<int> newIndices;
	for (const auto &cell : cells) {
		if (cell.size() < 3) continue;
		QPainterPath cellPath;
		cellPath.addPolygon(cell);
		cellPath.closeSubpath();

		laserapp::SvgShape shape;
		shape.type = laserapp::SvgShapeType::Path;
		shape.path = cellPath;
		shape.translate = delta;
		shape.layerIndex = layerIdx;
		shape.style.stroke = c;
		shape.style.strokeWidth = 1.0;
		shape.style.fillNone = true;
		shape.outputEnabled = true;
		newIndices.push_back(after.shapes.size());
		after.shapes.push_back(std::move(shape));
	}

	h->pushGeneratorCommand(QStringLiteral("Generate Voronoi"), before, after, newIndices);
	h->showStatusMessage(QStringLiteral("Voronoi created: %1 cells").arg(newIndices.size()), 3000);
}
