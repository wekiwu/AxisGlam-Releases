// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "chandelier_overlay.h"
#include "mainwindow.h"
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QSpinBox>
#include <QFormLayout>
#include <QtMath>

ChandelierOverlay::ChandelierOverlay(GeneratorOverlayHost *host, QWidget *canvasContainer, QWidget *parent)
	: GeneratorOverlay(host, canvasContainer, parent) {}

void ChandelierOverlay::buildForm(QFormLayout *form) {
	diaSpin_ = new QDoubleSpinBox(this);
	diaSpin_->setRange(100.0, 500.0);
	diaSpin_->setDecimals(1);
	diaSpin_->setSuffix(QStringLiteral(" mm"));
	diaSpin_->setToolTip(QStringLiteral("Overall chandelier diameter"));
	form->addRow(QStringLiteral("Diameter:"), diaSpin_);

	armsSpin_ = new QSpinBox(this);
	armsSpin_->setRange(3, 12);
	armsSpin_->setToolTip(QStringLiteral("Number of chandelier arms"));
	form->addRow(QStringLiteral("Arms:"), armsSpin_);

	tiersSpin_ = new QSpinBox(this);
	tiersSpin_->setRange(1, 3);
	tiersSpin_->setToolTip(QStringLiteral("Number of vertical tiers"));
	form->addRow(QStringLiteral("Tiers:"), tiersSpin_);

	styleCombo_ = new QComboBox(this);
	styleCombo_->addItems({QStringLiteral("Classic"), QStringLiteral("Modern"),
						   QStringLiteral("Rustic"), QStringLiteral("Art Deco")});
	styleCombo_->setToolTip(QStringLiteral("Visual style of the chandelier"));
	form->addRow(QStringLiteral("Style:"), styleCombo_);

	connect(diaSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged), this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(armsSpin_, qOverload<int>(&QSpinBox::valueChanged), this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(tiersSpin_, qOverload<int>(&QSpinBox::valueChanged), this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(styleCombo_, qOverload<int>(&QComboBox::currentIndexChanged), this, &GeneratorOverlay::schedulePreviewUpdate);
}

void ChandelierOverlay::loadSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	diaSpin_->setValue(s.value(kb + "diaMm", 250.0).toDouble());
	armsSpin_->setValue(std::clamp(s.value(kb + "arms", 6).toInt(), 3, 12));
	tiersSpin_->setValue(std::clamp(s.value(kb + "tiers", 2).toInt(), 1, 3));
	styleCombo_->setCurrentIndex(std::clamp(s.value(kb + "style", 0).toInt(), 0, 3));
}

void ChandelierOverlay::saveSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	s.setValue(kb + "diaMm", diaSpin_->value());
	s.setValue(kb + "arms", armsSpin_->value());
	s.setValue(kb + "tiers", tiersSpin_->value());
	s.setValue(kb + "style", styleCombo_->currentIndex());
}

