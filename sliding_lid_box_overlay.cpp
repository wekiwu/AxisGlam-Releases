// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "sliding_lid_box_overlay.h"
#include "main_helpers.h"
#include "mainwindow.h"

#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QSpinBox>

SlidingLidBoxOverlay::SlidingLidBoxOverlay(GeneratorOverlayHost *host,
											QWidget *canvasContainer,
											QWidget *parent)
	: GeneratorOverlay(host, canvasContainer, parent) {}

QVector<QColor> SlidingLidBoxOverlay::previewColors() const {
	return {QColor(180, 130, 70, 220), QColor(140, 100, 50, 220)};
}

void SlidingLidBoxOverlay::buildForm(QFormLayout *form) {
	widthSpin_ = new QDoubleSpinBox(this);
	widthSpin_->setRange(30.0, 500.0);
	widthSpin_->setDecimals(1);
	widthSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Width:"), widthSpin_);

	depthSpin_ = new QDoubleSpinBox(this);
	depthSpin_->setRange(30.0, 500.0);
	depthSpin_->setDecimals(1);
	depthSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Depth:"), depthSpin_);

	heightSpin_ = new QDoubleSpinBox(this);
	heightSpin_->setRange(15.0, 200.0);
	heightSpin_->setDecimals(1);
	heightSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Height:"), heightSpin_);

	thicknessSpin_ = new QDoubleSpinBox(this);
	thicknessSpin_->setRange(1.0, 30.0);
	thicknessSpin_->setDecimals(1);
	thicknessSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Thickness:"), thicknessSpin_);

	lidThicknessSpin_ = new QDoubleSpinBox(this);
	lidThicknessSpin_->setRange(1.0, 10.0);
	lidThicknessSpin_->setDecimals(1);
	lidThicknessSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Lid thickness:"), lidThicknessSpin_);

	fingerCountSpin_ = new QSpinBox(this);
	fingerCountSpin_->setRange(2, 20);
	form->addRow(QStringLiteral("Finger count:"), fingerCountSpin_);

	kerfSpin_ = new QDoubleSpinBox(this);
	kerfSpin_->setRange(0.0, 1.0);
	kerfSpin_->setDecimals(2);
	kerfSpin_->setSingleStep(0.05);
	kerfSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Kerf comp:"), kerfSpin_);

	connect(widthSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(depthSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(heightSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(thicknessSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(lidThicknessSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(fingerCountSpin_, qOverload<int>(&QSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(kerfSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
}

void SlidingLidBoxOverlay::loadSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	widthSpin_->setValue(s.value(kb + QStringLiteral("width"), 120.0).toDouble());
	depthSpin_->setValue(s.value(kb + QStringLiteral("depth"), 80.0).toDouble());
	heightSpin_->setValue(s.value(kb + QStringLiteral("height"), 40.0).toDouble());
	thicknessSpin_->setValue(s.value(kb + QStringLiteral("thickness"), 3.0).toDouble());
	lidThicknessSpin_->setValue(s.value(kb + QStringLiteral("lidThickness"), 3.0).toDouble());
	fingerCountSpin_->setValue(std::clamp(s.value(kb + QStringLiteral("fingerCount"), 5).toInt(), 2, 20));
	kerfSpin_->setValue(s.value(kb + QStringLiteral("kerf"), 0.1).toDouble());
}

void SlidingLidBoxOverlay::saveSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	s.setValue(kb + QStringLiteral("width"), widthSpin_->value());
	s.setValue(kb + QStringLiteral("depth"), depthSpin_->value());
	s.setValue(kb + QStringLiteral("height"), heightSpin_->value());
	s.setValue(kb + QStringLiteral("thickness"), thicknessSpin_->value());
	s.setValue(kb + QStringLiteral("lidThickness"), lidThicknessSpin_->value());
	s.setValue(kb + QStringLiteral("fingerCount"), fingerCountSpin_->value());
	s.setValue(kb + QStringLiteral("kerf"), kerfSpin_->value());
}

void SlidingLidBoxOverlay::buildAllPieces(QVector<QPainterPath> &pieces) const {
	const double w = widthSpin_->value();
	const double d = depthSpin_->value();
	const double h = heightSpin_->value();
	const double t = thicknessSpin_->value();
	const double lt = lidThicknessSpin_->value();
	const int fc = fingerCountSpin_->value();
	const double kerf = kerfSpin_->value();
	const double hk = kerf * 0.5;

	pieces.clear();
	double layoutX = 0.0;
	const double gap = 5.0;

	const double fingerW = d / (2.0 * fc + 1.0);
	const double grooveY = h - lt - t * 0.5; // groove position from bottom

	// Left side wall: d x h with lid groove
	{
		QPainterPath wall;
		wall.addRect(layoutX, 0, d, h);
		// Lid groove: horizontal slot across the wall
		QPainterPath groove;
		groove.addRect(layoutX + t - hk, grooveY - hk, d - 2 * t + 2 * hk, lt + 2 * hk);
		wall = main_helpers::safeDiff(wall, groove);
		pieces.push_back(wall);
		layoutX += d + gap;
	}

	// Right side wall: d x h with lid groove (same as left)
	{
		QPainterPath wall;
		wall.addRect(layoutX, 0, d, h);
		QPainterPath groove;
		groove.addRect(layoutX + t - hk, grooveY - hk, d - 2 * t + 2 * hk, lt + 2 * hk);
		wall = main_helpers::safeDiff(wall, groove);
		pieces.push_back(wall);
		layoutX += d + gap;
	}

	// Front wall: w x h (solid, no lid opening)
	{
		QPainterPath wall;
		wall.addRect(layoutX, 0, w, h);
		pieces.push_back(wall);
		layoutX += w + gap;
	}

	// Back wall: w x (h - lt) (shorter to allow lid insertion at top)
	{
		QPainterPath wall;
		wall.addRect(layoutX, 0, w, grooveY);
		pieces.push_back(wall);
		layoutX += w + gap;
	}

	// Bottom panel: w x d
	{
		QPainterPath bottom;
		bottom.addRect(layoutX, 0, w, d);
		pieces.push_back(bottom);
		layoutX += w + gap;
	}

	// Lid panel: slides in from the back, (w - 2t) wide to fit in grooves
	{
		QPainterPath lid;
		const double lidW = w - 2 * t + 2 * hk;
		const double lidD = d + 10.0; // slightly longer for grip
		lid.addRect(layoutX, 0, lidW, lidD);
		pieces.push_back(lid);
	}
}

QVector<QPainterPath> SlidingLidBoxOverlay::generatePreviewPaths() {
	QVector<QPainterPath> pieces;
	buildAllPieces(pieces);
	if (pieces.isEmpty()) return {};

	QPainterPath boxParts, lidPart;
	for (int i = 0; i < pieces.size() - 1; ++i)
		boxParts.addPath(pieces[i]);
	lidPart = pieces.last();

	return {centerInWorkArea(boxParts), centerInWorkArea(lidPart)};
}

void SlidingLidBoxOverlay::commitToCanvas() {
	auto *h = host();
	if (!h->hasStructuredDoc()) return;

	QVector<QPainterPath> pieces;
	buildAllPieces(pieces);
	if (pieces.isEmpty()) return;

	laserapp::SvgDocument before = h->currentDocument();
	laserapp::SvgDocument after = h->makeGeneratorBaseDoc();
	const QVector<int> layers = h->ensureGenLayers(after, 2, QStringLiteral("SlidingLidBox"));
	const int boxLayer = layers.size() > 0 ? layers[0] : 0;
	const int lidLayer = layers.size() > 1 ? layers[1] : 0;

	const QRectF wa = h->hostWorkAreaRect();
	QVector<int> newIndices;

	for (int i = 0; i < pieces.size(); ++i) {
		const int layerIdx = (i == pieces.size() - 1) ? lidLayer : boxLayer;
		const QRectF b = pieces[i].boundingRect();
		const QPointF delta(wa.center().x() - b.center().x(),
							wa.center().y() - b.center().y());
		laserapp::SvgShape shape;
		shape.type = laserapp::SvgShapeType::Path;
		shape.path = pieces[i];
		shape.translate = delta;
		shape.layerIndex = layerIdx;
		shape.style.stroke = after.layers[layerIdx].color;
		shape.style.strokeWidth = 1.0;
		shape.style.fillNone = true;
		shape.outputEnabled = true;
		newIndices.push_back(after.shapes.size());
		after.shapes.push_back(std::move(shape));
	}

	h->pushGeneratorCommand(QStringLiteral("Generate Sliding Lid Box"), before, after, newIndices);
	h->showStatusMessage(QStringLiteral("Sliding lid box created: %1×%2×%3mm")
		.arg(widthSpin_->value(), 0, 'f', 1)
		.arg(depthSpin_->value(), 0, 'f', 1)
		.arg(heightSpin_->value(), 0, 'f', 1), 3000);
}
