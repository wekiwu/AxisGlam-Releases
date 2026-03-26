// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "night_light_overlay.h"
#include "mainwindow.h"
#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QtMath>

NightLightOverlay::NightLightOverlay(GeneratorOverlayHost *host, QWidget *canvasContainer, QWidget *parent)
	: GeneratorOverlay(host, canvasContainer, parent) {}

void NightLightOverlay::buildForm(QFormLayout *form) {
	widthSpin_ = new QDoubleSpinBox(this);
	widthSpin_->setRange(60.0, 200.0);
	widthSpin_->setDecimals(1);
	widthSpin_->setSuffix(QStringLiteral(" mm"));
	widthSpin_->setToolTip(QStringLiteral("Overall width of the night light"));
	form->addRow(QStringLiteral("Width:"), widthSpin_);

	heightSpin_ = new QDoubleSpinBox(this);
	heightSpin_->setRange(60.0, 200.0);
	heightSpin_->setDecimals(1);
	heightSpin_->setSuffix(QStringLiteral(" mm"));
	heightSpin_->setToolTip(QStringLiteral("Overall height of the night light"));
	form->addRow(QStringLiteral("Height:"), heightSpin_);

	shapeCombo_ = new QComboBox(this);
	shapeCombo_->addItems({QStringLiteral("Moon"), QStringLiteral("Star"),
						   QStringLiteral("Cloud"), QStringLiteral("Cat"),
						   QStringLiteral("House")});
	shapeCombo_->setToolTip(QStringLiteral("Outline shape of the night light"));
	form->addRow(QStringLiteral("Shape:"), shapeCombo_);

	cutoutCombo_ = new QComboBox(this);
	cutoutCombo_->addItems({QStringLiteral("Stars"), QStringLiteral("Dots"),
							QStringLiteral("Hearts"), QStringLiteral("Lines")});
	cutoutCombo_->setToolTip(QStringLiteral("Decorative cutout pattern"));
	form->addRow(QStringLiteral("Cutouts:"), cutoutCombo_);

	baseCheck_ = new QCheckBox(QStringLiteral("Include stand base"), this);
	baseCheck_->setToolTip(QStringLiteral("Generate a stand base for the night light"));
	form->addRow(baseCheck_);

	connect(widthSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged), this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(heightSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged), this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(shapeCombo_, qOverload<int>(&QComboBox::currentIndexChanged), this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(cutoutCombo_, qOverload<int>(&QComboBox::currentIndexChanged), this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(baseCheck_, &QCheckBox::toggled, this, &GeneratorOverlay::schedulePreviewUpdate);
}

void NightLightOverlay::loadSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	widthSpin_->setValue(s.value(kb + "widthMm", 100.0).toDouble());
	heightSpin_->setValue(s.value(kb + "heightMm", 100.0).toDouble());
	shapeCombo_->setCurrentIndex(std::clamp(s.value(kb + "shape", 0).toInt(), 0, 4));
	cutoutCombo_->setCurrentIndex(std::clamp(s.value(kb + "cutout", 0).toInt(), 0, 3));
	baseCheck_->setChecked(s.value(kb + "base", true).toBool());
}

void NightLightOverlay::saveSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	s.setValue(kb + "widthMm", widthSpin_->value());
	s.setValue(kb + "heightMm", heightSpin_->value());
	s.setValue(kb + "shape", shapeCombo_->currentIndex());
	s.setValue(kb + "cutout", cutoutCombo_->currentIndex());
	s.setValue(kb + "base", baseCheck_->isChecked());
}

static QPainterPath makeOutline(double w, double h, int shape) {
	QPainterPath p;
	double hw = w / 2.0, hh = h / 2.0;

	switch (shape) {
	case 0: { // Moon (crescent)
		p.addEllipse(QPointF(0, 0), hw, hh);
		// Subtract inner circle for crescent
		QPainterPath inner;
		inner.addEllipse(QPointF(hw * 0.35, -hh * 0.1), hw * 0.75, hh * 0.85);
		p = p.subtracted(inner);
		break;
	}
	case 1: { // Star (5-pointed)
		int nPts = 10;
		for (int i = 0; i < nPts; ++i) {
			double a = M_PI / 5.0 * i - M_PI / 2.0;
			double r = (i % 2 == 0) ? qMin(hw, hh) : qMin(hw, hh) * 0.4;
			QPointF pt(r * qCos(a), r * qSin(a));
			if (i == 0) p.moveTo(pt);
			else p.lineTo(pt);
		}
		p.closeSubpath();
		break;
	}
	case 2: { // Cloud
		p.addEllipse(QPointF(-hw * 0.3, 0), hw * 0.5, hh * 0.5);
		p.addEllipse(QPointF(0, -hh * 0.25), hw * 0.45, hh * 0.55);
		p.addEllipse(QPointF(hw * 0.3, 0), hw * 0.4, hh * 0.45);
		p.addRect(-hw * 0.5, 0, w, hh * 0.3);
		p = p.simplified();
		break;
	}
	case 3: { // Cat silhouette
		p.moveTo(-hw * 0.4, hh);           // Bottom left
		p.lineTo(-hw * 0.4, -hh * 0.2);    // Left body
		p.lineTo(-hw * 0.6, -hh * 0.8);    // Left ear tip
		p.lineTo(-hw * 0.2, -hh * 0.4);    // Ear inner
		p.lineTo(0, -hh * 0.5);            // Head top
		p.lineTo(hw * 0.2, -hh * 0.4);     // Right ear inner
		p.lineTo(hw * 0.6, -hh * 0.8);     // Right ear tip
		p.lineTo(hw * 0.4, -hh * 0.2);     // Right body
		p.lineTo(hw * 0.4, hh * 0.4);      // Right body lower
		// Tail
		p.cubicTo(hw * 0.8, hh * 0.3, hw * 0.9, hh * 0.7, hw * 0.5, hh);
		p.lineTo(-hw * 0.4, hh);
		p.closeSubpath();
		break;
	}
	case 4: { // House
		p.moveTo(-hw * 0.5, hh);           // Bottom left
		p.lineTo(-hw * 0.5, -hh * 0.1);    // Wall top left
		p.lineTo(0, -hh);                   // Roof peak
		p.lineTo(hw * 0.5, -hh * 0.1);     // Wall top right
		p.lineTo(hw * 0.5, hh);            // Bottom right
		p.closeSubpath();
		// Door cutout
		p.addRect(-hw * 0.12, hh * 0.3, hw * 0.24, hh * 0.7);
		// Window cutouts
		p.addRect(-hw * 0.35, hh * 0.0, hw * 0.18, hh * 0.2);
		p.addRect(hw * 0.17, hh * 0.0, hw * 0.18, hh * 0.2);
		break;
	}
	}

	return p;
}

