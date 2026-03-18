// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "honeycomb_overlay.h"
#include "mainwindow.h"
#include "main_helpers.h"

#include <QDoubleSpinBox>
#include <QComboBox>
#include <QFormLayout>
#include <QtMath>

HoneycombOverlay::HoneycombOverlay(GeneratorOverlayHost *host,
									QWidget *canvasContainer,
									QWidget *parent)
	: GeneratorOverlay(host, canvasContainer, parent) {}

void HoneycombOverlay::buildForm(QFormLayout *form) {
	widthSpin_ = new QDoubleSpinBox(this);
	widthSpin_->setRange(10.0, 1000.0);
	widthSpin_->setDecimals(1);
	widthSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Width:"), widthSpin_);

	heightSpin_ = new QDoubleSpinBox(this);
	heightSpin_->setRange(10.0, 1000.0);
	heightSpin_->setDecimals(1);
	heightSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Height:"), heightSpin_);

	cellSizeSpin_ = new QDoubleSpinBox(this);
	cellSizeSpin_->setRange(2.0, 100.0);
	cellSizeSpin_->setDecimals(1);
	cellSizeSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Cell size:"), cellSizeSpin_);

	wallThickSpin_ = new QDoubleSpinBox(this);
	wallThickSpin_->setRange(0.1, 10.0);
	wallThickSpin_->setDecimals(2);
	wallThickSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Wall thickness:"), wallThickSpin_);

	borderShapeCombo_ = new QComboBox(this);
	borderShapeCombo_->addItem(QStringLiteral("Rectangle"));
	borderShapeCombo_->addItem(QStringLiteral("Circle"));
	borderShapeCombo_->addItem(QStringLiteral("None"));
	form->addRow(QStringLiteral("Border shape:"), borderShapeCombo_);

	connect(widthSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(heightSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(cellSizeSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(wallThickSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(borderShapeCombo_, qOverload<int>(&QComboBox::currentIndexChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
}

void HoneycombOverlay::loadSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	widthSpin_->setValue(s.value(kb + QStringLiteral("widthMm"), 100.0).toDouble());
	heightSpin_->setValue(s.value(kb + QStringLiteral("heightMm"), 100.0).toDouble());
	cellSizeSpin_->setValue(s.value(kb + QStringLiteral("cellSizeMm"), 10.0).toDouble());
	wallThickSpin_->setValue(s.value(kb + QStringLiteral("wallThickMm"), 1.0).toDouble());
	borderShapeCombo_->setCurrentIndex(
		std::clamp(s.value(kb + QStringLiteral("borderShape"), 0).toInt(), 0, 2));
}

void HoneycombOverlay::saveSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	s.setValue(kb + QStringLiteral("widthMm"), widthSpin_->value());
	s.setValue(kb + QStringLiteral("heightMm"), heightSpin_->value());
	s.setValue(kb + QStringLiteral("cellSizeMm"), cellSizeSpin_->value());
	s.setValue(kb + QStringLiteral("wallThickMm"), wallThickSpin_->value());
	s.setValue(kb + QStringLiteral("borderShape"), borderShapeCombo_->currentIndex());
}

QVector<QPainterPath> HoneycombOverlay::generatePreviewPaths() {
	const double width = widthSpin_->value();
	const double height = heightSpin_->value();
	const double cellSize = cellSizeSpin_->value();
	const double wallThickness = wallThickSpin_->value();
	const int borderShape = borderShapeCombo_->currentIndex();

	const double horizSpacing = cellSize * 1.5;
	const double vertSpacing = cellSize * qSqrt(3.0);
	const double inradius = (cellSize - wallThickness) / 2.0;

	if (inradius <= 0.0) return {};

	const int cols = static_cast<int>(width / horizSpacing) + 1;
	const int rows = static_cast<int>(height / vertSpacing) + 1;

	QPainterPath combinedPath;

	for (int col = 0; col < cols; ++col) {
		for (int row = 0; row < rows; ++row) {
			const double cx = col * horizSpacing;
			const double cy = row * vertSpacing + (col % 2 == 1 ? vertSpacing / 2.0 : 0.0);

			QPolygonF hex;
			for (int i = 0; i < 6; ++i) {
				const double angleDeg = i * 60.0 + 30.0;
				const double angleRad = qDegreesToRadians(angleDeg);
				hex << QPointF(cx + inradius * qCos(angleRad),
							   cy + inradius * qSin(angleRad));
			}
			hex << hex.first(); // close the polygon

			QPainterPath hexPath;
			hexPath.addPolygon(hex);
			combinedPath.addPath(hexPath);
		}
	}

	QPainterPath result;

	if (borderShape == 0) {
		// Rectangle
		QPainterPath rectPath;
		rectPath.addRect(0.0, 0.0, width, height);
		result = main_helpers::safeIntersect(combinedPath, rectPath);
	} else if (borderShape == 1) {
		// Circle
		QPainterPath circlePath;
		const double diameter = qMin(width, height);
		circlePath.addEllipse(width / 2.0 - diameter / 2.0,
							  height / 2.0 - diameter / 2.0,
							  diameter, diameter);
		result = main_helpers::safeIntersect(combinedPath, circlePath);
	} else {
		// None
		result = combinedPath;
	}

	if (result.isEmpty()) return {};
	return {centerInWorkArea(result)};
}

void HoneycombOverlay::commitToCanvas() {
	auto *h = host();
	if (!h->hasStructuredDoc()) return;

	laserapp::SvgDocument before = h->currentDocument();
	laserapp::SvgDocument after = h->makeGeneratorBaseDoc();
	const QVector<int> layers = h->ensureGenLayers(after, 1, QStringLiteral("Honeycomb"));
	const int layerIdx = layers.isEmpty() ? 0 : layers[0];
	const QColor c = after.layers[layerIdx].color;

	// Regenerate the paths for commit
	const double width = widthSpin_->value();
	const double height = heightSpin_->value();
	const double cellSize = cellSizeSpin_->value();
	const double wallThickness = wallThickSpin_->value();
	const int borderShape = borderShapeCombo_->currentIndex();

	const double horizSpacing = cellSize * 1.5;
	const double vertSpacing = cellSize * qSqrt(3.0);
	const double inradius = (cellSize - wallThickness) / 2.0;

	if (inradius <= 0.0) return;

	const int cols = static_cast<int>(width / horizSpacing) + 1;
	const int rows = static_cast<int>(height / vertSpacing) + 1;

	QPainterPath combinedPath;

	for (int col = 0; col < cols; ++col) {
		for (int row = 0; row < rows; ++row) {
			const double cx = col * horizSpacing;
			const double cy = row * vertSpacing + (col % 2 == 1 ? vertSpacing / 2.0 : 0.0);

			QPolygonF hex;
			for (int i = 0; i < 6; ++i) {
				const double angleDeg = i * 60.0 + 30.0;
				const double angleRad = qDegreesToRadians(angleDeg);
				hex << QPointF(cx + inradius * qCos(angleRad),
							   cy + inradius * qSin(angleRad));
			}
			hex << hex.first();

			QPainterPath hexPath;
			hexPath.addPolygon(hex);
			combinedPath.addPath(hexPath);
		}
	}

	QPainterPath pp;

	if (borderShape == 0) {
		QPainterPath rectPath;
		rectPath.addRect(0.0, 0.0, width, height);
		pp = main_helpers::safeIntersect(combinedPath, rectPath);
	} else if (borderShape == 1) {
		QPainterPath circlePath;
		const double diameter = qMin(width, height);
		circlePath.addEllipse(width / 2.0 - diameter / 2.0,
							  height / 2.0 - diameter / 2.0,
							  diameter, diameter);
		pp = main_helpers::safeIntersect(combinedPath, circlePath);
	} else {
		pp = combinedPath;
	}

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

	h->pushGeneratorCommand(QStringLiteral("Generate Honeycomb"), before, after, newIndices);
	h->showStatusMessage(QStringLiteral("Honeycomb grid created: %1 x %2 mm, cell %3 mm")
		.arg(width, 0, 'f', 1)
		.arg(height, 0, 'f', 1)
		.arg(cellSize, 0, 'f', 1), 3000);
}
