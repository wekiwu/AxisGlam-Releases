// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "geometric_star_overlay.h"
#include "mainwindow.h"
#include "main_helpers.h"

#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QSpinBox>
#include <QtMath>

GeometricStarOverlay::GeometricStarOverlay(GeneratorOverlayHost *host,
											QWidget *canvasContainer,
											QWidget *parent)
	: GeneratorOverlay(host, canvasContainer, parent) {}

QVector<QColor> GeometricStarOverlay::previewColors() const {
	if (modeCombo_ && modeCombo_->currentIndex() == 1)
		return {QColor(220, 180, 40, 220), QColor(200, 140, 30, 220)};
	return {QColor(220, 180, 40, 220)};
}

void GeometricStarOverlay::buildForm(QFormLayout *form) {
	pointsSpin_ = new QSpinBox(this);
	pointsSpin_->setRange(4, 12);
	form->addRow(QStringLiteral("Points:"), pointsSpin_);

	outerRadiusSpin_ = new QDoubleSpinBox(this);
	outerRadiusSpin_->setRange(20.0, 200.0);
	outerRadiusSpin_->setDecimals(1);
	outerRadiusSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Outer radius:"), outerRadiusSpin_);

	innerRatioSpin_ = new QDoubleSpinBox(this);
	innerRatioSpin_->setRange(0.2, 0.8);
	innerRatioSpin_->setDecimals(2);
	innerRatioSpin_->setSingleStep(0.05);
	innerRatioSpin_->setToolTip(QStringLiteral("Inner radius = outer × ratio (lower = sharper points)"));
	form->addRow(QStringLiteral("Inner ratio:"), innerRatioSpin_);

	modeCombo_ = new QComboBox(this);
	modeCombo_->addItems({QStringLiteral("Flat"), QStringLiteral("3D Interlocking")});
	form->addRow(QStringLiteral("Mode:"), modeCombo_);

	centerDecoCombo_ = new QComboBox(this);
	centerDecoCombo_->addItems({QStringLiteral("None"),
								QStringLiteral("Circle"),
								QStringLiteral("Small Star"),
								QStringLiteral("Snowflake")});
	form->addRow(QStringLiteral("Center cutout:"), centerDecoCombo_);

	centerSizeSpin_ = new QDoubleSpinBox(this);
	centerSizeSpin_->setRange(5.0, 50.0);
	centerSizeSpin_->setDecimals(1);
	centerSizeSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Cutout size:"), centerSizeSpin_);

	thicknessSpin_ = new QDoubleSpinBox(this);
	thicknessSpin_->setRange(1.0, 10.0);
	thicknessSpin_->setDecimals(1);
	thicknessSpin_->setSuffix(QStringLiteral(" mm"));
	thicknessSpin_->setToolTip(QStringLiteral("Material thickness for 3D slot width"));
	form->addRow(QStringLiteral("Material thick:"), thicknessSpin_);

	hangingHoleSpin_ = new QDoubleSpinBox(this);
	hangingHoleSpin_->setRange(0.0, 8.0);
	hangingHoleSpin_->setDecimals(1);
	hangingHoleSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Hanging hole:"), hangingHoleSpin_);

	connect(pointsSpin_, qOverload<int>(&QSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(outerRadiusSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(innerRatioSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(modeCombo_, qOverload<int>(&QComboBox::currentIndexChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(centerDecoCombo_, qOverload<int>(&QComboBox::currentIndexChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(centerSizeSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(thicknessSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(hangingHoleSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
}

void GeometricStarOverlay::loadSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	pointsSpin_->setValue(std::clamp(s.value(kb + QStringLiteral("points"), 5).toInt(), 4, 12));
	outerRadiusSpin_->setValue(s.value(kb + QStringLiteral("outerRadius"), 60.0).toDouble());
	innerRatioSpin_->setValue(s.value(kb + QStringLiteral("innerRatio"), 0.4).toDouble());
	modeCombo_->setCurrentIndex(std::clamp(s.value(kb + QStringLiteral("mode"), 0).toInt(), 0, 1));
	centerDecoCombo_->setCurrentIndex(std::clamp(s.value(kb + QStringLiteral("centerDeco"), 0).toInt(), 0, 3));
	centerSizeSpin_->setValue(s.value(kb + QStringLiteral("centerSize"), 15.0).toDouble());
	thicknessSpin_->setValue(s.value(kb + QStringLiteral("thickness"), 3.0).toDouble());
	hangingHoleSpin_->setValue(s.value(kb + QStringLiteral("hangingHole"), 3.0).toDouble());
}

void GeometricStarOverlay::saveSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	s.setValue(kb + QStringLiteral("points"), pointsSpin_->value());
	s.setValue(kb + QStringLiteral("outerRadius"), outerRadiusSpin_->value());
	s.setValue(kb + QStringLiteral("innerRatio"), innerRatioSpin_->value());
	s.setValue(kb + QStringLiteral("mode"), modeCombo_->currentIndex());
	s.setValue(kb + QStringLiteral("centerDeco"), centerDecoCombo_->currentIndex());
	s.setValue(kb + QStringLiteral("centerSize"), centerSizeSpin_->value());
	s.setValue(kb + QStringLiteral("thickness"), thicknessSpin_->value());
	s.setValue(kb + QStringLiteral("hangingHole"), hangingHoleSpin_->value());
}

QPainterPath GeometricStarOverlay::buildStarPolygon(double outerR, double innerR, int points) const {
	QPainterPath star;
	const int verts = points * 2;
	const double step = 2.0 * M_PI / verts;
	// Start at top (12 o'clock): angle = -PI/2
	for (int i = 0; i < verts; ++i) {
		const double angle = -M_PI / 2.0 + i * step;
		const double r = (i % 2 == 0) ? outerR : innerR;
		const double x = r * qCos(angle);
		const double y = r * qSin(angle);
		if (i == 0)
			star.moveTo(x, y);
		else
			star.lineTo(x, y);
	}
	star.closeSubpath();
	return star;
}

QPainterPath GeometricStarOverlay::buildCenterDecoration(double radius) const {
	const int deco = centerDecoCombo_->currentIndex();
	QPainterPath path;

	switch (deco) {
	case 1: // Circle
		path.addEllipse(QPointF(0, 0), radius, radius);
		break;
	case 2: { // Small 5-point star
		const double innerR = radius * 0.4;
		path = buildStarPolygon(radius, innerR, 5);
		break;
	}
	case 3: { // Snowflake — 6 arms with barbs
		const double armLen = radius;
		const double barbLen = radius * 0.35;
		const double barbPos = radius * 0.6;
		for (int i = 0; i < 6; ++i) {
			const double angle = -M_PI / 2.0 + i * M_PI / 3.0;
			const double ca = qCos(angle);
			const double sa = qSin(angle);

			// Main arm
			path.moveTo(0, 0);
			path.lineTo(armLen * ca, armLen * sa);

			// Two barbs at barbPos
			const double bx = barbPos * ca;
			const double by = barbPos * sa;
			for (int side = -1; side <= 1; side += 2) {
				const double barbAngle = angle + side * M_PI / 4.0;
				path.moveTo(bx, by);
				path.lineTo(bx + barbLen * qCos(barbAngle),
							by + barbLen * qSin(barbAngle));
			}
		}
		// Stroke the skeleton to give it width
		QPainterPathStroker stroker;
		stroker.setWidth(1.5);
		stroker.setCapStyle(Qt::RoundCap);
		stroker.setJoinStyle(Qt::RoundJoin);
		path = stroker.createStroke(path);
		break;
	}
	default:
		break;
	}
	return path;
}

void GeometricStarOverlay::buildPieces(QVector<QPainterPath> &pieces) const {
	const int points = pointsSpin_->value();
	const double outerR = outerRadiusSpin_->value();
	const double innerR = outerR * innerRatioSpin_->value();
	const bool is3D = modeCombo_->currentIndex() == 1;
	const double thickness = thicknessSpin_->value();
	const double holeDia = hangingHoleSpin_->value();
	const int deco = centerDecoCombo_->currentIndex();
	const double centerSize = centerSizeSpin_->value() * 0.5; // radius

	pieces.clear();

	auto makeStarPiece = [&](double slotFromAngle, double slotDepth) -> QPainterPath {
		QPainterPath star = buildStarPolygon(outerR, innerR, points);

		// Center decoration cutout
		if (deco > 0) {
			QPainterPath decoPath = buildCenterDecoration(centerSize);
			if (!decoPath.isEmpty())
				star = main_helpers::safeDiff(star, decoPath);
		}

		// Hanging hole at top
		if (holeDia > 0.5) {
			const double holeY = -(outerR - holeDia * 0.5 - 2.0);
			QPainterPath hole;
			hole.addEllipse(QPointF(0, holeY), holeDia * 0.5, holeDia * 0.5);
			star = main_helpers::safeDiff(star, hole);
		}

		// Slot for 3D interlocking
		if (is3D) {
			const double slotW = thickness + 0.2;
			const double hW = slotW * 0.5;
			const double ca = qCos(slotFromAngle);
			const double sa = qSin(slotFromAngle);

			// Slot from edge toward center
			QPainterPath slot;
			if (qAbs(slotFromAngle - (-M_PI / 2.0)) < 0.01) {
				// Vertical slot from top
				slot.addRect(-hW, -outerR, slotW, slotDepth);
			} else {
				// Vertical slot from bottom
				slot.addRect(-hW, outerR - slotDepth, slotW, slotDepth);
			}
			star = main_helpers::safeDiff(star, slot);
		}

		return star;
	};

	if (!is3D) {
		// Flat mode: single piece
		pieces.push_back(makeStarPiece(0, 0));
	} else {
		// 3D mode: two pieces with complementary slots
		const double slotDepth = outerR + 1.0; // extends past center
		QPainterPath piece1 = makeStarPiece(-M_PI / 2.0, slotDepth); // slot from top
		QPainterPath piece2 = makeStarPiece(M_PI / 2.0, slotDepth);  // slot from bottom

		// Offset piece2 to the right
		const double gap = 5.0;
		const QRectF b1 = piece1.boundingRect();
		const double offset = b1.width() + gap;
		piece2.translate(offset, 0);

		pieces.push_back(piece1);
		pieces.push_back(piece2);
	}
}

QVector<QPainterPath> GeometricStarOverlay::generatePreviewPaths() {
	QVector<QPainterPath> pieces;
	buildPieces(pieces);
	if (pieces.isEmpty()) return {};

	if (pieces.size() == 1)
		return {centerInWorkArea(pieces[0])};

	// 3D mode: center both pieces together
	QPainterPath combined;
	for (auto &p : pieces)
		combined.addPath(p);
	if (modeCombo_->currentIndex() == 1)
		return {centerInWorkArea(pieces[0]), centerInWorkArea(pieces[1])};
	return {centerInWorkArea(combined)};
}

void GeometricStarOverlay::commitToCanvas() {
	auto *h = host();
	if (!h->hasStructuredDoc()) return;

	QVector<QPainterPath> pieces;
	buildPieces(pieces);
	if (pieces.isEmpty()) return;

	const bool is3D = modeCombo_->currentIndex() == 1;
	const int layerCount = is3D ? 2 : 1;

	laserapp::SvgDocument before = h->currentDocument();
	laserapp::SvgDocument after = h->makeGeneratorBaseDoc();
	auto layers = h->ensureGenLayers(after, layerCount, QStringLiteral("Star"));

	const QRectF wa = h->hostWorkAreaRect();
	QVector<int> newIndices;

	for (int i = 0; i < pieces.size(); ++i) {
		const int layerIdx = layers[std::min(i, layerCount - 1)];
		const QRectF b = pieces[i].boundingRect();
		const QPointF delta(wa.center().x() - b.center().x(),
							wa.center().y() - b.center().y());

		laserapp::SvgShape s;
		s.type = laserapp::SvgShapeType::Path;
		s.layerIndex = layerIdx;
		s.path = pieces[i];
		s.translate = delta;
		s.style.stroke = after.layers[layerIdx].color;
		s.style.strokeWidth = 1.0;
		s.style.fillNone = true;
		s.outputEnabled = true;
		newIndices.push_back(after.shapes.size());
		after.shapes.push_back(std::move(s));
	}

	h->pushGeneratorCommand(QStringLiteral("Generate Geometric Star"), before, after, newIndices);
	h->showStatusMessage(QStringLiteral("Geometric star created: %1 points, %2 mm radius, %3")
		.arg(pointsSpin_->value())
		.arg(outerRadiusSpin_->value(), 0, 'f', 1)
		.arg(modeCombo_->currentText()), 3000);
}
