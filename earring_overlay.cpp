// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "earring_overlay.h"
#include "mainwindow.h"

#include <QComboBox>
#include <QCheckBox>
#include <QDoubleSpinBox>
#include <QSpinBox>
#include <QFormLayout>
#include <QtMath>

EarringOverlay::EarringOverlay(GeneratorOverlayHost *host,
								QWidget *canvasContainer,
								QWidget *parent)
	: GeneratorOverlay(host, canvasContainer, parent) {}

void EarringOverlay::buildForm(QFormLayout *form) {
	styleCombo_ = new QComboBox(this);
	styleCombo_->addItems({QStringLiteral("Teardrop"), QStringLiteral("Geometric"),
						   QStringLiteral("Hoop"), QStringLiteral("Leaf"),
						   QStringLiteral("Chandelier")});
	styleCombo_->setToolTip(QStringLiteral("Earring outline shape"));
	form->addRow(QStringLiteral("Style:"), styleCombo_);

	widthSpin_ = new QDoubleSpinBox(this);
	widthSpin_->setRange(10.0, 80.0);
	widthSpin_->setDecimals(1);
	widthSpin_->setSuffix(QStringLiteral(" mm"));
	widthSpin_->setToolTip(QStringLiteral("Earring width at widest point"));
	form->addRow(QStringLiteral("Width:"), widthSpin_);

	heightSpin_ = new QDoubleSpinBox(this);
	heightSpin_->setRange(15.0, 120.0);
	heightSpin_->setDecimals(1);
	heightSpin_->setSuffix(QStringLiteral(" mm"));
	heightSpin_->setToolTip(QStringLiteral("Earring height including dangle"));
	form->addRow(QStringLiteral("Height:"), heightSpin_);

	hookHoleSpin_ = new QDoubleSpinBox(this);
	hookHoleSpin_->setRange(1.0, 5.0);
	hookHoleSpin_->setDecimals(1);
	hookHoleSpin_->setSuffix(QStringLiteral(" mm"));
	hookHoleSpin_->setToolTip(QStringLiteral("Hole for earring hook or jump ring"));
	form->addRow(QStringLiteral("Hook hole Ø:"), hookHoleSpin_);

	symmetrySpin_ = new QSpinBox(this);
	symmetrySpin_->setRange(1, 12);
	symmetrySpin_->setToolTip(QStringLiteral("Rotational symmetry order (affects geometric styles)"));
	form->addRow(QStringLiteral("Symmetry:"), symmetrySpin_);

	patternCombo_ = new QComboBox(this);
	patternCombo_->addItems({QStringLiteral("None"), QStringLiteral("Filigree"),
							 QStringLiteral("Cutouts"), QStringLiteral("Lattice")});
	patternCombo_->setToolTip(QStringLiteral("Interior decorative pattern"));
	form->addRow(QStringLiteral("Pattern:"), patternCombo_);

	mirrorPairCheck_ = new QCheckBox(QStringLiteral("Generate mirror pair"), this);
	mirrorPairCheck_->setToolTip(QStringLiteral("Create left and right mirrored earrings side by side"));
	form->addRow(QString(), mirrorPairCheck_);

	for (auto *sb : {widthSpin_, heightSpin_, hookHoleSpin_})
		connect(sb, qOverload<double>(&QDoubleSpinBox::valueChanged),
				this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(symmetrySpin_, qOverload<int>(&QSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	for (auto *cb : {styleCombo_, patternCombo_})
		connect(cb, qOverload<int>(&QComboBox::currentIndexChanged),
				this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(mirrorPairCheck_, &QCheckBox::toggled,
			this, &GeneratorOverlay::schedulePreviewUpdate);
}

void EarringOverlay::loadSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	styleCombo_->setCurrentIndex(std::clamp(s.value(kb + "style", 0).toInt(), 0, 4));
	widthSpin_->setValue(s.value(kb + "widthMm", 25.0).toDouble());
	heightSpin_->setValue(s.value(kb + "heightMm", 45.0).toDouble());
	hookHoleSpin_->setValue(s.value(kb + "hookHoleMm", 2.0).toDouble());
	symmetrySpin_->setValue(std::clamp(s.value(kb + "symmetry", 1).toInt(), 1, 12));
	patternCombo_->setCurrentIndex(std::clamp(s.value(kb + "pattern", 0).toInt(), 0, 3));
	mirrorPairCheck_->setChecked(s.value(kb + "mirrorPair", true).toBool());
}

void EarringOverlay::saveSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	s.setValue(kb + "style", styleCombo_->currentIndex());
	s.setValue(kb + "widthMm", widthSpin_->value());
	s.setValue(kb + "heightMm", heightSpin_->value());
	s.setValue(kb + "hookHoleMm", hookHoleSpin_->value());
	s.setValue(kb + "symmetry", symmetrySpin_->value());
	s.setValue(kb + "pattern", patternCombo_->currentIndex());
	s.setValue(kb + "mirrorPair", mirrorPairCheck_->isChecked());
}

QPainterPath EarringOverlay::buildEarringPath() const {
	const double w = widthSpin_->value();
	const double h = heightSpin_->value();
	const double hookR = hookHoleSpin_->value() / 2.0;
	const int style = styleCombo_->currentIndex();
	const int pattern = patternCombo_->currentIndex();
	const int sym = symmetrySpin_->value();

	QPainterPath outline;

	switch (style) {
	case 0: { // Teardrop
		outline.moveTo(0, -h / 2.0);
		outline.cubicTo(-w / 2.0, -h / 4.0, -w / 2.0, h / 4.0, 0, h / 2.0);
		outline.cubicTo(w / 2.0, h / 4.0, w / 2.0, -h / 4.0, 0, -h / 2.0);
		outline.closeSubpath();
		break;
	}
	case 1: { // Geometric (diamond-like polygon)
		const int sides = qMax(3, sym + 2);
		const double rx = w / 2.0;
		const double ry = h / 2.0;
		for (int i = 0; i < sides; ++i) {
			const double a = 2.0 * M_PI * i / sides - M_PI / 2.0;
			const QPointF pt(rx * qCos(a), ry * qSin(a));
			if (i == 0) outline.moveTo(pt);
			else outline.lineTo(pt);
		}
		outline.closeSubpath();
		break;
	}
	case 2: { // Hoop
		const double outerR = qMin(w, h) / 2.0;
		const double innerR = outerR * 0.7;
		outline.addEllipse(QPointF(0, 0), outerR, outerR);
		QPainterPath inner;
		inner.addEllipse(QPointF(0, 0), innerR, innerR);
		outline = outline.subtracted(inner);
		break;
	}
	case 3: { // Leaf
		const double rx = w / 2.0;
		const double ry = h / 2.0;
		outline.moveTo(0, -ry);
		outline.cubicTo(rx, -ry * 0.5, rx, ry * 0.5, 0, ry);
		outline.cubicTo(-rx, ry * 0.5, -rx, -ry * 0.5, 0, -ry);
		outline.closeSubpath();
		// Leaf veins as interior detail
		QPainterPath veins;
		veins.moveTo(0, -ry * 0.8);
		veins.lineTo(0, ry * 0.8);
		for (int i = 1; i <= 4; ++i) {
			double fy = -ry * 0.6 + i * (ry * 1.2 / 5.0);
			double vx = rx * 0.5 * (1.0 - qAbs(fy) / ry);
			veins.moveTo(0, fy);
			veins.lineTo(vx, fy - ry * 0.1);
			veins.moveTo(0, fy);
			veins.lineTo(-vx, fy - ry * 0.1);
		}
		outline.addPath(veins);
		break;
	}
	case 4: { // Chandelier (tiered drops)
		const double rx = w / 2.0;
		const double tierH = h / 3.0;
		// Top circle
		outline.addEllipse(QPointF(0, -h / 2.0 + tierH * 0.3), rx * 0.3, tierH * 0.25);
		// Middle diamond
		double my = -h / 2.0 + tierH;
		outline.moveTo(0, my - tierH * 0.4);
		outline.lineTo(rx * 0.5, my);
		outline.lineTo(0, my + tierH * 0.4);
		outline.lineTo(-rx * 0.5, my);
		outline.closeSubpath();
		// Bottom teardrop
		double by = -h / 2.0 + tierH * 2.0;
		outline.moveTo(0, by - tierH * 0.3);
		outline.cubicTo(-rx, by, -rx * 0.3, by + tierH * 0.9, 0, by + tierH);
		outline.cubicTo(rx * 0.3, by + tierH * 0.9, rx, by, 0, by - tierH * 0.3);
		outline.closeSubpath();
		// Connecting links
		outline.moveTo(0, -h / 2.0 + tierH * 0.55);
		outline.lineTo(0, my - tierH * 0.4);
		outline.moveTo(0, my + tierH * 0.4);
		outline.lineTo(0, by - tierH * 0.3);
		break;
	}
	}

	// Interior pattern
	if (pattern > 0 && style != 2 && style != 4) {
		const double rx = w / 2.0 * 0.6;
		const double ry = h / 2.0 * 0.6;
		QPainterPath deco;
		switch (pattern) {
		case 1: { // Filigree: concentric scaled copies
			for (int i = 1; i <= 3; ++i) {
				double s = 1.0 - i * 0.25;
				QPainterPath ring;
				ring.addEllipse(QPointF(0, 0), rx * s, ry * s);
				deco.addPath(ring);
			}
			break;
		}
		case 2: { // Cutouts: small circles
			const int n = qMax(3, sym);
			const double cr = qMin(rx, ry) * 0.2;
			const double dist = qMin(rx, ry) * 0.5;
			for (int i = 0; i < n; ++i) {
				double a = 2.0 * M_PI * i / n;
				deco.addEllipse(QPointF(dist * qCos(a), dist * qSin(a)), cr, cr);
			}
			break;
		}
		case 3: { // Lattice: cross-hatch clipped to ellipse
			const double step = qMin(w, h) * 0.15;
			// Vertical lines clipped to pattern ellipse
			for (double x = -rx + step; x < rx; x += step) {
				double yClip = ry * qSqrt(1.0 - (x * x) / (rx * rx));
				deco.moveTo(x, -yClip);
				deco.lineTo(x, yClip);
			}
			// Horizontal lines clipped to pattern ellipse
			for (double y = -ry + step; y < ry; y += step) {
				double xClip = rx * qSqrt(1.0 - (y * y) / (ry * ry));
				deco.moveTo(-xClip, y);
				deco.lineTo(xClip, y);
			}
			break;
		}
		}
		outline.addPath(deco);
	}

	// Hook hole inside the earring body
	double holeY;
	switch (style) {
	case 2: { // Hoop: near top of the ring
		const double outerR2 = qMin(w, h) / 2.0;
		holeY = -outerR2 + hookR + 2.0;
		break;
	}
	case 4: { // Chandelier: inside top circle
		const double tierH2 = h / 3.0;
		holeY = -h / 2.0 + tierH2 * 0.3;
		break;
	}
	default: // Teardrop, Geometric, Leaf
		holeY = -h / 2.0 + hookR * 3.0 + 4.0;
		break;
	}
	QPainterPath hookHole;
	hookHole.addEllipse(QPointF(0, holeY), hookR, hookR);
	outline.addPath(hookHole);

	return outline;
}

QVector<QPainterPath> EarringOverlay::generatePreviewPaths() {
	QPainterPath single = buildEarringPath();
	if (single.isEmpty()) return {};

	if (mirrorPairCheck_->isChecked()) {
		const double spacing = widthSpin_->value() + 5.0;
		QPainterPath pair;
		QTransform tLeft;
		tLeft.translate(-spacing / 2.0, 0);
		pair.addPath(tLeft.map(single));
		QTransform tRight;
		tRight.translate(spacing / 2.0, 0);
		tRight.scale(-1, 1);
		pair.addPath(tRight.map(single));
		return {centerInWorkArea(pair)};
	}
	return {centerInWorkArea(single)};
}

void EarringOverlay::commitToCanvas() {
	auto *h = host();
	if (!h->hasStructuredDoc()) return;

	laserapp::SvgDocument before = h->currentDocument();
	laserapp::SvgDocument after = h->makeGeneratorBaseDoc();
	auto layers = h->ensureGenLayers(after, 2, QStringLiteral("Earring"));
	const QPointF delta = h->hostWorkAreaRect().center();
	QVector<int> newIndices;

	auto addShape = [&](const QPainterPath &path, int layerIdx) {
		laserapp::SvgShape s;
		s.type = laserapp::SvgShapeType::Path;
		s.layerIndex = layerIdx;
		s.path = path;
		s.translate = delta;
		s.style.stroke = after.layers[layerIdx].color;
		s.style.fillNone = true;
		newIndices.push_back(after.shapes.size());
		after.shapes.push_back(std::move(s));
	};

	const double w = widthSpin_->value();
	const double ht = heightSpin_->value();
	const double hookR = hookHoleSpin_->value() / 2.0;
	const int style = styleCombo_->currentIndex();
	const int pattern = patternCombo_->currentIndex();
	const int sym = symmetrySpin_->value();

	// Cut path: outline + hook hole
	QPainterPath cutPath;
	switch (style) {
	case 0: {
		cutPath.moveTo(0, -ht / 2.0);
		cutPath.cubicTo(-w / 2.0, -ht / 4.0, -w / 2.0, ht / 4.0, 0, ht / 2.0);
		cutPath.cubicTo(w / 2.0, ht / 4.0, w / 2.0, -ht / 4.0, 0, -ht / 2.0);
		cutPath.closeSubpath();
		break;
	}
	case 1: {
		const int sides = qMax(3, sym + 2);
		const double rx = w / 2.0;
		const double ry = ht / 2.0;
		for (int i = 0; i < sides; ++i) {
			const double a = 2.0 * M_PI * i / sides - M_PI / 2.0;
			const QPointF pt(rx * qCos(a), ry * qSin(a));
			if (i == 0) cutPath.moveTo(pt);
			else cutPath.lineTo(pt);
		}
		cutPath.closeSubpath();
		break;
	}
	case 2: {
		const double outerR = qMin(w, ht) / 2.0;
		const double innerR = outerR * 0.7;
		QPainterPath outer;
		outer.addEllipse(QPointF(0, 0), outerR, outerR);
		QPainterPath inner;
		inner.addEllipse(QPointF(0, 0), innerR, innerR);
		cutPath = outer.subtracted(inner);
		break;
	}
	case 3: {
		const double rx = w / 2.0;
		const double ry = ht / 2.0;
		cutPath.moveTo(0, -ry);
		cutPath.cubicTo(rx, -ry * 0.5, rx, ry * 0.5, 0, ry);
		cutPath.cubicTo(-rx, ry * 0.5, -rx, -ry * 0.5, 0, -ry);
		cutPath.closeSubpath();
		break;
	}
	case 4: {
		const double rx = w / 2.0;
		const double tierH = ht / 3.0;
		cutPath.addEllipse(QPointF(0, -ht / 2.0 + tierH * 0.3), rx * 0.3, tierH * 0.25);
		double my = -ht / 2.0 + tierH;
		cutPath.moveTo(0, my - tierH * 0.4);
		cutPath.lineTo(rx * 0.5, my);
		cutPath.lineTo(0, my + tierH * 0.4);
		cutPath.lineTo(-rx * 0.5, my);
		cutPath.closeSubpath();
		double by = -ht / 2.0 + tierH * 2.0;
		cutPath.moveTo(0, by - tierH * 0.3);
		cutPath.cubicTo(-rx, by, -rx * 0.3, by + tierH * 0.9, 0, by + tierH);
		cutPath.cubicTo(rx * 0.3, by + tierH * 0.9, rx, by, 0, by - tierH * 0.3);
		cutPath.closeSubpath();
		cutPath.moveTo(0, -ht / 2.0 + tierH * 0.55);
		cutPath.lineTo(0, my - tierH * 0.4);
		cutPath.moveTo(0, my + tierH * 0.4);
		cutPath.lineTo(0, by - tierH * 0.3);
		break;
	}
	}
	// Hook hole inside the earring body
	double commitHoleY;
	switch (style) {
	case 2: {
		const double outerR2 = qMin(w, ht) / 2.0;
		commitHoleY = -outerR2 + hookR + 2.0;
		break;
	}
	case 4: {
		const double tierH2 = ht / 3.0;
		commitHoleY = -ht / 2.0 + tierH2 * 0.3;
		break;
	}
	default:
		commitHoleY = -ht / 2.0 + hookR * 3.0 + 4.0;
		break;
	}
	cutPath.addEllipse(QPointF(0, commitHoleY), hookR, hookR);

	// Engrave path: leaf veins + interior pattern
	QPainterPath engravePath;
	if (style == 3) {
		const double rx = w / 2.0;
		const double ry = ht / 2.0;
		engravePath.moveTo(0, -ry * 0.8);
		engravePath.lineTo(0, ry * 0.8);
		for (int i = 1; i <= 4; ++i) {
			double fy = -ry * 0.6 + i * (ry * 1.2 / 5.0);
			double vx = rx * 0.5 * (1.0 - qAbs(fy) / ry);
			engravePath.moveTo(0, fy);
			engravePath.lineTo(vx, fy - ry * 0.1);
			engravePath.moveTo(0, fy);
			engravePath.lineTo(-vx, fy - ry * 0.1);
		}
	}
	if (pattern > 0 && style != 2 && style != 4) {
		const double rx = w / 2.0 * 0.6;
		const double ry = ht / 2.0 * 0.6;
		switch (pattern) {
		case 1: {
			for (int i = 1; i <= 3; ++i) {
				double sc = 1.0 - i * 0.25;
				engravePath.addEllipse(QPointF(0, 0), rx * sc, ry * sc);
			}
			break;
		}
		case 2: {
			const int n = qMax(3, sym);
			const double cr = qMin(rx, ry) * 0.2;
			const double dist = qMin(rx, ry) * 0.5;
			for (int i = 0; i < n; ++i) {
				double a = 2.0 * M_PI * i / n;
				engravePath.addEllipse(QPointF(dist * qCos(a), dist * qSin(a)), cr, cr);
			}
			break;
		}
		case 3: { // Lattice clipped to ellipse
			const double step = qMin(w, ht) * 0.15;
			for (double x = -rx + step; x < rx; x += step) {
				double yClip = ry * qSqrt(1.0 - (x * x) / (rx * rx));
				engravePath.moveTo(x, -yClip);
				engravePath.lineTo(x, yClip);
			}
			for (double y = -ry + step; y < ry; y += step) {
				double xClip = rx * qSqrt(1.0 - (y * y) / (ry * ry));
				engravePath.moveTo(-xClip, y);
				engravePath.lineTo(xClip, y);
			}
			break;
		}
		}
	}

	// Apply mirror pair transforms and commit both layers
	if (mirrorPairCheck_->isChecked()) {
		const double spacing = w + 5.0;
		QTransform tLeft;
		tLeft.translate(-spacing / 2.0, 0);
		QTransform tRight;
		tRight.translate(spacing / 2.0, 0);
		tRight.scale(-1, 1);
		addShape(tLeft.map(cutPath), layers[0]);
		addShape(tRight.map(cutPath), layers[0]);
		if (!engravePath.isEmpty()) {
			addShape(tLeft.map(engravePath), layers[1]);
			addShape(tRight.map(engravePath), layers[1]);
		}
	} else {
		addShape(cutPath, layers[0]);
		if (!engravePath.isEmpty())
			addShape(engravePath, layers[1]);
	}

	h->pushGeneratorCommand(QStringLiteral("Generate Earring"), before, after, newIndices);
	h->showStatusMessage(QStringLiteral("Earring created: %1 style, %2×%3 mm")
		.arg(styleCombo_->currentText())
		.arg(widthSpin_->value(), 0, 'f', 1)
		.arg(heightSpin_->value(), 0, 'f', 1), 3000);
}
