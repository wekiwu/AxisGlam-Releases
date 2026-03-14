// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "pegboard_overlay.h"
#include "mainwindow.h"

#include <QCheckBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QtMath>

PegboardOverlay::PegboardOverlay(GeneratorOverlayHost *host,
								  QWidget *canvasContainer,
								  QWidget *parent)
	: GeneratorOverlay(host, canvasContainer, parent) {}

void PegboardOverlay::buildForm(QFormLayout *form) {
	widthSpin_ = new QDoubleSpinBox(this);
	widthSpin_->setRange(50.0, 800.0);
	widthSpin_->setDecimals(1);
	widthSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Width:"), widthSpin_);

	heightSpin_ = new QDoubleSpinBox(this);
	heightSpin_->setRange(50.0, 600.0);
	heightSpin_->setDecimals(1);
	heightSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Height:"), heightSpin_);

	holeSpacingSpin_ = new QDoubleSpinBox(this);
	holeSpacingSpin_->setRange(10.0, 50.0);
	holeSpacingSpin_->setDecimals(1);
	holeSpacingSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Hole spacing:"), holeSpacingSpin_);

	holeDiaSpin_ = new QDoubleSpinBox(this);
	holeDiaSpin_->setRange(3.0, 15.0);
	holeDiaSpin_->setDecimals(1);
	holeDiaSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Hole diameter:"), holeDiaSpin_);

	borderMarginSpin_ = new QDoubleSpinBox(this);
	borderMarginSpin_->setRange(5.0, 30.0);
	borderMarginSpin_->setDecimals(1);
	borderMarginSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Border margin:"), borderMarginSpin_);

	roundedCornersCheck_ = new QCheckBox(QStringLiteral("Rounded corners"), this);
	form->addRow(QString(), roundedCornersCheck_);

	cornerRadiusSpin_ = new QDoubleSpinBox(this);
	cornerRadiusSpin_->setRange(2.0, 20.0);
	cornerRadiusSpin_->setDecimals(1);
	cornerRadiusSpin_->setSuffix(QStringLiteral(" mm"));
	cornerRadiusSpin_->setEnabled(false);
	form->addRow(QStringLiteral("Corner radius:"), cornerRadiusSpin_);

	mountingHolesCheck_ = new QCheckBox(QStringLiteral("Mounting holes"), this);
	form->addRow(QString(), mountingHolesCheck_);

	mountingHoleDiaSpin_ = new QDoubleSpinBox(this);
	mountingHoleDiaSpin_->setRange(3.0, 10.0);
	mountingHoleDiaSpin_->setDecimals(1);
	mountingHoleDiaSpin_->setSuffix(QStringLiteral(" mm"));
	mountingHoleDiaSpin_->setEnabled(false);
	form->addRow(QStringLiteral("Mounting hole dia:"), mountingHoleDiaSpin_);

	// Connect all widget signals to schedule preview updates
	connect(widthSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(heightSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(holeSpacingSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(holeDiaSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(borderMarginSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(roundedCornersCheck_, &QCheckBox::toggled,
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(cornerRadiusSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(mountingHolesCheck_, &QCheckBox::toggled,
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(mountingHoleDiaSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);

	// Enable/disable dependent spin boxes based on checkbox state
	connect(roundedCornersCheck_, &QCheckBox::toggled,
			cornerRadiusSpin_, &QWidget::setEnabled);
	connect(mountingHolesCheck_, &QCheckBox::toggled,
			mountingHoleDiaSpin_, &QWidget::setEnabled);
}

void PegboardOverlay::loadSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	widthSpin_->setValue(s.value(kb + QStringLiteral("widthMm"), 300.0).toDouble());
	heightSpin_->setValue(s.value(kb + QStringLiteral("heightMm"), 200.0).toDouble());
	holeSpacingSpin_->setValue(s.value(kb + QStringLiteral("holeSpacingMm"), 25.0).toDouble());
	holeDiaSpin_->setValue(s.value(kb + QStringLiteral("holeDiaMm"), 6.0).toDouble());
	borderMarginSpin_->setValue(s.value(kb + QStringLiteral("borderMarginMm"), 12.0).toDouble());
	roundedCornersCheck_->setChecked(s.value(kb + QStringLiteral("roundedCorners"), true).toBool());
	cornerRadiusSpin_->setValue(s.value(kb + QStringLiteral("cornerRadiusMm"), 5.0).toDouble());
	mountingHolesCheck_->setChecked(s.value(kb + QStringLiteral("mountingHoles"), true).toBool());
	mountingHoleDiaSpin_->setValue(s.value(kb + QStringLiteral("mountingHoleDiaMm"), 5.0).toDouble());
}

void PegboardOverlay::saveSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	s.setValue(kb + QStringLiteral("widthMm"), widthSpin_->value());
	s.setValue(kb + QStringLiteral("heightMm"), heightSpin_->value());
	s.setValue(kb + QStringLiteral("holeSpacingMm"), holeSpacingSpin_->value());
	s.setValue(kb + QStringLiteral("holeDiaMm"), holeDiaSpin_->value());
	s.setValue(kb + QStringLiteral("borderMarginMm"), borderMarginSpin_->value());
	s.setValue(kb + QStringLiteral("roundedCorners"), roundedCornersCheck_->isChecked());
	s.setValue(kb + QStringLiteral("cornerRadiusMm"), cornerRadiusSpin_->value());
	s.setValue(kb + QStringLiteral("mountingHoles"), mountingHolesCheck_->isChecked());
	s.setValue(kb + QStringLiteral("mountingHoleDiaMm"), mountingHoleDiaSpin_->value());
}

QPainterPath PegboardOverlay::buildPegboardPath() const {
	const double w = widthSpin_->value();
	const double h = heightSpin_->value();
	const double spacing = holeSpacingSpin_->value();
	const double holeR = holeDiaSpin_->value() / 2.0;
	const double margin = borderMarginSpin_->value();
	const bool rounded = roundedCornersCheck_->isChecked();
	const double cornerR = cornerRadiusSpin_->value();
	const bool mounting = mountingHolesCheck_->isChecked();
	const double mountR = mountingHoleDiaSpin_->value() / 2.0;

	QPainterPath path;

	// 1. Outer panel rectangle (or rounded rectangle)
	if (rounded) {
		path.addRoundedRect(0.0, 0.0, w, h, cornerR, cornerR);
	} else {
		path.addRect(0.0, 0.0, w, h);
	}

	// 2. Peg hole grid within the margin area
	const double startX = margin;
	const double startY = margin;
	const double endX = w - margin;
	const double endY = h - margin;

	if (startX < endX && startY < endY && spacing > 0.0) {
		const int cols = static_cast<int>(std::floor((endX - startX) / spacing)) + 1;
		const int rows = static_cast<int>(std::floor((endY - startY) / spacing)) + 1;

		for (int row = 0; row < rows; ++row) {
			for (int col = 0; col < cols; ++col) {
				const double cx = startX + col * spacing;
				const double cy = startY + row * spacing;

				// Only place hole if it fits within the margin bounds
				if (cx >= startX && cx <= endX && cy >= startY && cy <= endY) {
					path.addEllipse(QPointF(cx, cy), holeR, holeR);
				}
			}
		}
	}

	// 3. Mounting holes near the four corners (inside the margin area)
	if (mounting && mountR > 0.5) {
		const double mountInset = margin / 2.0;
		const double mx1 = mountInset;
		const double my1 = mountInset;
		const double mx2 = w - mountInset;
		const double my2 = h - mountInset;

		path.addEllipse(QPointF(mx1, my1), mountR, mountR); // top-left
		path.addEllipse(QPointF(mx2, my1), mountR, mountR); // top-right
		path.addEllipse(QPointF(mx1, my2), mountR, mountR); // bottom-left
		path.addEllipse(QPointF(mx2, my2), mountR, mountR); // bottom-right
	}

	return path;
}

QVector<QPainterPath> PegboardOverlay::generatePreviewPaths() {
	QPainterPath path = buildPegboardPath();
	if (path.isEmpty()) return {};
	return {centerInWorkArea(path)};
}

void PegboardOverlay::commitToCanvas() {
	auto *h = host();
	if (!h->hasStructuredDoc()) return;

	laserapp::SvgDocument before = h->currentDocument();
	laserapp::SvgDocument after = h->makeGeneratorBaseDoc();
	const QVector<int> layers = h->ensureGenLayers(after, 1, QStringLiteral("Pegboard"));
	const int layerIdx = layers.isEmpty() ? 0 : layers[0];
	const QColor c = after.layers[layerIdx].color;

	QPainterPath pp = buildPegboardPath();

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

	h->pushGeneratorCommand(QStringLiteral("Generate Pegboard"), before, after, newIndices);
	h->showStatusMessage(QStringLiteral("Pegboard created: %1 x %2 mm, %3 mm spacing, %4 mm holes")
		.arg(widthSpin_->value(), 0, 'f', 1)
		.arg(heightSpin_->value(), 0, 'f', 1)
		.arg(holeSpacingSpin_->value(), 0, 'f', 1)
		.arg(holeDiaSpin_->value(), 0, 'f', 1), 3000);
}
