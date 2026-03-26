// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "pendant_overlay.h"
#include "mainwindow.h"

#include <QComboBox>
#include <QCheckBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QtMath>

PendantOverlay::PendantOverlay(GeneratorOverlayHost *host,
								QWidget *canvasContainer,
								QWidget *parent)
	: GeneratorOverlay(host, canvasContainer, parent) {}

void PendantOverlay::buildForm(QFormLayout *form) {
	shapeCombo_ = new QComboBox(this);
	shapeCombo_->addItems({QStringLiteral("Circle"), QStringLiteral("Heart"),
						   QStringLiteral("Oval"), QStringLiteral("Diamond"),
						   QStringLiteral("Hexagon")});
	shapeCombo_->setToolTip(QStringLiteral("Pendant outline shape"));
	form->addRow(QStringLiteral("Shape:"), shapeCombo_);

	sizeSpin_ = new QDoubleSpinBox(this);
	sizeSpin_->setRange(15.0, 80.0);
	sizeSpin_->setDecimals(1);
	sizeSpin_->setSuffix(QStringLiteral(" mm"));
	sizeSpin_->setToolTip(QStringLiteral("Overall pendant diameter / width"));
	form->addRow(QStringLiteral("Size:"), sizeSpin_);

	bailHoleSpin_ = new QDoubleSpinBox(this);
	bailHoleSpin_->setRange(1.5, 6.0);
	bailHoleSpin_->setDecimals(1);
	bailHoleSpin_->setSuffix(QStringLiteral(" mm"));
	bailHoleSpin_->setToolTip(QStringLiteral("Hole at top for chain or cord"));
	form->addRow(QStringLiteral("Bail hole Ø:"), bailHoleSpin_);

	borderSpin_ = new QDoubleSpinBox(this);
	borderSpin_->setRange(0.0, 10.0);
	borderSpin_->setDecimals(1);
	borderSpin_->setSuffix(QStringLiteral(" mm"));
	borderSpin_->setToolTip(QStringLiteral("Inner border inset for engrave guide ring"));
	form->addRow(QStringLiteral("Border:"), borderSpin_);

	patternCombo_ = new QComboBox(this);
	patternCombo_->addItems({QStringLiteral("None"), QStringLiteral("Radial"),
							 QStringLiteral("Concentric"), QStringLiteral("Cross")});
	patternCombo_->setToolTip(QStringLiteral("Decorative engrave pattern fill"));
	form->addRow(QStringLiteral("Pattern:"), patternCombo_);

	engraveAreaCheck_ = new QCheckBox(QStringLiteral("Center engrave area"), this);
	engraveAreaCheck_->setToolTip(QStringLiteral("Add a centered circle marking for custom engraving"));
	form->addRow(QString(), engraveAreaCheck_);

	for (auto *sb : {sizeSpin_, bailHoleSpin_, borderSpin_})
		connect(sb, qOverload<double>(&QDoubleSpinBox::valueChanged),
				this, &GeneratorOverlay::schedulePreviewUpdate);
	for (auto *cb : {shapeCombo_, patternCombo_})
		connect(cb, qOverload<int>(&QComboBox::currentIndexChanged),
				this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(engraveAreaCheck_, &QCheckBox::toggled,
			this, &GeneratorOverlay::schedulePreviewUpdate);
}

void PendantOverlay::loadSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	shapeCombo_->setCurrentIndex(std::clamp(s.value(kb + "shape", 0).toInt(), 0, 4));
	sizeSpin_->setValue(s.value(kb + "sizeMm", 30.0).toDouble());
	bailHoleSpin_->setValue(s.value(kb + "bailHoleMm", 2.5).toDouble());
	borderSpin_->setValue(s.value(kb + "borderMm", 2.0).toDouble());
	patternCombo_->setCurrentIndex(std::clamp(s.value(kb + "pattern", 0).toInt(), 0, 3));
	engraveAreaCheck_->setChecked(s.value(kb + "engraveArea", false).toBool());
}

void PendantOverlay::saveSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	s.setValue(kb + "shape", shapeCombo_->currentIndex());
	s.setValue(kb + "sizeMm", sizeSpin_->value());
	s.setValue(kb + "bailHoleMm", bailHoleSpin_->value());
	s.setValue(kb + "borderMm", borderSpin_->value());
	s.setValue(kb + "pattern", patternCombo_->currentIndex());
	s.setValue(kb + "engraveArea", engraveAreaCheck_->isChecked());
}

