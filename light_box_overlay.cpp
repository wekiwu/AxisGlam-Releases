// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "light_box_overlay.h"
#include "mainwindow.h"
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QSpinBox>
#include <QFormLayout>
#include <QtMath>

LightBoxOverlay::LightBoxOverlay(GeneratorOverlayHost *host, QWidget *canvasContainer, QWidget *parent)
	: GeneratorOverlay(host, canvasContainer, parent) {}

void LightBoxOverlay::buildForm(QFormLayout *form) {
	widthSpin_ = new QDoubleSpinBox(this);
	widthSpin_->setRange(80.0, 400.0);
	widthSpin_->setDecimals(1);
	widthSpin_->setSuffix(QStringLiteral(" mm"));
	widthSpin_->setToolTip(QStringLiteral("Overall box width"));
	form->addRow(QStringLiteral("Width:"), widthSpin_);

	heightSpin_ = new QDoubleSpinBox(this);
	heightSpin_->setRange(60.0, 300.0);
	heightSpin_->setDecimals(1);
	heightSpin_->setSuffix(QStringLiteral(" mm"));
	heightSpin_->setToolTip(QStringLiteral("Overall box height"));
	form->addRow(QStringLiteral("Height:"), heightSpin_);

	depthSpin_ = new QDoubleSpinBox(this);
	depthSpin_->setRange(20.0, 100.0);
	depthSpin_->setDecimals(1);
	depthSpin_->setSuffix(QStringLiteral(" mm"));
	depthSpin_->setToolTip(QStringLiteral("Box depth (front to back)"));
	form->addRow(QStringLiteral("Depth:"), depthSpin_);

	layerCountSpin_ = new QSpinBox(this);
	layerCountSpin_->setRange(2, 6);
	layerCountSpin_->setToolTip(QStringLiteral("Number of shadow layers"));
	form->addRow(QStringLiteral("Shadow layers:"), layerCountSpin_);

	sceneCombo_ = new QComboBox(this);
	sceneCombo_->addItems({QStringLiteral("Mountains"), QStringLiteral("Cityscape"),
						   QStringLiteral("Forest"), QStringLiteral("Ocean Waves"),
						   QStringLiteral("Starry Sky")});
	sceneCombo_->setToolTip(QStringLiteral("Scene silhouette theme"));
	form->addRow(QStringLiteral("Scene:"), sceneCombo_);

	connect(widthSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged), this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(heightSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged), this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(depthSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged), this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(layerCountSpin_, qOverload<int>(&QSpinBox::valueChanged), this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(sceneCombo_, qOverload<int>(&QComboBox::currentIndexChanged), this, &GeneratorOverlay::schedulePreviewUpdate);
}

void LightBoxOverlay::loadSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	widthSpin_->setValue(s.value(kb + "widthMm", 200.0).toDouble());
	heightSpin_->setValue(s.value(kb + "heightMm", 150.0).toDouble());
	depthSpin_->setValue(s.value(kb + "depthMm", 40.0).toDouble());
	layerCountSpin_->setValue(std::clamp(s.value(kb + "layerCount", 4).toInt(), 2, 6));
	sceneCombo_->setCurrentIndex(std::clamp(s.value(kb + "scene", 0).toInt(), 0, 4));
}

void LightBoxOverlay::saveSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	s.setValue(kb + "widthMm", widthSpin_->value());
	s.setValue(kb + "heightMm", heightSpin_->value());
	s.setValue(kb + "depthMm", depthSpin_->value());
	s.setValue(kb + "layerCount", layerCountSpin_->value());
	s.setValue(kb + "scene", sceneCombo_->currentIndex());
}

