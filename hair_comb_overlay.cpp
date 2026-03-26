// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "hair_comb_overlay.h"
#include "mainwindow.h"
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QSpinBox>
#include <QFormLayout>
#include <QtMath>

HairCombOverlay::HairCombOverlay(GeneratorOverlayHost *host, QWidget *canvasContainer, QWidget *parent)
	: GeneratorOverlay(host, canvasContainer, parent) {}

void HairCombOverlay::buildForm(QFormLayout *form) {
	totalWidthSpin_ = new QDoubleSpinBox(this);
	totalWidthSpin_->setRange(40.0, 120.0);
	totalWidthSpin_->setDecimals(1);
	totalWidthSpin_->setSuffix(QStringLiteral(" mm"));
	totalWidthSpin_->setToolTip(QStringLiteral("Total comb width including spine"));
	form->addRow(QStringLiteral("Width:"), totalWidthSpin_);

	decoHeightSpin_ = new QDoubleSpinBox(this);
	decoHeightSpin_->setRange(10.0, 60.0);
	decoHeightSpin_->setDecimals(1);
	decoHeightSpin_->setSuffix(QStringLiteral(" mm"));
	decoHeightSpin_->setToolTip(QStringLiteral("Height of the decorative top profile"));
	form->addRow(QStringLiteral("Deco height:"), decoHeightSpin_);

	teethCountSpin_ = new QSpinBox(this);
	teethCountSpin_->setRange(5, 30);
	teethCountSpin_->setToolTip(QStringLiteral("Number of comb teeth"));
	form->addRow(QStringLiteral("Teeth:"), teethCountSpin_);

	teethLengthSpin_ = new QDoubleSpinBox(this);
	teethLengthSpin_->setRange(15.0, 50.0);
	teethLengthSpin_->setDecimals(1);
	teethLengthSpin_->setSuffix(QStringLiteral(" mm"));
	teethLengthSpin_->setToolTip(QStringLiteral("Length of each tooth"));
	form->addRow(QStringLiteral("Teeth length:"), teethLengthSpin_);

	decoStyleCombo_ = new QComboBox(this);
	decoStyleCombo_->addItems({QStringLiteral("Scallop"), QStringLiteral("Arch"),
							   QStringLiteral("Floral"), QStringLiteral("Geometric"),
							   QStringLiteral("Crown")});
	decoStyleCombo_->setToolTip(QStringLiteral("Decorative profile along the top edge"));
	form->addRow(QStringLiteral("Top style:"), decoStyleCombo_);

	connect(totalWidthSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged), this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(decoHeightSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged), this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(teethCountSpin_, qOverload<int>(&QSpinBox::valueChanged), this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(teethLengthSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged), this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(decoStyleCombo_, qOverload<int>(&QComboBox::currentIndexChanged), this, &GeneratorOverlay::schedulePreviewUpdate);
}

void HairCombOverlay::loadSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	totalWidthSpin_->setValue(s.value(kb + "widthMm", 70.0).toDouble());
	decoHeightSpin_->setValue(s.value(kb + "decoHeightMm", 25.0).toDouble());
	teethCountSpin_->setValue(std::clamp(s.value(kb + "teethCount", 12).toInt(), 5, 30));
	teethLengthSpin_->setValue(s.value(kb + "teethLengthMm", 30.0).toDouble());
	decoStyleCombo_->setCurrentIndex(std::clamp(s.value(kb + "decoStyle", 0).toInt(), 0, 4));
}

void HairCombOverlay::saveSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	s.setValue(kb + "widthMm", totalWidthSpin_->value());
	s.setValue(kb + "decoHeightMm", decoHeightSpin_->value());
	s.setValue(kb + "teethCount", teethCountSpin_->value());
	s.setValue(kb + "teethLengthMm", teethLengthSpin_->value());
	s.setValue(kb + "decoStyle", decoStyleCombo_->currentIndex());
}

QVector<QPainterPath> HairCombOverlay::generatePreviewPaths() {
	const double w = totalWidthSpin_->value();
	const double decoH = decoHeightSpin_->value();
	const int nTeeth = teethCountSpin_->value();
	const double teethL = teethLengthSpin_->value();
	const int style = decoStyleCombo_->currentIndex();
	const double halfW = w / 2.0;
	const double spineY = 0;
	const double spineH = 3.0; // spine thickness

	QPainterPath path;

	// Decorative top profile
	path.moveTo(-halfW, spineY);
	switch (style) {
	case 0: { // Scallop
		const int scallops = 5;
		const double sw = w / scallops;
		for (int i = 0; i < scallops; ++i) {
			double x0 = -halfW + i * sw;
			double x1 = x0 + sw;
			double midX = (x0 + x1) / 2.0;
			path.quadTo(QPointF(midX, spineY - decoH), QPointF(x1, spineY));
		}
		break;
	}
	case 1: { // Arch
		path.cubicTo(QPointF(-halfW, spineY - decoH),
					 QPointF(halfW, spineY - decoH),
					 QPointF(halfW, spineY));
		break;
	}
	case 2: { // Floral — petal curves
		const int petals = 7;
		const double pw = w / petals;
		for (int i = 0; i < petals; ++i) {
			double x0 = -halfW + i * pw;
			double x1 = x0 + pw;
			double midX = (x0 + x1) / 2.0;
			double h = (i % 2 == 0) ? decoH : decoH * 0.6;
			path.quadTo(QPointF(midX, spineY - h), QPointF(x1, spineY));
		}
		break;
	}
	case 3: { // Geometric — zigzag
		const int peaks = 6;
		const double step = w / (peaks * 2);
		for (int i = 0; i < peaks * 2; ++i) {
			double x = -halfW + (i + 1) * step;
			double y = (i % 2 == 0) ? spineY - decoH : spineY;
			path.lineTo(x, y);
		}
		break;
	}
	case 4: { // Crown — peaked top
		const int peaks = 5;
		const double pw = w / (peaks * 2);
		for (int i = 0; i < peaks; ++i) {
			double bx = -halfW + i * 2 * pw + pw;
			path.lineTo(bx - pw * 0.3, spineY - decoH * 0.3);
			path.lineTo(bx, spineY - decoH);
			path.lineTo(bx + pw * 0.3, spineY - decoH * 0.3);
			if (i < peaks - 1) path.lineTo(bx + pw, spineY);
		}
		path.lineTo(halfW, spineY);
		break;
	}
	}

	// Close the spine rectangle
	path.lineTo(halfW, spineY + spineH);
	path.lineTo(-halfW, spineY + spineH);
	path.closeSubpath();

	// Teeth
	const double toothW = 1.2;
	const double gap = (w - nTeeth * toothW) / (nTeeth + 1);
	for (int i = 0; i < nTeeth; ++i) {
		double x = -halfW + gap + i * (toothW + gap);
		path.addRect(x, spineY + spineH, toothW, teethL);
	}

	if (path.isEmpty()) return {};
	return {centerInWorkArea(path)};
}

void HairCombOverlay::commitToCanvas() {
	auto *h = host();
	if (!h->hasStructuredDoc()) return;

	laserapp::SvgDocument before = h->currentDocument();
	laserapp::SvgDocument after = h->makeGeneratorBaseDoc();
	auto layers = h->ensureGenLayers(after, 1, QStringLiteral("HairComb"));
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

	h->pushGeneratorCommand(QStringLiteral("Generate Hair Comb"), before, after, newIndices);
	h->showStatusMessage(QStringLiteral("Hair comb created: %1 teeth, %2 top")
		.arg(teethCountSpin_->value())
		.arg(decoStyleCombo_->currentText()), 3000);
}