QVector<QPainterPath> ChandelierOverlay::generatePreviewPaths() {
	const double dia = diaSpin_->value();
	const int nArms = armsSpin_->value();
	const int nTiers = tiersSpin_->value();
	const int style = styleCombo_->currentIndex();

	const double spacing = 6.0;
	const double slotW = 3.0;

	QPainterPath combined;

	// Center disc(s) - one per tier, stacked in layout
	for (int tier = 0; tier < nTiers; ++tier) {
		double r = (dia / 2.0) * (1.0 - tier * 0.3);
		double cy = tier * (dia * 0.4 + spacing);

		QPainterPath disc;
		disc.addEllipse(QPointF(0, cy), r, r);

		// Center hole for hanging
		disc.addEllipse(QPointF(0, cy), 3.0, 3.0);

		// Arm slots around the perimeter
		for (int i = 0; i < nArms; ++i) {
			double a = 2.0 * M_PI * i / nArms;
			double sx = (r - slotW) * qCos(a);
			double sy = cy + (r - slotW) * qSin(a);
			QPainterPath slot;
			slot.addRect(-slotW / 2.0, -slotW * 2, slotW, slotW * 4);
			QTransform st;
			st.translate(sx, sy);
			st.rotateRadians(a);
			disc.addPath(st.map(slot));
		}

		// Decorative cutouts based on style
		if (style == 0) { // Classic - radial filigree holes
			int nHoles = nArms * 2;
			double hr = r * 0.5;
			for (int i = 0; i < nHoles; ++i) {
				double a = 2.0 * M_PI * i / nHoles;
				disc.addEllipse(QPointF(hr * qCos(a), cy + hr * qSin(a)), r * 0.08, r * 0.08);
			}
		} else if (style == 1) { // Modern - geometric cutouts
			int nCuts = nArms;
			for (int i = 0; i < nCuts; ++i) {
				double a = 2.0 * M_PI * i / nCuts + M_PI / nCuts;
				double cr = r * 0.55;
				double csz = r * 0.15;
				QPainterPath sq;
				sq.addRect(-csz, -csz, csz * 2, csz * 2);
				QTransform ct;
				ct.translate(cr * qCos(a), cy + cr * qSin(a));
				ct.rotateRadians(a);
				disc.addPath(ct.map(sq));
			}
		} else if (style == 2) { // Rustic - nothing extra (solid)
			// Minimal
		} else if (style == 3) { // Art Deco - fan cutouts
			for (int i = 0; i < nArms; ++i) {
				double a1 = 2.0 * M_PI * i / nArms + 0.1;
				double a2 = 2.0 * M_PI * (i + 0.5) / nArms - 0.1;
				double r1 = r * 0.3, r2 = r * 0.7;
				QPainterPath fan;
				fan.moveTo(r1 * qCos(a1), cy + r1 * qSin(a1));
				fan.lineTo(r2 * qCos(a1), cy + r2 * qSin(a1));
				fan.lineTo(r2 * qCos(a2), cy + r2 * qSin(a2));
				fan.lineTo(r1 * qCos(a2), cy + r1 * qSin(a2));
				fan.closeSubpath();
				disc.addPath(fan);
			}
		}

		combined.addPath(disc);
	}

	// Arm pieces - laid out to the right of discs
	double armLen = dia / 2.0 * 0.8;
	double armW = 12.0;
	double armOX = dia / 2.0 + spacing + armLen / 2.0;

	for (int i = 0; i < nArms; ++i) {
		int col = i % 4;
		int row = i / 4;
		double ax = armOX + col * (armLen + spacing);
		double ay = row * (armW * 2 + spacing);

		QPainterPath arm;
		switch (style) {
		case 0: // Classic - curved
			arm.moveTo(-armLen / 2.0, -armW / 2.0);
			arm.cubicTo(-armLen / 4.0, -armW, armLen / 4.0, -armW, armLen / 2.0, -armW / 2.0);
			arm.lineTo(armLen / 2.0, armW / 2.0);
			arm.cubicTo(armLen / 4.0, armW, -armLen / 4.0, armW, -armLen / 2.0, armW / 2.0);
			arm.closeSubpath();
			break;
		case 1: // Modern - straight
			arm.addRect(-armLen / 2.0, -armW / 2.0, armLen, armW);
			break;
		case 2: // Rustic - tapered
			arm.moveTo(-armLen / 2.0, -armW * 0.7);
			arm.lineTo(armLen / 2.0, -armW / 2.0);
			arm.lineTo(armLen / 2.0, armW / 2.0);
			arm.lineTo(-armLen / 2.0, armW * 0.7);
			arm.closeSubpath();
			break;
		case 3: // Art Deco - stepped
			arm.moveTo(-armLen / 2.0, -armW * 0.3);
			arm.lineTo(-armLen / 4.0, -armW * 0.3);
			arm.lineTo(-armLen / 4.0, -armW / 2.0);
			arm.lineTo(armLen / 4.0, -armW / 2.0);
			arm.lineTo(armLen / 4.0, -armW * 0.3);
			arm.lineTo(armLen / 2.0, -armW * 0.3);
			arm.lineTo(armLen / 2.0, armW * 0.3);
			arm.lineTo(armLen / 4.0, armW * 0.3);
			arm.lineTo(armLen / 4.0, armW / 2.0);
			arm.lineTo(-armLen / 4.0, armW / 2.0);
			arm.lineTo(-armLen / 4.0, armW * 0.3);
			arm.lineTo(-armLen / 2.0, armW * 0.3);
			arm.closeSubpath();
			break;
		}

		// Assembly tab slot at inner end
		arm.addRect(-armLen / 2.0, -slotW / 2.0, slotW * 3, slotW);
		// Light holder hole at outer end
		arm.addEllipse(QPointF(armLen / 2.0 - armW / 2.0, 0), armW * 0.25, armW * 0.25);

		QTransform t;
		t.translate(ax, ay);
		combined.addPath(t.map(arm));
	}

	if (combined.isEmpty()) return {};
	return {centerInWorkArea(combined)};
}

void ChandelierOverlay::commitToCanvas() {
	auto *h = host();
	if (!h->hasStructuredDoc()) return;

	laserapp::SvgDocument before = h->currentDocument();
	laserapp::SvgDocument after = h->makeGeneratorBaseDoc();
	auto layers = h->ensureGenLayers(after, 1, QStringLiteral("Chandelier"));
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

	h->pushGeneratorCommand(QStringLiteral("Generate Chandelier"), before, after, newIndices);
	h->showStatusMessage(QStringLiteral("Chandelier: %1 arms, %2 tiers")
		.arg(armsSpin_->value())
		.arg(tiersSpin_->value()), 3000);
}
