// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "fidget_spinner_overlay.h"
#include "mainwindow.h"
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QSpinBox>
#include <QFormLayout>
#include <QtMath>

FidgetSpinnerOverlay::FidgetSpinnerOverlay(GeneratorOverlayHost *host, QWidget *canvasContainer, QWidget *parent)
	: GeneratorOverlay(host, canvasContainer, parent) {}

void FidgetSpinnerOverlay::buildForm(QFormLayout *form) {
	outerDiaSpin_ = new QDoubleSpinBox(this);
	outerDiaSpin_->setRange(40.0, 120.0);
	outerDiaSpin_->setDecimals(1);
	outerDiaSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Outer Ø:"), outerDiaSpin_);

	armsSpin_ = new QSpinBox(this);
	armsSpin_->setRange(2, 6);
	form->addRow(QStringLiteral("Arms:"), armsSpin_);

	bearingDiaSpin_ = new QDoubleSpinBox(this);
	bearingDiaSpin_->setRange(8.0, 25.0);
	bearingDiaSpin_->setDecimals(1);
	bearingDiaSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Bearing Ø:"), bearingDiaSpin_);

	styleCombo_ = new QComboBox(this);
	styleCombo_->addItems({QStringLiteral("Round"), QStringLiteral("Pointed"),
						   QStringLiteral("Gear"), QStringLiteral("Organic")});
	form->addRow(QStringLiteral("Style:"), styleCombo_);

	connect(outerDiaSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged), this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(armsSpin_, qOverload<int>(&QSpinBox::valueChanged), this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(bearingDiaSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged), this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(styleCombo_, qOverload<int>(&QComboBox::currentIndexChanged), this, &GeneratorOverlay::schedulePreviewUpdate);
}

void FidgetSpinnerOverlay::loadSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	outerDiaSpin_->setValue(s.value(kb + "outerMm", 70.0).toDouble());
	armsSpin_->setValue(std::clamp(s.value(kb + "arms", 3).toInt(), 2, 6));
	bearingDiaSpin_->setValue(s.value(kb + "bearingMm", 22.0).toDouble());
	styleCombo_->setCurrentIndex(std::clamp(s.value(kb + "style", 0).toInt(), 0, 3));
}

void FidgetSpinnerOverlay::saveSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	s.setValue(kb + "outerMm", outerDiaSpin_->value());
	s.setValue(kb + "arms", armsSpin_->value());
	s.setValue(kb + "bearingMm", bearingDiaSpin_->value());
	s.setValue(kb + "style", styleCombo_->currentIndex());
}

QVector<QPainterPath> FidgetSpinnerOverlay::generatePreviewPaths() {
	const double outerR = outerDiaSpin_->value() / 2.0;
	const int nArms = armsSpin_->value();
	const double bearingR = bearingDiaSpin_->value() / 2.0;
	const int style = styleCombo_->currentIndex();

	const double armR = outerR * 0.28;   // Radius of weight pockets at arm tips
	const double bodyR = bearingR + 4.0; // Center hub radius

	QPainterPath combined;

	// Build outline using polar approach
	QPainterPath outline;
	int nSteps = 360;
	for (int i = 0; i < nSteps; ++i) {
		double a = 2.0 * M_PI * i / nSteps;
		double r = bodyR;

		// Add lobes at each arm angle
		for (int arm = 0; arm < nArms; ++arm) {
			double armAngle = 2.0 * M_PI * arm / nArms;
			double diff = a - armAngle;
			// Normalize to [-PI, PI]
			while (diff > M_PI) diff -= 2.0 * M_PI;
			while (diff < -M_PI) diff += 2.0 * M_PI;

			double armDist = outerR - armR;  // Distance from center to arm tip
			switch (style) {
			case 0: { // Round
				double lobe = armR * qExp(-diff * diff * 6.0);
				double localR = armDist - armR + lobe * 2.0;
				r = qMax(r, bodyR + (localR - bodyR) * qExp(-diff * diff * 3.0));
				if (qAbs(diff) < 0.5)
					r = qMax(r, armDist + armR * qCos(diff * M_PI));
				break;
			}
			case 1: { // Pointed
				if (qAbs(diff) < 0.3) {
					double t = 1.0 - qAbs(diff) / 0.3;
					r = qMax(r, bodyR + (outerR - bodyR) * t);
				}
				break;
			}
			case 2: { // Gear
				if (qAbs(diff) < 0.35) {
					double t = qAbs(diff) / 0.35;
					double blendR = outerR * (1.0 - t * 0.3);
					r = qMax(r, blendR);
				}
				break;
			}
			case 3: { // Organic (blob-like)
				double wave = outerR * 0.5 * (1.0 + qCos(diff * 3.0)) * qExp(-diff * diff * 2.0);
				r = qMax(r, bodyR + wave);
				break;
			}
			}
		}

		QPointF pt(r * qCos(a), r * qSin(a));
		if (i == 0) outline.moveTo(pt);
		else outline.lineTo(pt);
	}
	outline.closeSubpath();
	combined.addPath(outline);

	// Center bearing hole
	combined.addEllipse(QPointF(0, 0), bearingR, bearingR);

	// Weight pockets at arm tips (for coins/bearings)
	for (int arm = 0; arm < nArms; ++arm) {
		double a = 2.0 * M_PI * arm / nArms;
		double dist = outerR - armR;
		combined.addEllipse(QPointF(dist * qCos(a), dist * qSin(a)), armR * 0.7, armR * 0.7);
	}

	// Cap disc (small circle to cover center bearing)
	double capR = bearingR * 1.3;
	double capY = outerR + 10.0;
	combined.addEllipse(QPointF(0, capY), capR, capR);
	combined.addEllipse(QPointF(0, capY), bearingR * 0.5, bearingR * 0.5);

	if (combined.isEmpty()) return {};
	return {centerInWorkArea(combined)};
}

void FidgetSpinnerOverlay::commitToCanvas() {
	auto *h = host();
	if (!h->hasStructuredDoc()) return;

	laserapp::SvgDocument before = h->currentDocument();
	laserapp::SvgDocument after = h->makeGeneratorBaseDoc();
	auto layers = h->ensureGenLayers(after, 1, QStringLiteral("FidgetSpinner"));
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

	h->pushGeneratorCommand(QStringLiteral("Generate Fidget Spinner"), before, after, newIndices);
	h->showStatusMessage(QStringLiteral("Fidget spinner: %1mm, %2 arms")
		.arg(outerDiaSpin_->value(), 0, 'f', 1)
		.arg(armsSpin_->value()), 3000);
}
