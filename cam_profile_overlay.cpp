// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "cam_profile_overlay.h"
#include "mainwindow.h"

#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QSpinBox>

#include <cmath>

CamProfileOverlay::CamProfileOverlay(GeneratorOverlayHost *host,
									  QWidget *canvasContainer,
									  QWidget *parent)
	: GeneratorOverlay(host, canvasContainer, parent) {}

void CamProfileOverlay::buildForm(QFormLayout *form) {
	baseRadiusSpin_ = new QDoubleSpinBox(this);
	baseRadiusSpin_->setRange(10.0, 200.0);
	baseRadiusSpin_->setDecimals(2);
	baseRadiusSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Base circle radius:"), baseRadiusSpin_);

	maxLiftSpin_ = new QDoubleSpinBox(this);
	maxLiftSpin_->setRange(2.0, 100.0);
	maxLiftSpin_->setDecimals(2);
	maxLiftSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Max lift:"), maxLiftSpin_);

	camTypeCombo_ = new QComboBox(this);
	camTypeCombo_->addItem(QStringLiteral("Eccentric"));
	camTypeCombo_->addItem(QStringLiteral("Heart"));
	camTypeCombo_->addItem(QStringLiteral("Pear"));
	camTypeCombo_->addItem(QStringLiteral("Disc"));
	form->addRow(QStringLiteral("Cam type:"), camTypeCombo_);

	motionProfileCombo_ = new QComboBox(this);
	motionProfileCombo_->addItem(QStringLiteral("Linear"));
	motionProfileCombo_->addItem(QStringLiteral("Harmonic"));
	motionProfileCombo_->addItem(QStringLiteral("Cycloidal"));
	form->addRow(QStringLiteral("Motion profile:"), motionProfileCombo_);

	boreDiameterSpin_ = new QDoubleSpinBox(this);
	boreDiameterSpin_->setRange(2.0, 30.0);
	boreDiameterSpin_->setDecimals(2);
	boreDiameterSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Bore diameter:"), boreDiameterSpin_);

	dwellAngleSpin_ = new QDoubleSpinBox(this);
	dwellAngleSpin_->setRange(0.0, 180.0);
	dwellAngleSpin_->setDecimals(1);
	dwellAngleSpin_->setSuffix(QStringLiteral("\u00B0"));
	form->addRow(QStringLiteral("Dwell angle:"), dwellAngleSpin_);

	resolutionSpin_ = new QSpinBox(this);
	resolutionSpin_->setRange(36, 360);
	form->addRow(QStringLiteral("Resolution:"), resolutionSpin_);

	connect(baseRadiusSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(maxLiftSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(camTypeCombo_, qOverload<int>(&QComboBox::currentIndexChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(motionProfileCombo_, qOverload<int>(&QComboBox::currentIndexChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(boreDiameterSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(dwellAngleSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(resolutionSpin_, qOverload<int>(&QSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
}

void CamProfileOverlay::loadSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	baseRadiusSpin_->setValue(s.value(kb + QStringLiteral("baseRadius"), 30.0).toDouble());
	maxLiftSpin_->setValue(s.value(kb + QStringLiteral("maxLift"), 15.0).toDouble());
	camTypeCombo_->setCurrentIndex(std::clamp(s.value(kb + QStringLiteral("camType"), 3).toInt(), 0, 3));
	motionProfileCombo_->setCurrentIndex(std::clamp(s.value(kb + QStringLiteral("motionProfile"), 1).toInt(), 0, 2));
	boreDiameterSpin_->setValue(s.value(kb + QStringLiteral("boreDiameter"), 6.0).toDouble());
	dwellAngleSpin_->setValue(s.value(kb + QStringLiteral("dwellAngle"), 0.0).toDouble());
	resolutionSpin_->setValue(std::clamp(s.value(kb + QStringLiteral("resolution"), 180).toInt(), 36, 360));
}

void CamProfileOverlay::saveSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	s.setValue(kb + QStringLiteral("baseRadius"), baseRadiusSpin_->value());
	s.setValue(kb + QStringLiteral("maxLift"), maxLiftSpin_->value());
	s.setValue(kb + QStringLiteral("camType"), camTypeCombo_->currentIndex());
	s.setValue(kb + QStringLiteral("motionProfile"), motionProfileCombo_->currentIndex());
	s.setValue(kb + QStringLiteral("boreDiameter"), boreDiameterSpin_->value());
	s.setValue(kb + QStringLiteral("dwellAngle"), dwellAngleSpin_->value());
	s.setValue(kb + QStringLiteral("resolution"), resolutionSpin_->value());
}

QPainterPath CamProfileOverlay::buildCamPath() const {
	const double baseRadius = baseRadiusSpin_->value();
	const double lift = maxLiftSpin_->value();
	const int camType = camTypeCombo_->currentIndex(); // 0=Eccentric, 1=Heart, 2=Pear, 3=Disc
	const int motionProfile = motionProfileCombo_->currentIndex(); // 0=Linear, 1=Harmonic, 2=Cycloidal
	const double boreDia = boreDiameterSpin_->value();
	const double dwellAngleDeg = dwellAngleSpin_->value();
	const int resolution = resolutionSpin_->value();

	const double pi = M_PI;
	const double twoPi = 2.0 * pi;
	const double dwellRad = dwellAngleDeg * pi / 180.0;

	// Lambda to compute displacement fraction based on motion profile.
	// fraction goes from 0 to 1 during rise or fall.
	auto motionDisplacement = [&](double fraction) -> double {
		fraction = std::clamp(fraction, 0.0, 1.0);
		switch (motionProfile) {
			case 0: // Linear
				return fraction;
			case 1: // Harmonic
				return 0.5 * (1.0 - std::cos(pi * fraction));
			case 2: // Cycloidal
				return fraction - std::sin(twoPi * fraction) / twoPi;
			default:
				return fraction;
		}
	};

	// Build array of radii at each angle step.
	QVector<double> radii(resolution);

	for (int i = 0; i < resolution; ++i) {
		const double theta = twoPi * i / resolution;
		double displacement = 0.0;

		switch (camType) {
			case 0: {
				// Eccentric: simple circle offset from center by lift amount.
				// The radius from center = baseRadius + lift * cos(theta) effectively,
				// but modeled as a circle of radius (baseRadius + lift/2) with center
				// offset by lift/2. For a true eccentric cam:
				// r(theta) = sqrt((eccentricity*cos(theta))^2 + baseRadius^2 - eccentricity^2*sin^2(theta))
				// Simplified: offset circle gives r(theta) = baseRadius + lift * (1 + cos(theta)) / 2
				displacement = lift * 0.5 * (1.0 + std::cos(theta));
				break;
			}
			case 1: {
				// Heart: constant-velocity follower (linear rise/fall spanning full rotation).
				// Rise from 0 to 180 degrees, fall from 180 to 360 degrees.
				// Uses linear motion profile regardless of the combo selection for a true heart cam.
				if (theta <= pi) {
					double fraction = theta / pi;
					displacement = lift * fraction;
				} else {
					double fraction = (theta - pi) / pi;
					displacement = lift * (1.0 - fraction);
				}
				break;
			}
			case 2: {
				// Pear: rise over 120 deg, dwell 60 deg, fall 120 deg, dwell 60 deg.
				const double riseEnd = twoPi / 3.0;       // 120 deg
				const double dwellTopEnd = twoPi / 2.0;   // 180 deg
				const double fallEnd = 5.0 * twoPi / 6.0; // 300 deg

				if (theta < riseEnd) {
					double fraction = theta / riseEnd;
					displacement = lift * motionDisplacement(fraction);
				} else if (theta < dwellTopEnd) {
					displacement = lift; // dwell at max
				} else if (theta < fallEnd) {
					double fraction = (theta - dwellTopEnd) / (fallEnd - dwellTopEnd);
					displacement = lift * (1.0 - motionDisplacement(fraction));
				} else {
					displacement = 0.0; // dwell at min
				}
				break;
			}
			case 3:
			default: {
				// Disc: standard disc cam with configurable dwell and motion profile.
				// Zones:
				//   [0, dwellRad)              -> dwell at min (displacement = 0)
				//   [dwellRad, pi)             -> rise
				//   [pi, pi + dwellRad)        -> dwell at max (displacement = lift)
				//   [pi + dwellRad, 2*pi)      -> fall
				const double riseStart = dwellRad;
				const double riseEnd = pi;
				const double dwellTopEnd = pi + dwellRad;
				const double fallEnd = twoPi;

				if (theta < riseStart) {
					displacement = 0.0; // dwell at min
				} else if (theta < riseEnd) {
					double riseSpan = riseEnd - riseStart;
					if (riseSpan > 1e-9) {
						double fraction = (theta - riseStart) / riseSpan;
						displacement = lift * motionDisplacement(fraction);
					}
				} else if (theta < dwellTopEnd) {
					displacement = lift; // dwell at max
				} else {
					double fallSpan = fallEnd - dwellTopEnd;
					if (fallSpan > 1e-9) {
						double fraction = (theta - dwellTopEnd) / fallSpan;
						displacement = lift * (1.0 - motionDisplacement(fraction));
					}
				}
				break;
			}
		}

		radii[i] = baseRadius + displacement;
	}

	// Convert (angle, radius) to Cartesian and build the cam profile path.
	QPainterPath camPath;
	for (int i = 0; i < resolution; ++i) {
		const double theta = twoPi * i / resolution;
		const double r = radii[i];
		const double x = r * std::cos(theta);
		const double y = r * std::sin(theta);

		if (i == 0)
			camPath.moveTo(x, y);
		else
			camPath.lineTo(x, y);
	}
	camPath.closeSubpath();

	// Add center bore circle.
	const double boreRadius = boreDia / 2.0;
	camPath.addEllipse(QPointF(0.0, 0.0), boreRadius, boreRadius);

	return camPath;
}

QVector<QPainterPath> CamProfileOverlay::generatePreviewPaths() {
	QPainterPath pp = buildCamPath();
	if (pp.isEmpty()) return {};
	return {centerInWorkArea(pp)};
}

void CamProfileOverlay::commitToCanvas() {
	auto *h = host();
	if (!h->hasStructuredDoc()) return;

	QPainterPath pp = buildCamPath();
	if (pp.isEmpty()) return;

	laserapp::SvgDocument before = h->currentDocument();
	laserapp::SvgDocument after = h->makeGeneratorBaseDoc();
	const QVector<int> layers = h->ensureGenLayers(after, 1, QStringLiteral("CamProfile"));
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

	h->pushGeneratorCommand(QStringLiteral("Generate Cam Profile"), before, after, newIndices);
	h->showStatusMessage(QStringLiteral("Cam profile created: %1 cam, %2 motion, base R=%3 mm, lift=%4 mm")
		.arg(camTypeCombo_->currentText())
		.arg(motionProfileCombo_->currentText())
		.arg(baseRadiusSpin_->value(), 0, 'f', 1)
		.arg(maxLiftSpin_->value(), 0, 'f', 1), 4000);
}
