// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "flexure_spring_overlay.h"
#include "main_helpers.h"
#include "mainwindow.h"

#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QSpinBox>
#include <QtMath>

FlexureSpringOverlay::FlexureSpringOverlay(GeneratorOverlayHost *host,
											QWidget *canvasContainer,
											QWidget *parent)
	: GeneratorOverlay(host, canvasContainer, parent) {}

void FlexureSpringOverlay::buildForm(QFormLayout *form) {
	widthSpin_ = new QDoubleSpinBox(this);
	widthSpin_->setRange(10.0, 200.0);
	widthSpin_->setDecimals(1);
	widthSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Width:"), widthSpin_);

	heightSpin_ = new QDoubleSpinBox(this);
	heightSpin_->setRange(10.0, 300.0);
	heightSpin_->setDecimals(1);
	heightSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Height:"), heightSpin_);

	turnCountSpin_ = new QSpinBox(this);
	turnCountSpin_->setRange(2, 30);
	form->addRow(QStringLiteral("Turn count:"), turnCountSpin_);

	slotWidthSpin_ = new QDoubleSpinBox(this);
	slotWidthSpin_->setRange(0.5, 5.0);
	slotWidthSpin_->setDecimals(2);
	slotWidthSpin_->setSingleStep(0.1);
	slotWidthSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Slot width:"), slotWidthSpin_);

	patternCombo_ = new QComboBox(this);
	patternCombo_->addItems({QStringLiteral("Serpentine"),
							  QStringLiteral("Zigzag"),
							  QStringLiteral("Spiral")});
	form->addRow(QStringLiteral("Pattern:"), patternCombo_);

	endTabWidthSpin_ = new QDoubleSpinBox(this);
	endTabWidthSpin_->setRange(3.0, 30.0);
	endTabWidthSpin_->setDecimals(1);
	endTabWidthSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("End tab width:"), endTabWidthSpin_);

	connect(widthSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(heightSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(turnCountSpin_, qOverload<int>(&QSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(slotWidthSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(patternCombo_, qOverload<int>(&QComboBox::currentIndexChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(endTabWidthSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
}

void FlexureSpringOverlay::loadSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	widthSpin_->setValue(s.value(kb + QStringLiteral("widthMm"), 40.0).toDouble());
	heightSpin_->setValue(s.value(kb + QStringLiteral("heightMm"), 80.0).toDouble());
	turnCountSpin_->setValue(std::clamp(s.value(kb + QStringLiteral("turnCount"), 6).toInt(), 2, 30));
	slotWidthSpin_->setValue(s.value(kb + QStringLiteral("slotWidthMm"), 1.0).toDouble());
	patternCombo_->setCurrentIndex(
		std::clamp(s.value(kb + QStringLiteral("pattern"), 0).toInt(), 0, 2));
	endTabWidthSpin_->setValue(s.value(kb + QStringLiteral("endTabWidthMm"), 5.0).toDouble());
}

void FlexureSpringOverlay::saveSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	s.setValue(kb + QStringLiteral("widthMm"), widthSpin_->value());
	s.setValue(kb + QStringLiteral("heightMm"), heightSpin_->value());
	s.setValue(kb + QStringLiteral("turnCount"), turnCountSpin_->value());
	s.setValue(kb + QStringLiteral("slotWidthMm"), slotWidthSpin_->value());
	s.setValue(kb + QStringLiteral("pattern"), patternCombo_->currentIndex());
	s.setValue(kb + QStringLiteral("endTabWidthMm"), endTabWidthSpin_->value());
}

QPainterPath FlexureSpringOverlay::buildSpring() const {
	const double w = widthSpin_->value();
	const double h = heightSpin_->value();
	const int turns = turnCountSpin_->value();
	const double slotW = slotWidthSpin_->value();
	const int pattern = patternCombo_->currentIndex();
	const double tabH = endTabWidthSpin_->value();

	// The spring body is the area between the two end tabs
	const double bodyH = h - 2.0 * tabH;
	if (bodyH < turns * slotW * 2.0) return {};

	QPainterPath result;

	// Outer rectangle
	result.addRect(0.0, 0.0, w, h);

	if (pattern == 0) {
		// --- Serpentine ---
		// Alternating horizontal cuts from left and right edges,
		// leaving a narrow bridge on the opposite side.
		const double stripH = bodyH / turns;
		const double bridgeW = slotW; // bridge width on the side without a cut

		for (int i = 0; i < turns; ++i) {
			const double cutY = tabH + i * stripH + (stripH - slotW) / 2.0;
			QPainterPath cut;

			if (i % 2 == 0) {
				// Cut from the left edge, bridge on the right
				cut.addRect(0.0, cutY, w - bridgeW, slotW);
			} else {
				// Cut from the right edge, bridge on the left
				cut.addRect(bridgeW, cutY, w - bridgeW, slotW);
			}

			result = main_helpers::safeDiff(result, cut);
		}
	} else if (pattern == 1) {
		// --- Zigzag ---
		// Angled V-pattern cuts alternating from left and right
		const double stripH = bodyH / turns;
		const double bridgeW = slotW;
		const double halfSlot = slotW / 2.0;

		for (int i = 0; i < turns; ++i) {
			const double centerY = tabH + i * stripH + stripH / 2.0;
			QPainterPath cut;

			if (i % 2 == 0) {
				// V-cut from left edge, bridge on right
				// Angled line going from left to center-right, then back
				QPolygonF poly;
				poly << QPointF(0.0, centerY - halfSlot);
				poly << QPointF(w - bridgeW, centerY - stripH * 0.3 - halfSlot);
				poly << QPointF(w - bridgeW, centerY - stripH * 0.3 + halfSlot);
				poly << QPointF(0.0, centerY + halfSlot);
				poly << poly.first();
				cut.addPolygon(poly);
			} else {
				// V-cut from right edge, bridge on left
				QPolygonF poly;
				poly << QPointF(w, centerY - halfSlot);
				poly << QPointF(bridgeW, centerY - stripH * 0.3 - halfSlot);
				poly << QPointF(bridgeW, centerY - stripH * 0.3 + halfSlot);
				poly << QPointF(w, centerY + halfSlot);
				poly << poly.first();
				cut.addPolygon(poly);
			}

			result = main_helpers::safeDiff(result, cut);
		}
	} else {
		// --- Spiral ---
		// Concentric rectangular spiral cuts from outside to center
		const double bodyTop = tabH;
		const double bodyBottom = h - tabH;
		const double bodyWidth = w;
		const double bodyHeight = bodyBottom - bodyTop;

		// Number of concentric rings we can fit
		const double ringSpacing = slotW * 2.0; // material + gap per ring
		const int maxRings = static_cast<int>(qMin(bodyWidth, bodyHeight) / (2.0 * ringSpacing));
		const int rings = qMin(turns, maxRings);

		for (int r = 0; r < rings; ++r) {
			const double inset = slotW + r * ringSpacing;
			const double rx = inset;
			const double ry = bodyTop + inset;
			const double rw = bodyWidth - 2.0 * inset;
			const double rh = bodyHeight - 2.0 * inset;

			if (rw <= slotW * 2.0 || rh <= slotW * 2.0) break;

			// Create a rectangular ring (outer rect minus inner rect)
			// but with a gap on alternating sides to form a spiral path
			QPainterPath outerRect;
			outerRect.addRect(rx, ry, rw, rh);

			QPainterPath innerRect;
			innerRect.addRect(rx + slotW, ry + slotW, rw - 2.0 * slotW, rh - 2.0 * slotW);

			QPainterPath ring = main_helpers::safeDiff(outerRect, innerRect);

			// Cut a gap on alternating sides to connect rings
			QPainterPath gap;
			if (r % 2 == 0) {
				// Gap on the right side
				gap.addRect(rx + rw - slotW, ry + rh / 2.0 - slotW, slotW * 2.0, slotW * 2.0);
			} else {
				// Gap on the left side
				gap.addRect(rx - slotW, ry + rh / 2.0 - slotW, slotW * 2.0, slotW * 2.0);
			}

			ring = main_helpers::safeDiff(ring, gap);
			result = main_helpers::safeDiff(result, ring);
		}
	}

	return result;
}

QVector<QPainterPath> FlexureSpringOverlay::generatePreviewPaths() {
	QPainterPath pp = buildSpring();
	if (pp.isEmpty()) return {};
	return {centerInWorkArea(pp)};
}

void FlexureSpringOverlay::commitToCanvas() {
	auto *h = host();
	if (!h->hasStructuredDoc()) return;

	QPainterPath pp = buildSpring();
	if (pp.isEmpty()) return;

	laserapp::SvgDocument before = h->currentDocument();
	laserapp::SvgDocument after = h->makeGeneratorBaseDoc();
	const QVector<int> layers = h->ensureGenLayers(after, 1, QStringLiteral("FlexureSpring"));
	const int layerIdx = layers.isEmpty() ? 0 : layers[0];
	const QColor c = after.layers[layerIdx].color;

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

	const QStringList patternNames = {QStringLiteral("Serpentine"),
									   QStringLiteral("Zigzag"),
									   QStringLiteral("Spiral")};
	const QString patName = patternNames.value(patternCombo_->currentIndex(),
												QStringLiteral("Serpentine"));

	h->pushGeneratorCommand(QStringLiteral("Generate Flexure Spring"), before, after, newIndices);
	h->showStatusMessage(QStringLiteral("%1 flexure spring created: %2 x %3 mm, %4 turns")
		.arg(patName)
		.arg(widthSpin_->value(), 0, 'f', 1)
		.arg(heightSpin_->value(), 0, 'f', 1)
		.arg(turnCountSpin_->value()), 3000);
}