// Generate a terrain profile for one shadow layer
static void addSceneLayer(QPainterPath &layer, double w, double h, int scene, int layerIdx, int totalLayers) {
	double depth = static_cast<double>(layerIdx) / totalLayers;
	// Higher layers (closer to back) have taller features
	double baseH = h * (0.3 + depth * 0.4);
	double amplitude = h * (0.05 + depth * 0.1);
	int nPoints = 30;

	QPainterPath profile;
	profile.moveTo(-w / 2.0, h / 2.0);

	for (int i = 0; i <= nPoints; ++i) {
		double t = static_cast<double>(i) / nPoints;
		double x = -w / 2.0 + t * w;
		double y = 0.0;

		switch (scene) {
		case 0: { // Mountains
			double freq = 2.0 + layerIdx * 1.5;
			y = baseH + amplitude * qSin(t * freq * M_PI) * qCos(t * 3.7 * M_PI + layerIdx);
			// Add peaks
			if (i % (5 + layerIdx) == 0)
				y += amplitude * 1.5;
			break;
		}
		case 1: { // Cityscape
			// Rectangular buildings at different heights
			int buildingIdx = static_cast<int>(t * (8 + layerIdx * 2));
			double bh = baseH + amplitude * qSin(buildingIdx * 3.7 + layerIdx * 1.1);
			y = bh;
			break;
		}
		case 2: { // Forest
			// Tree canopy - rounded bumps
			double freq = 4.0 + layerIdx;
			double bump = qMax(0.0, qSin(t * freq * M_PI + layerIdx * 0.7));
			y = baseH + amplitude * bump * bump;
			break;
		}
		case 3: { // Ocean waves
			double freq = 3.0 + layerIdx * 0.8;
			y = baseH + amplitude * qSin(t * freq * M_PI + layerIdx * M_PI / 3.0);
			break;
		}
		case 4: { // Starry sky - gentle hills with star cutouts handled separately
			y = baseH + amplitude * 0.3 * qSin(t * 2.0 * M_PI + layerIdx);
			break;
		}
		}

		double py = h / 2.0 - y;
		if (i == 0) profile.lineTo(x, py);
		else profile.lineTo(x, py);
	}

	profile.lineTo(w / 2.0, h / 2.0);
	profile.closeSubpath();
	layer.addPath(profile);

	// For starry sky, add star cutouts in the upper area
	if (scene == 4) {
		int nStars = 3 + layerIdx * 2;
		for (int s = 0; s < nStars; ++s) {
			double sx = -w * 0.4 + (s + 0.5) * (w * 0.8) / nStars;
			double sy = -h * 0.3 + (s % 3) * h * 0.15 - layerIdx * 5.0;
			double sr = 2.0 + layerIdx;
			QPainterPath star;
			for (int p = 0; p < 10; ++p) {
				double a = M_PI / 5.0 * p - M_PI / 2.0;
				double rr = (p % 2 == 0) ? sr : sr * 0.4;
				QPointF pt(sx + rr * qCos(a), sy + rr * qSin(a));
				if (p == 0) star.moveTo(pt);
				else star.lineTo(pt);
			}
			star.closeSubpath();
			layer.addPath(star);
		}
	}
}

QVector<QPainterPath> LightBoxOverlay::generatePreviewPaths() {
	const double w = widthSpin_->value();
	const double h = heightSpin_->value();
	const double depth = depthSpin_->value();
	const int nLayers = layerCountSpin_->value();
	const int scene = sceneCombo_->currentIndex();

	const double spacing = 6.0;
	const double tabSlotW = 3.0;   // Material thickness
	const double tabSlotH = 10.0;

	QPainterPath combined;

	// Generate each shadow layer
	for (int i = 0; i < nLayers; ++i) {
		double ox = (i - (nLayers - 1) / 2.0) * (w + spacing);

		QPainterPath layer;
		// Frame outline
		layer.addRect(-w / 2.0, -h / 2.0, w, h);
		// Scene silhouette cutout
		addSceneLayer(layer, w, h, scene, i, nLayers);

		// Side tab slots for assembly
		double tabY1 = -h * 0.25;
		double tabY2 = h * 0.25 - tabSlotH;
		layer.addRect(-w / 2.0, tabY1, tabSlotW, tabSlotH);
		layer.addRect(w / 2.0 - tabSlotW, tabY1, tabSlotW, tabSlotH);
		layer.addRect(-w / 2.0, tabY2, tabSlotW, tabSlotH);
		layer.addRect(w / 2.0 - tabSlotW, tabY2, tabSlotW, tabSlotH);

		QTransform t;
		t.translate(ox, 0);
		combined.addPath(t.map(layer));
	}

	// Side spacer strips (2 pieces)
	double stripY = h / 2.0 + spacing + depth / 2.0;
	for (int side = 0; side < 2; ++side) {
		double sx = (side == 0 ? -1 : 1) * (w * 0.5 + spacing + depth / 2.0);
		QPainterPath strip;
		strip.addRect(-depth / 2.0, -h / 2.0, depth, h);
		// Tab protrusions
		for (int i = 0; i < nLayers; ++i) {
			double slotX = -depth / 2.0 + (i + 0.5) * depth / nLayers - tabSlotW / 2.0;
			strip.addRect(slotX, -h * 0.25, tabSlotW, tabSlotH);
			strip.addRect(slotX, h * 0.25 - tabSlotH, tabSlotW, tabSlotH);
		}
		QTransform t;
		t.translate(sx, stripY);
		combined.addPath(t.map(strip));
	}

	if (combined.isEmpty()) return {};
	return {centerInWorkArea(combined)};
}

void LightBoxOverlay::commitToCanvas() {
	auto *h = host();
	if (!h->hasStructuredDoc()) return;

	laserapp::SvgDocument before = h->currentDocument();
	laserapp::SvgDocument after = h->makeGeneratorBaseDoc();
	auto layers = h->ensureGenLayers(after, 1, QStringLiteral("LightBox"));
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

	h->pushGeneratorCommand(QStringLiteral("Generate Light Box"), before, after, newIndices);
	h->showStatusMessage(QStringLiteral("Light box: %1 layers, %2")
		.arg(layerCountSpin_->value())
		.arg(sceneCombo_->currentText()), 3000);
}
