// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "lantern_overlay.h"
#include "mainwindow.h"
#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QSpinBox>
#include <QFormLayout>
#include <QtMath>

LanternOverlay::LanternOverlay(GeneratorOverlayHost *host, QWidget *canvasContainer, QWidget *parent)
	: GeneratorOverlay(host, canvasContainer, parent) {}

void LanternOverlay::buildForm(QFormLayout *form) {
	widthSpin_ = new QDoubleSpinBox(this);
	widthSpin_->setRange(40.0, 200.0);
	widthSpin_->setDecimals(1);
	widthSpin_->setSuffix(QStringLiteral(" mm"));
	widthSpin_->setToolTip(QStringLiteral("Width of each lantern face"));
	form->addRow(QStringLiteral("Face width:"), widthSpin_);

	heightSpin_ = new QDoubleSpinBox(this);
	heightSpin_->setRange(60.0, 300.0);
	heightSpin_->setDecimals(1);
	heightSpin_->setSuffix(QStringLiteral(" mm"));
	heightSpin_->setToolTip(QStringLiteral("Overall lantern height"));
	form->addRow(QStringLiteral("Height:"), heightSpin_);

	sidesSpin_ = new QSpinBox(this);
	sidesSpin_->setRange(4, 8);
	sidesSpin_->setToolTip(QStringLiteral("Number of sides"));
	form->addRow(QStringLiteral("Sides:"), sidesSpin_);

	panelCombo_ = new QComboBox(this);
	panelCombo_->addItems({QStringLiteral("Arch Window"), QStringLiteral("Gothic"),
						   QStringLiteral("Moroccan"), QStringLiteral("Circles"),
						   QStringLiteral("Tree Silhouette")});
	panelCombo_->setToolTip(QStringLiteral("Decorative panel design"));
	form->addRow(QStringLiteral("Panel design:"), panelCombo_);

	handleCheck_ = new QCheckBox(QStringLiteral("Include handle"), this);
	handleCheck_->setToolTip(QStringLiteral("Add a carrying handle to the top"));
	form->addRow(handleCheck_);

	connect(widthSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged), this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(heightSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged), this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(sidesSpin_, qOverload<int>(&QSpinBox::valueChanged), this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(panelCombo_, qOverload<int>(&QComboBox::currentIndexChanged), this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(handleCheck_, &QCheckBox::toggled, this, &GeneratorOverlay::schedulePreviewUpdate);
}

void LanternOverlay::loadSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	widthSpin_->setValue(s.value(kb + "faceMm", 60.0).toDouble());
	heightSpin_->setValue(s.value(kb + "heightMm", 120.0).toDouble());
	sidesSpin_->setValue(std::clamp(s.value(kb + "sides", 4).toInt(), 4, 8));
	panelCombo_->setCurrentIndex(std::clamp(s.value(kb + "panel", 0).toInt(), 0, 4));
	handleCheck_->setChecked(s.value(kb + "handle", true).toBool());
}

void LanternOverlay::saveSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	s.setValue(kb + "faceMm", widthSpin_->value());
	s.setValue(kb + "heightMm", heightSpin_->value());
	s.setValue(kb + "sides", sidesSpin_->value());
	s.setValue(kb + "panel", panelCombo_->currentIndex());
	s.setValue(kb + "handle", handleCheck_->isChecked());
}

static void addPanelDesign(QPainterPath &p, double w, double h, int design) {
	double margin = w * 0.12;
	double iw = w - 2.0 * margin;
	double ih = h * 0.65;
	double ox = -iw / 2.0;
	double oy = -ih / 2.0;

	switch (design) {
	case 0: { // Arch window
		p.moveTo(ox, oy + ih);
		p.lineTo(ox, oy + iw / 2.0);
		p.arcTo(ox, oy, iw, iw, 180, -180);
		p.lineTo(ox + iw, oy + ih);
		p.closeSubpath();
		// Mullion
		p.moveTo(0, oy + iw / 2.0 * 0.3);
		p.lineTo(0, oy + ih);
		p.moveTo(ox, oy + ih * 0.5);
		p.lineTo(ox + iw, oy + ih * 0.5);
		break;
	}
	case 1: { // Gothic pointed arch
		double peakY = oy - ih * 0.15;
		p.moveTo(ox, oy + ih);
		p.lineTo(ox, oy + ih * 0.3);
		p.cubicTo(ox, peakY, 0, peakY - ih * 0.1, 0, peakY);
		p.cubicTo(0, peakY - ih * 0.1, ox + iw, peakY, ox + iw, oy + ih * 0.3);
		p.lineTo(ox + iw, oy + ih);
		p.closeSubpath();
		break;
	}
	case 2: { // Moroccan
		int nx = 2, ny = 3;
		double cw = iw / nx, ch = ih / ny;
		double r = qMin(cw, ch) * 0.35;
		for (int ix = 0; ix < nx; ++ix) {
			for (int iy = 0; iy < ny; ++iy) {
				double cx = ox + (ix + 0.5) * cw;
				double cy = oy + (iy + 0.5) * ch;
				QPainterPath arch;
				arch.moveTo(cx - r, cy + r);
				arch.lineTo(cx - r, cy);
				arch.cubicTo(cx - r, cy - r * 1.3, cx, cy - r * 1.5, cx, cy - r * 1.5);
				arch.cubicTo(cx, cy - r * 1.5, cx + r, cy - r * 1.3, cx + r, cy);
				arch.lineTo(cx + r, cy + r);
				arch.closeSubpath();
				p.addPath(arch);
			}
		}
		break;
	}
	case 3: { // Circles
		int nx = 3, ny = 4;
		double cw = iw / nx, ch = ih / ny;
		double r = qMin(cw, ch) * 0.35;
		for (int ix = 0; ix < nx; ++ix)
			for (int iy = 0; iy < ny; ++iy)
				p.addEllipse(QPointF(ox + (ix + 0.5) * cw, oy + (iy + 0.5) * ch), r, r);
		break;
	}
	case 4: { // Tree silhouette
		// Simple tree cutout
		double treeW = iw * 0.6;
		double treeH = ih * 0.7;
		double treeX = -treeW / 2.0;
		double treeY = oy + ih * 0.1;
		QPainterPath tree;
		tree.moveTo(0, treeY);
		tree.lineTo(treeX + treeW, treeY + treeH * 0.5);
		tree.lineTo(treeX + treeW * 0.7, treeY + treeH * 0.5);
		tree.lineTo(treeX + treeW * 0.9, treeY + treeH * 0.8);
		tree.lineTo(treeX + treeW * 0.6, treeY + treeH * 0.8);
		tree.lineTo(treeX + treeW * 0.6, treeY + treeH);
		tree.lineTo(treeX + treeW * 0.4, treeY + treeH);
		tree.lineTo(treeX + treeW * 0.4, treeY + treeH * 0.8);
		tree.lineTo(treeX + treeW * 0.1, treeY + treeH * 0.8);
		tree.lineTo(treeX + treeW * 0.3, treeY + treeH * 0.5);
		tree.lineTo(treeX, treeY + treeH * 0.5);
		tree.closeSubpath();
		p.addPath(tree);
		break;
	}
	}
}