static void addCutouts(QPainterPath &shape, double w, double h, int cutoutType) {
	int nx = qMax(2, static_cast<int>(w / 20.0));
	int ny = qMax(2, static_cast<int>(h / 20.0));
	double r = qMin(w / nx, h / ny) * 0.15;

	for (int ix = 0; ix < nx; ++ix) {
		for (int iy = 0; iy < ny; ++iy) {
			double cx = -w * 0.3 + (ix + 0.5) * (w * 0.6) / nx;
			double cy = -h * 0.3 + (iy + 0.5) * (h * 0.6) / ny;

			switch (cutoutType) {
			case 0: { // Stars
				QPainterPath star;
				for (int s = 0; s < 10; ++s) {
					double a = M_PI / 5.0 * s - M_PI / 2.0;
					double rr = (s % 2 == 0) ? r : r * 0.4;
					QPointF pt(cx + rr * qCos(a), cy + rr * qSin(a));
					if (s == 0) star.moveTo(pt);
					else star.lineTo(pt);
				}
				star.closeSubpath();
				shape.addPath(star);
				break;
			}
			case 1: // Dots
				shape.addEllipse(QPointF(cx, cy), r, r);
				break;
			case 2: { // Hearts
				QPainterPath heart;
				heart.moveTo(cx, cy + r * 0.8);
				heart.cubicTo(cx - r, cy, cx - r, cy - r * 0.6, cx, cy - r * 0.2);
				heart.cubicTo(cx + r, cy - r * 0.6, cx + r, cy, cx, cy + r * 0.8);
				shape.addPath(heart);
				break;
			}
			case 3: // Lines
				if (iy % 2 == 0) {
					shape.moveTo(cx - r, cy);
					shape.lineTo(cx + r, cy);
				}
				break;
			}
		}
	}
}

QVector<QPainterPath> NightLightOverlay::generatePreviewPaths() {
	const double w = widthSpin_->value();
	const double h = heightSpin_->value();
	const int shape = shapeCombo_->currentIndex();
	const int cutout = cutoutCombo_->currentIndex();
	const bool wantBase = baseCheck_->isChecked();

	QPainterPath combined;

	// Main shape outline
	QPainterPath outline = makeOutline(w, h, shape);
	addCutouts(outline, w, h, cutout);
	combined.addPath(outline);

	// LED slot at bottom center
	double slotW = 3.0;   // Material thickness
	double slotH = 15.0;
	combined.addRect(-slotW / 2.0, h / 2.0 - slotH, slotW, slotH);

	if (wantBase) {
		// Stand base below
		double baseW = w * 0.7;
		double baseH = 15.0;
		double baseY = h / 2.0 + 8.0;

		QPainterPath base;
		base.addRoundedRect(-baseW / 2.0, baseY, baseW, baseH, 3.0, 3.0);
		// Slot for panel to stand in
		base.addRect(-slotW / 2.0, baseY, slotW, baseH * 0.6);
		combined.addPath(base);
	}

	if (combined.isEmpty()) return {};
	return {centerInWorkArea(combined)};
}

void NightLightOverlay::commitToCanvas() {
	auto *h = host();
	if (!h->hasStructuredDoc()) return;

	laserapp::SvgDocument before = h->currentDocument();
	laserapp::SvgDocument after = h->makeGeneratorBaseDoc();
	auto layers = h->ensureGenLayers(after, 1, QStringLiteral("NightLight"));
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

	h->pushGeneratorCommand(QStringLiteral("Generate Night Light"), before, after, newIndices);
	h->showStatusMessage(QStringLiteral("Night light: %1 shape, %2 cutouts")
		.arg(shapeCombo_->currentText())
		.arg(cutoutCombo_->currentText()), 3000);
}
