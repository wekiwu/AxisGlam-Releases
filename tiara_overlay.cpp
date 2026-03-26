// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "tiara_overlay.h"
#include "mainwindow.h"
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QSpinBox>
#include <QFormLayout>
#include <QtMath>

TiaraOverlay::TiaraOverlay(GeneratorOverlayHost *host, QWidget *canvasContainer, QWidget *parent)
	: GeneratorOverlay(host, canvasContainer, parent) {}

void TiaraOverlay::buildForm(QFormLayout *form) {
	widthSpin_ = new QDoubleSpinBox(this);
	widthSpin_->setRange(100.0, 300.0);
	widthSpin_->setDecimals(1);
	widthSpin_->setSuffix(QStringLiteral(" mm"));
	widthSpin_->setToolTip(QStringLiteral("Total arc width"));
	form->addRow(QStringLiteral("Width:"), widthSpin_);

	heightSpin_ = new QDoubleSpinBox(this);
	heightSpin_->setRange(30.0, 120.0);
	heightSpin_->setDecimals(1);
	heightSpin_->setSuffix(QStringLiteral(" mm"));
	heightSpin_->setToolTip(QStringLiteral("Height of the tallest (center) peak"));
	form->addRow(QStringLiteral("Peak height:"), heightSpin_);

	peaksSpin_ = new QSpinBox(this);
	peaksSpin_->setRange(3, 11);
	peaksSpin_->setToolTip(QStringLiteral("Number of decorative peaks (odd recommended)"));
	form->addRow(QStringLiteral("Peaks:"), peaksSpin_);

	peakStyleCombo_ = new QComboBox(this);
	peakStyleCombo_->addItems({QStringLiteral("Pointed"), QStringLiteral("Rounded"),
							   QStringLiteral("Fleur-de-lis"), QStringLiteral("Gothic")});
	peakStyleCombo_->setToolTip(QStringLiteral("Shape of each crown peak"));
	form->addRow(QStringLiteral("Peak style:"), peakStyleCombo_);

	bandHeightSpin_ = new QDoubleSpinBox(this);
	bandHeightSpin_->setRange(8.0, 30.0);
	bandHeightSpin_->setDecimals(1);
	bandHeightSpin_->setSuffix(QStringLiteral(" mm"));
	bandHeightSpin_->setToolTip(QStringLiteral("Height of the head band base"));
	form->addRow(QStringLiteral("Band height:"), bandHeightSpin_);

	connect(widthSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged), this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(heightSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged), this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(peaksSpin_, qOverload<int>(&QSpinBox::valueChanged), this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(peakStyleCombo_, qOverload<int>(&QComboBox::currentIndexChanged), this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(bandHeightSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged), this, &GeneratorOverlay::schedulePreviewUpdate);
}

void TiaraOverlay::loadSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	widthSpin_->setValue(s.value(kb + "widthMm", 200.0).toDouble());
	heightSpin_->setValue(s.value(kb + "heightMm", 60.0).toDouble());
	peaksSpin_->setValue(std::clamp(s.value(kb + "peaks", 5).toInt(), 3, 11));
	peakStyleCombo_->setCurrentIndex(std::clamp(s.value(kb + "peakStyle", 0).toInt(), 0, 3));
	bandHeightSpin_->setValue(s.value(kb + "bandHeightMm", 15.0).toDouble());
}

void TiaraOverlay::saveSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	s.setValue(kb + "widthMm", widthSpin_->value());
	s.setValue(kb + "heightMm", heightSpin_->value());
	s.setValue(kb + "peaks", peaksSpin_->value());
	s.setValue(kb + "peakStyle", peakStyleCombo_->currentIndex());
	s.setValue(kb + "bandHeightMm", bandHeightSpin_->value());
}