QVector<QPainterPath> LanternOverlay::generatePreviewPaths() {
	const double faceW = widthSpin_->value();
	const double h = heightSpin_->value();
	const int nSides = sidesSpin_->value();
	const int design = panelCombo_->currentIndex();
	const bool wantHandle = handleCheck_->isChecked();

	const double spacing = 5.0;
	const double tabW = 4.0;

	QPainterPath combined;

	// Wall panels
	int cols = qMin(nSides, 4);
	for (int i = 0; i < nSides; ++i) {
		int col = i % cols;
		int row = i / cols;
		double cx = (col - (cols - 1) / 2.0) * (faceW + tabW + spacing);
		double cy = row * (h + spacing);

		QPainterPath panel;
		panel.addRect(-faceW / 2.0, -h / 2.0, faceW, h);
		// Assembly tab on right
		panel.addRect(faceW / 2.0, -h * 0.15, tabW, h * 0.3);

		addPanelDesign(panel, faceW, h, design);

		QTransform t;
		t.translate(cx, cy);
		combined.addPath(t.map(panel));
	}

	// Top and bottom polygons
	int wallRows = (nSides + cols - 1) / cols;
	double plateY = wallRows * (h + spacing) + faceW / 2.0;
	double apothem = faceW / 2.0;

	for (int plate = 0; plate < 2; ++plate) {
		double py = plateY + plate * (faceW + spacing);
		QPainterPath poly;
		for (int i = 0; i < nSides; ++i) {
			double a = 2.0 * M_PI * i / nSides - M_PI / 2.0;
			double r = apothem / qCos(M_PI / nSides);
			QPointF pt(r * qCos(a), py + r * qSin(a));
			if (i == 0) poly.moveTo(pt);
			else poly.lineTo(pt);
		}
		poly.closeSubpath();

		if (plate == 0) {
			// Top — ventilation holes
			double ventR = 2.5;
			for (int i = 0; i < nSides; ++i) {
				double a = 2.0 * M_PI * i / nSides;
				double vr = apothem * 0.5;
				poly.addEllipse(QPointF(vr * qCos(a), py + vr * qSin(a)), ventR, ventR);
			}
		}
		combined.addPath(poly);
	}

	if (wantHandle) {
		double handleY = plateY + 2.0 * (faceW + spacing);
		QPainterPath handle;
		double hw = faceW * 1.2, hh = faceW * 0.5;
		handle.moveTo(-hw / 2.0, handleY + hh);
		handle.lineTo(-hw / 2.0, handleY);
		handle.cubicTo(-hw / 2.0, handleY - hh * 0.5, hw / 2.0, handleY - hh * 0.5, hw / 2.0, handleY);
		handle.lineTo(hw / 2.0, handleY + hh);
		// Mounting slots
		handle.addRect(-hw * 0.3, handleY + hh - 3.0, 3.0, 3.0);
		handle.addRect(hw * 0.3 - 3.0, handleY + hh - 3.0, 3.0, 3.0);
		combined.addPath(handle);
	}

	if (combined.isEmpty()) return {};
	return {centerInWorkArea(combined)};
}

void LanternOverlay::commitToCanvas() {
	auto *h = host();
	if (!h->hasStructuredDoc()) return;

	laserapp::SvgDocument before = h->currentDocument();
	laserapp::SvgDocument after = h->makeGeneratorBaseDoc();
	auto layers = h->ensureGenLayers(after, 1, QStringLiteral("Lantern"));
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

	h->pushGeneratorCommand(QStringLiteral("Generate Lantern"), before, after, newIndices);
	h->showStatusMessage(QStringLiteral("Lantern: %1 sides, %2")
		.arg(sidesSpin_->value())
		.arg(panelCombo_->currentText()), 3000);
}
