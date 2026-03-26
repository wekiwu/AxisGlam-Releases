// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "ring_overlay.h"
#include "mainwindow.h"

#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QtMath>

RingOverlay::RingOverlay(GeneratorOverlayHost *host,
						  QWidget *canvasContainer,
						  QWidget *parent)
	: GeneratorOverlay(host, canvasContainer, parent) {}

void RingOverlay::buildForm(QFormLayout *form) {
	innerDiaSpin_ = new QDoubleSpinBox(this);
	innerDiaSpin_->setRange(14.0, 24.0);
	innerDiaSpin_->setDecimals(1);
	innerDiaSpin_->setSuffix(QStringLiteral(" mm"));
	innerDiaSpin_->setToolTip(QStringLiteral("Inner diameter (finger size)"));
	form->addRow(QStringLiteral("Inner Ø:"), innerDiaSpin_);

	widthSpin_ = new QDoubleSpinBox(this);
	widthSpin_->setRange(3.0, 15.0);
	widthSpin_->setDecimals(1);
	widthSpin_->setSuffix(QStringLiteral(" mm"));
	widthSpin_->setToolTip(QStringLiteral("Width of the ring band"));
	form->addRow(QStringLiteral("Band width:"), widthSpin_);

	patternCombo_ = new QComboBox(this);
	patternCombo_->addItems({QStringLiteral("Plain"), QStringLiteral("Celtic"),
							 QStringLiteral("Wave"), QStringLiteral("Diamond"),
							 QStringLiteral("Dots")});
	patternCombo_->setToolTip(QStringLiteral("Engrave pattern on the band surface"));
	form->addRow(QStringLiteral("Pattern:"), patternCombo_);

	connect(innerDiaSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(widthSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(patternCombo_, qOverload<int>(&QComboBox::currentIndexChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
}

void RingOverlay::loadSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	innerDiaSpin_->setValue(s.value(kb + "innerDiaMm", 18.0).toDouble());
	widthSpin_->setValue(s.value(kb + "widthMm", 6.0).toDouble());
	patternCombo_->setCurrentIndex(std::clamp(s.value(kb + "pattern", 0).toInt(), 0, 4));
}

void RingOverlay::saveSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	s.setValue(kb + "innerDiaMm", innerDiaSpin_->value());
	s.setValue(kb + "widthMm", widthSpin_->value());
	s.setValue(kb + "pattern", patternCombo_->currentIndex());
}

QVector<QPainterPath> RingOverlay::generatePreviewPaths() {
	const double innerR = innerDiaSpin_->value() / 2.0;
	const double outerR = innerR + widthSpin_->value();
	const int pattern = patternCombo_->currentIndex();

	QPainterPath ring;
	ring.addEllipse(QPointF(0, 0), outerR, outerR);
	QPainterPath hole;
	hole.addEllipse(QPointF(0, 0), innerR, innerR);
	ring = ring.subtracted(hole);

	// Band pattern (engrave)
	if (pattern > 0) {
		const double midR = (innerR + outerR) / 2.0;
		const double bandHalf = widthSpin_->value() / 2.0 * 0.6;
		QPainterPath deco;

		switch (pattern) {
		case 1: { // Celtic interlace — simplified sine weave
			const int segs = 60;
			const double freq = 6.0;
			for (int strand = 0; strand < 2; ++strand) {
				const double phase = strand * M_PI;
				QPainterPath wave;
				for (int i = 0; i <= segs; ++i) {
					const double t = 2.0 * M_PI * i / segs;
					const double osc = bandHalf * 0.4 * qSin(freq * t + phase);
					const double cr = midR + osc;
					const QPointF pt(cr * qCos(t), cr * qSin(t));
					if (i == 0) wave.moveTo(pt);
					else wave.lineTo(pt);
				}
				deco.addPath(wave);
			}
			break;
		}
		case 2: { // Wave — single sine
			const int segs = 80;
			for (int i = 0; i <= segs; ++i) {
				const double t = 2.0 * M_PI * i / segs;
				const double osc = bandHalf * 0.5 * qSin(8.0 * t);
				const double cr = midR + osc;
				const QPointF pt(cr * qCos(t), cr * qSin(t));
				if (i == 0) deco.moveTo(pt);
				else deco.lineTo(pt);
			}
			break;
		}
		case 3: { // Diamond repeats
			const int count = 8;
			for (int i = 0; i < count; ++i) {
				const double a = 2.0 * M_PI * i / count;
				const double da = M_PI / count * 0.7;
				deco.moveTo(midR * qCos(a - da), midR * qSin(a - da));
				deco.lineTo((midR + bandHalf * 0.4) * qCos(a), (midR + bandHalf * 0.4) * qSin(a));
				deco.lineTo(midR * qCos(a + da), midR * qSin(a + da));
				deco.lineTo((midR - bandHalf * 0.4) * qCos(a), (midR - bandHalf * 0.4) * qSin(a));
				deco.closeSubpath();
			}
			break;
		}
		case 4: { // Dots
			const int count = 12;
			const double dotR = bandHalf * 0.25;
			for (int i = 0; i < count; ++i) {
				const double a = 2.0 * M_PI * i / count;
				deco.addEllipse(QPointF(midR * qCos(a), midR * qSin(a)), dotR, dotR);
			}
			break;
		}
		}
		ring.addPath(deco);
	}

	if (ring.isEmpty()) return {};
	return {centerInWorkArea(ring)};
}

void RingOverlay::commitToCanvas() {
	auto *h = host();
	if (!h->hasStructuredDoc()) return;

	laserapp::SvgDocument before = h->currentDocument();
	laserapp::SvgDocument after = h->makeGeneratorBaseDoc();
	auto layers = h->ensureGenLayers(after, 2, QStringLiteral("Ring"));
	const QPointF delta = h->hostWorkAreaRect().center();
	QVector<int> newIndices;

	const double innerR = innerDiaSpin_->value() / 2.0;
	const double outerR = innerR + widthSpin_->value();

	// Cut layer: outer + inner circles
	QPainterPath cutPath;
	cutPath.addEllipse(QPointF(0, 0), outerR, outerR);
	cutPath.addEllipse(QPointF(0, 0), innerR, innerR);

	laserapp::SvgShape cut;
	cut.type = laserapp::SvgShapeType::Path;
	cut.layerIndex = layers[0];
	cut.path = cutPath;
	cut.translate = delta;
	cut.style.stroke = after.layers[layers[0]].color;
	cut.style.fillNone = true;
	newIndices.push_back(after.shapes.size());
	after.shapes.push_back(std::move(cut));

	// Engrave layer: band pattern
	const int pattern = patternCombo_->currentIndex();
	if (pattern > 0) {
		const double midR = (innerR + outerR) / 2.0;
		const double bandHalf = widthSpin_->value() / 2.0 * 0.6;
		QPainterPath engravePath;

		switch (pattern) {
		case 1: { // Celtic interlace
			const int segs = 60;
			const double freq = 6.0;
			for (int strand = 0; strand < 2; ++strand) {
				const double phase = strand * M_PI;
				QPainterPath wave;
				for (int i = 0; i <= segs; ++i) {
					const double t = 2.0 * M_PI * i / segs;
					const double osc = bandHalf * 0.4 * qSin(freq * t + phase);
					const double cr = midR + osc;
					const QPointF pt(cr * qCos(t), cr * qSin(t));
					if (i == 0) wave.moveTo(pt);
					else wave.lineTo(pt);
				}
				engravePath.addPath(wave);
			}
			break;
		}
		case 2: { // Wave
			const int segs = 80;
			for (int i = 0; i <= segs; ++i) {
				const double t = 2.0 * M_PI * i / segs;
				const double osc = bandHalf * 0.5 * qSin(8.0 * t);
				const double cr = midR + osc;
				const QPointF pt(cr * qCos(t), cr * qSin(t));
				if (i == 0) engravePath.moveTo(pt);
				else engravePath.lineTo(pt);
			}
			break;
		}
		case 3: { // Diamond repeats
			const int count = 8;
			for (int i = 0; i < count; ++i) {
				const double a = 2.0 * M_PI * i / count;
				const double da = M_PI / count * 0.7;
				engravePath.moveTo(midR * qCos(a - da), midR * qSin(a - da));
				engravePath.lineTo((midR + bandHalf * 0.4) * qCos(a), (midR + bandHalf * 0.4) * qSin(a));
				engravePath.lineTo(midR * qCos(a + da), midR * qSin(a + da));
				engravePath.lineTo((midR - bandHalf * 0.4) * qCos(a), (midR - bandHalf * 0.4) * qSin(a));
				engravePath.closeSubpath();
			}
			break;
		}
		case 4: { // Dots
			const int count = 12;
			const double dotR = bandHalf * 0.25;
			for (int i = 0; i < count; ++i) {
				const double a = 2.0 * M_PI * i / count;
				engravePath.addEllipse(QPointF(midR * qCos(a), midR * qSin(a)), dotR, dotR);
			}
			break;
		}
		}

		if (!engravePath.isEmpty()) {
			laserapp::SvgShape eng;
			eng.type = laserapp::SvgShapeType::Path;
			eng.layerIndex = layers[1];
			eng.path = engravePath;
			eng.translate = delta;
			eng.style.stroke = after.layers[layers[1]].color;
			eng.style.fillNone = true;
			newIndices.push_back(after.shapes.size());
			after.shapes.push_back(std::move(eng));
		}
	}

	h->pushGeneratorCommand(QStringLiteral("Generate Ring"), before, after, newIndices);
	h->showStatusMessage(QStringLiteral("Ring created: Ø%1 mm, %2 mm band, %3")
		.arg(innerDiaSpin_->value(), 0, 'f', 1)
		.arg(widthSpin_->value(), 0, 'f', 1)
		.arg(patternCombo_->currentText()), 3000);
}