QPainterPath PendantOverlay::buildPendantPath() const {
	const double sz = sizeSpin_->value();
	const double r = sz / 2.0;
	const double bailR = bailHoleSpin_->value() / 2.0;
	const double border = borderSpin_->value();
	const int shape = shapeCombo_->currentIndex();
	const int pattern = patternCombo_->currentIndex();

	QPainterPath outline;
	switch (shape) {
	case 0: // Circle
		outline.addEllipse(QPointF(0, 0), r, r);
		break;
	case 1: { // Heart
		outline.moveTo(0, r * 0.6);
		outline.cubicTo(-r * 0.1, r * 0.8, -r, r * 0.4, -r, 0);
		outline.cubicTo(-r, -r * 0.6, -r * 0.5, -r, 0, -r * 0.6);
		outline.cubicTo(r * 0.5, -r, r, -r * 0.6, r, 0);
		outline.cubicTo(r, r * 0.4, r * 0.1, r * 0.8, 0, r * 0.6);
		outline.closeSubpath();
		break;
	}
	case 2: // Oval
		outline.addEllipse(QPointF(0, 0), r, r * 1.3);
		break;
	case 3: { // Diamond
		outline.moveTo(0, -r * 1.2);
		outline.lineTo(r, 0);
		outline.lineTo(0, r * 1.2);
		outline.lineTo(-r, 0);
		outline.closeSubpath();
		break;
	}
	case 4: { // Hexagon
		for (int i = 0; i < 6; ++i) {
			const double a = M_PI / 3.0 * i - M_PI / 2.0;
			const QPointF pt(r * qCos(a), r * qSin(a));
			if (i == 0) outline.moveTo(pt);
			else outline.lineTo(pt);
		}
		outline.closeSubpath();
		break;
	}
	}

	// Bail hole at top
	double holeY = -r + bailR + 1.5;
	if (shape == 3) holeY = -r * 1.2 + bailR + 1.5;
	QPainterPath holePath;
	holePath.addEllipse(QPointF(0, holeY), bailR, bailR);
	outline.addPath(holePath);

	// Inner border ring (engrave guide)
	if (border > 0.5) {
		const double innerR = r - border;
		if (innerR > 2.0) {
			QPainterPath borderPath;
			switch (shape) {
			case 0: borderPath.addEllipse(QPointF(0, 0), innerR, innerR); break;
			case 2: borderPath.addEllipse(QPointF(0, 0), innerR, innerR * 1.3); break;
			default: borderPath.addEllipse(QPointF(0, 0), innerR, innerR); break;
			}
			outline.addPath(borderPath);
		}
	}

	// Pattern fill
	if (pattern > 0) {
		double pr = r - border - 1.0;
		switch (shape) {
		case 1: pr = qMin(pr, r * 0.50); break; // Heart: narrow at top/bottom
		case 3: pr = qMin(pr, r * 0.75); break; // Diamond: narrow at diagonals
		case 4: pr = qMin(pr, r * 0.85); break; // Hexagon: flat sides
		default: break;
		}
		QPainterPath deco;
		switch (pattern) {
		case 1: { // Radial lines
			for (int i = 0; i < 8; ++i) {
				double a = M_PI * 2.0 * i / 8.0;
				deco.moveTo(0, 0);
				deco.lineTo(pr * qCos(a), pr * qSin(a));
			}
			break;
		}
		case 2: { // Concentric
			for (int i = 1; i <= 3; ++i) {
				double cr = pr * i / 4.0;
				deco.addEllipse(QPointF(0, 0), cr, cr);
			}
			break;
		}
		case 3: { // Cross
			deco.moveTo(-pr, 0);
			deco.lineTo(pr, 0);
			deco.moveTo(0, -pr);
			deco.lineTo(0, pr);
			break;
		}
		}
		outline.addPath(deco);
	}

	// Center engrave area marker
	if (engraveAreaCheck_->isChecked()) {
		const double er = (r - border) * 0.5;
		if (er > 2.0) {
			QPainterPath ea;
			ea.addEllipse(QPointF(0, 0), er, er);
			outline.addPath(ea);
		}
	}

	return outline;
}

QVector<QPainterPath> PendantOverlay::generatePreviewPaths() {
	QPainterPath p = buildPendantPath();
	if (p.isEmpty()) return {};
	return {centerInWorkArea(p)};
}

