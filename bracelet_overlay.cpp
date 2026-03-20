// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "bracelet_overlay.h"
#include "mainwindow.h"

#include <QComboBox>
#include <QCheckBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QtMath>

BraceletOverlay::BraceletOverlay(GeneratorOverlayHost *host, QWidget *canvasContainer, QWidget *parent)
	: GeneratorOverlay(host, canvasContainer, parent) {}

void BraceletOverlay::buildForm(QFormLayout *form) {
	lengthSpin_ = new QDoubleSpinBox(this);
	lengthSpin_->setRange(150.0, 250.0);
	lengthSpin_->setDecimals(1);
	lengthSpin_->setSuffix(QStringLiteral(" mm"));
	lengthSpin_->setToolTip(QStringLiteral("Wrist circumference"));
	form->addRow(QStringLiteral("Length:"), lengthSpin_);

	widthSpin_ = new QDoubleSpinBox(this);
	widthSpin_->setRange(8.0, 40.0);
	widthSpin_->setDecimals(1);
	widthSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Width:"), widthSpin_);

	styleCombo_ = new QComboBox(this);
	styleCombo_->addItems({QStringLiteral("Cuff"), QStringLiteral("Linked"),
						   QStringLiteral("Living Hinge")});
	form->addRow(QStringLiteral("Style:"), styleCombo_);

	patternCombo_ = new QComboBox(this);
	patternCombo_->addItems({QStringLiteral("None"), QStringLiteral("Geometric"),
							 QStringLiteral("Floral"), QStringLiteral("Wave")});
	form->addRow(QStringLiteral("Pattern:"), patternCombo_);

	claspHolesCheck_ = new QCheckBox(QStringLiteral("Add clasp holes"), this);
	form->addRow(QString(), claspHolesCheck_);

	for (auto *sb : {lengthSpin_, widthSpin_})
		connect(sb, qOverload<double>(&QDoubleSpinBox::valueChanged),
				this, &GeneratorOverlay::schedulePreviewUpdate);
	for (auto *cb : {styleCombo_, patternCombo_})
		connect(cb, qOverload<int>(&QComboBox::currentIndexChanged),
				this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(claspHolesCheck_, &QCheckBox::toggled,
			this, &GeneratorOverlay::schedulePreviewUpdate);
}

void BraceletOverlay::loadSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	lengthSpin_->setValue(s.value(kb + "lengthMm", 180.0).toDouble());
	widthSpin_->setValue(s.value(kb + "widthMm", 20.0).toDouble());
	styleCombo_->setCurrentIndex(std::clamp(s.value(kb + "style", 0).toInt(), 0, 2));
	patternCombo_->setCurrentIndex(std::clamp(s.value(kb + "pattern", 0).toInt(), 0, 3));
	claspHolesCheck_->setChecked(s.value(kb + "claspHoles", true).toBool());
}

void BraceletOverlay::saveSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	s.setValue(kb + "lengthMm", lengthSpin_->value());
	s.setValue(kb + "widthMm", widthSpin_->value());
	s.setValue(kb + "style", styleCombo_->currentIndex());
	s.setValue(kb + "pattern", patternCombo_->currentIndex());
	s.setValue(kb + "claspHoles", claspHolesCheck_->isChecked());
}

QVector<QPainterPath> BraceletOverlay::generatePreviewPaths() {
	const double len = lengthSpin_->value();
	const double w = widthSpin_->value();
	const int style = styleCombo_->currentIndex();
	const int pattern = patternCombo_->currentIndex();
	const bool clasp = claspHolesCheck_->isChecked();
	const double halfL = len / 2.0;
	const double halfW = w / 2.0;

	QPainterPath path;

	if (style == 0) {
		// Cuff: rounded rectangle flat band
		path.addRoundedRect(-halfL, -halfW, len, w, 3.0, 3.0);
	} else if (style == 1) {
		// Linked: chain of rounded rectangles
		const int links = qMax(3, static_cast<int>(len / (w * 1.5)));
		const double linkW = len / links;
		const double gap = linkW * 0.1;
		for (int i = 0; i < links; ++i) {
			double x = -halfL + i * linkW + gap / 2.0;
			path.addRoundedRect(x, -halfW, linkW - gap, w, 2.0, 2.0);
		}
	} else {
		// Living hinge: rectangle with hinge cuts
		path.addRoundedRect(-halfL, -halfW, len, w, 2.0, 2.0);
		// Add alternating hinge cuts
		const double cutSpacing = 3.0;
		const double cutLen = w * 0.7;
		bool even = true;
		for (double x = -halfL + 8.0; x < halfL - 8.0; x += cutSpacing) {
			double cy = even ? -halfW + (w - cutLen) / 2.0 : -halfW + (w - cutLen) / 2.0;
			double offset = even ? 0 : cutLen * 0.3;
			path.moveTo(x, -halfW + offset + 1.0);
			path.lineTo(x, -halfW + offset + cutLen - 1.0);
			even = !even;
		}
	}

	// Pattern overlay (engrave)
	if (pattern > 0 && style != 2) {
		QPainterPath deco;
		switch (pattern) {
		case 1: { // Geometric — diamonds
			const double step = w * 0.8;
			for (double x = -halfL + step; x < halfL - step / 2.0; x += step) {
				const double dh = halfW * 0.6;
				deco.moveTo(x, -dh);
				deco.lineTo(x + step / 2.0, 0);
				deco.lineTo(x, dh);
				deco.lineTo(x - step / 2.0, 0);
				deco.closeSubpath();
			}
			break;
		}
		case 2: { // Floral — small circles
			const double step = w * 1.0;
			const double cr = halfW * 0.3;
			for (double x = -halfL + step; x < halfL; x += step) {
				deco.addEllipse(QPointF(x, 0), cr, cr);
			}
			break;
		}
		case 3: { // Wave
			const int segs = 60;
			for (int i = 0; i <= segs; ++i) {
				double t = static_cast<double>(i) / segs;
				double x = -halfL + t * len;
				double y = halfW * 0.4 * qSin(t * 6.0 * M_PI);
				if (i == 0) deco.moveTo(x, y);
				else deco.lineTo(x, y);
			}
			break;
		}
		}
		path.addPath(deco);
	}

	// Clasp holes
	if (clasp) {
		const double hr = 1.5;
		path.addEllipse(QPointF(-halfL + 4.0, 0), hr, hr);
		path.addEllipse(QPointF(halfL - 4.0, 0), hr, hr);
	}

	if (path.isEmpty()) return {};
	return {centerInWorkArea(path)};
}

void BraceletOverlay::commitToCanvas() {
	auto *h = host();
	if (!h->hasStructuredDoc()) return;

	laserapp::SvgDocument before = h->currentDocument();
	laserapp::SvgDocument after = h->makeGeneratorBaseDoc();
	auto layers = h->ensureGenLayers(after, 2, QStringLiteral("Bracelet"));
	const QPointF delta = h->hostWorkAreaRect().center();
	QVector<int> newIndices;

	// Regenerate the path for commit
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

	h->pushGeneratorCommand(QStringLiteral("Generate Bracelet"), before, after, newIndices);
	h->showStatusMessage(QStringLiteral("Bracelet created: %1, %2×%3 mm")
		.arg(styleCombo_->currentText())
		.arg(lengthSpin_->value(), 0, 'f', 1)
		.arg(widthSpin_->value(), 0, 'f', 1), 3000);
}