QVector<QPainterPath> TiaraOverlay::generatePreviewPaths() {
	const double w = widthSpin_->value();
	const double peakH = heightSpin_->value();
	const int nPeaks = peaksSpin_->value();
	const int peakStyle = peakStyleCombo_->currentIndex();
	const double bandH = bandHeightSpin_->value();
	const double halfW = w / 2.0;

	QPainterPath path;

	// Crown profile: flat band at bottom, peaks on top
	const double peakW = w / (nPeaks * 2 - 1);

	path.moveTo(-halfW, 0); // bottom-left

	for (int i = 0; i < nPeaks; ++i) {
		double baseX = -halfW + i * 2 * peakW;
		double tipX = baseX + peakW;
		double nextX = tipX + peakW;

		// Height varies: center peak tallest, sides shorter
		double centerDist = qAbs(i - (nPeaks - 1) / 2.0) / ((nPeaks - 1) / 2.0);
		double h = peakH * (1.0 - centerDist * 0.3);

		switch (peakStyle) {
		case 0: // Pointed
			path.lineTo(baseX + peakW * 0.3, -bandH);
			path.lineTo(tipX, -bandH - h);
			path.lineTo(baseX + peakW * 1.7, -bandH);
			break;
		case 1: // Rounded
			path.lineTo(baseX + peakW * 0.2, -bandH);
			path.cubicTo(baseX + peakW * 0.5, -bandH - h,
						 baseX + peakW * 1.5, -bandH - h,
						 baseX + peakW * 1.8, -bandH);
			break;
		case 2: { // Fleur-de-lis
			double midH = h * 0.6;
			path.lineTo(baseX + peakW * 0.2, -bandH);
			// Side flourish
			path.cubicTo(baseX + peakW * 0.3, -bandH - midH,
						 baseX + peakW * 0.5, -bandH - midH,
						 baseX + peakW * 0.6, -bandH - midH * 0.7);
			// Center spike
			path.cubicTo(baseX + peakW * 0.8, -bandH - h * 0.9,
						 baseX + peakW * 1.2, -bandH - h * 0.9,
						 baseX + peakW * 1.4, -bandH - midH * 0.7);
			// Right flourish
			path.cubicTo(baseX + peakW * 1.5, -bandH - midH,
						 baseX + peakW * 1.7, -bandH - midH,
						 baseX + peakW * 1.8, -bandH);
			break;
		}
		case 3: { // Gothic (trefoil-topped)
			path.lineTo(baseX + peakW * 0.3, -bandH);
			path.lineTo(baseX + peakW * 0.4, -bandH - h * 0.6);
			// Trefoil arc
			double ty = -bandH - h;
			path.cubicTo(baseX + peakW * 0.5, ty - h * 0.15,
						 baseX + peakW * 1.0, ty,
						 tipX, ty + h * 0.1);
			path.cubicTo(baseX + peakW * 1.0, ty,
						 baseX + peakW * 1.5, ty - h * 0.15,
						 baseX + peakW * 1.6, -bandH - h * 0.6);
			path.lineTo(baseX + peakW * 1.7, -bandH);
			break;
		}
		}

		if (i < nPeaks - 1) {
			path.lineTo(nextX, 0); // valley
			path.lineTo(nextX, 0);
		}
	}

	path.lineTo(halfW, 0); // bottom-right
	path.lineTo(halfW, bandH); // bottom edge
	path.lineTo(-halfW, bandH);
	path.closeSubpath();

	// Sizing slots at ends
	const double slotW = 3.0;
	const double slotH = bandH * 0.6;
	path.addRect(-halfW + 3.0, bandH * 0.2, slotW, slotH);
	path.addRect(halfW - 3.0 - slotW, bandH * 0.2, slotW, slotH);

	if (path.isEmpty()) return {};
	return {centerInWorkArea(path)};
}

void TiaraOverlay::commitToCanvas() {
	auto *h = host();
	if (!h->hasStructuredDoc()) return;

	laserapp::SvgDocument before = h->currentDocument();
	laserapp::SvgDocument after = h->makeGeneratorBaseDoc();
	auto layers = h->ensureGenLayers(after, 1, QStringLiteral("Tiara"));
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

	h->pushGeneratorCommand(QStringLiteral("Generate Tiara"), before, after, newIndices);
	h->showStatusMessage(QStringLiteral("Tiara created: %1 peaks, %2 style")
		.arg(peaksSpin_->value())
		.arg(peakStyleCombo_->currentText()), 3000);
}