void PendantOverlay::commitToCanvas() {
	auto *h = host();
	if (!h->hasStructuredDoc()) return;

	laserapp::SvgDocument before = h->currentDocument();
	laserapp::SvgDocument after = h->makeGeneratorBaseDoc();
	auto layers = h->ensureGenLayers(after, 2, QStringLiteral("Pendant"));
	const QPointF delta = h->hostWorkAreaRect().center();
	QVector<int> newIndices;

	const double sz = sizeSpin_->value();
	const double r = sz / 2.0;
	const double bailR = bailHoleSpin_->value() / 2.0;
	const double border = borderSpin_->value();
	const int shape = shapeCombo_->currentIndex();
	const int pattern = patternCombo_->currentIndex();

	// Cut layer: outline + bail hole
	QPainterPath cutPath;
	switch (shape) {
	case 0: cutPath.addEllipse(QPointF(0, 0), r, r); break;
	case 1: {
		cutPath.moveTo(0, r * 0.6);
		cutPath.cubicTo(-r * 0.1, r * 0.8, -r, r * 0.4, -r, 0);
		cutPath.cubicTo(-r, -r * 0.6, -r * 0.5, -r, 0, -r * 0.6);
		cutPath.cubicTo(r * 0.5, -r, r, -r * 0.6, r, 0);
		cutPath.cubicTo(r, r * 0.4, r * 0.1, r * 0.8, 0, r * 0.6);
		cutPath.closeSubpath();
		break;
	}
	case 2: cutPath.addEllipse(QPointF(0, 0), r, r * 1.3); break;
	case 3: {
		cutPath.moveTo(0, -r * 1.2);
		cutPath.lineTo(r, 0);
		cutPath.lineTo(0, r * 1.2);
		cutPath.lineTo(-r, 0);
		cutPath.closeSubpath();
		break;
	}
	case 4: {
		for (int i = 0; i < 6; ++i) {
			const double a = M_PI / 3.0 * i - M_PI / 2.0;
			const QPointF pt(r * qCos(a), r * qSin(a));
			if (i == 0) cutPath.moveTo(pt);
			else cutPath.lineTo(pt);
		}
		cutPath.closeSubpath();
		break;
	}
	}
	double holeY = -r + bailR + 1.5;
	if (shape == 3) holeY = -r * 1.2 + bailR + 1.5;
	cutPath.addEllipse(QPointF(0, holeY), bailR, bailR);

	{
		laserapp::SvgShape s;
		s.type = laserapp::SvgShapeType::Path;
		s.layerIndex = layers[0];
		s.path = cutPath;
		s.translate = delta;
		s.style.stroke = after.layers[layers[0]].color;
		s.style.fillNone = true;
		newIndices.push_back(after.shapes.size());
		after.shapes.push_back(std::move(s));
	}

	// Engrave layer: border ring + pattern + engrave area
	QPainterPath engravePath;
	if (border > 0.5) {
		const double innerR = r - border;
		if (innerR > 2.0) {
			switch (shape) {
			case 0: engravePath.addEllipse(QPointF(0, 0), innerR, innerR); break;
			case 2: engravePath.addEllipse(QPointF(0, 0), innerR, innerR * 1.3); break;
			default: engravePath.addEllipse(QPointF(0, 0), innerR, innerR); break;
			}
		}
	}
	if (pattern > 0) {
		double pr = r - border - 1.0;
		switch (shape) {
		case 1: pr = qMin(pr, r * 0.50); break;
		case 3: pr = qMin(pr, r * 0.75); break;
		case 4: pr = qMin(pr, r * 0.85); break;
		default: break;
		}
		switch (pattern) {
		case 1: {
			for (int i = 0; i < 8; ++i) {
				double a = M_PI * 2.0 * i / 8.0;
				engravePath.moveTo(0, 0);
				engravePath.lineTo(pr * qCos(a), pr * qSin(a));
			}
			break;
		}
		case 2: {
			for (int i = 1; i <= 3; ++i) {
				double cr = pr * i / 4.0;
				engravePath.addEllipse(QPointF(0, 0), cr, cr);
			}
			break;
		}
		case 3: {
			engravePath.moveTo(-pr, 0);
			engravePath.lineTo(pr, 0);
			engravePath.moveTo(0, -pr);
			engravePath.lineTo(0, pr);
			break;
		}
		}
	}
	if (engraveAreaCheck_->isChecked()) {
		const double er = (r - border) * 0.5;
		if (er > 2.0)
			engravePath.addEllipse(QPointF(0, 0), er, er);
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

	h->pushGeneratorCommand(QStringLiteral("Generate Pendant"), before, after, newIndices);
	h->showStatusMessage(QStringLiteral("Pendant created: %1, %2 mm")
		.arg(shapeCombo_->currentText())
		.arg(sizeSpin_->value(), 0, 'f', 1), 3000);
}
