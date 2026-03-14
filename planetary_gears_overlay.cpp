// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "planetary_gears_overlay.h"
#include "mainwindow.h"

#include <QDoubleSpinBox>
#include <QSpinBox>
#include <QFormLayout>
#include <QLabel>

#include <cmath>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

PlanetaryGearsOverlay::PlanetaryGearsOverlay(GeneratorOverlayHost *host,
											 QWidget *canvasContainer,
											 QWidget *parent)
	: GeneratorOverlay(host, canvasContainer, parent) {}

double PlanetaryGearsOverlay::computeModuleMm() const {
	if (host()->usesInches()) {
		const double dp = std::max(0.001, moduleOrDpSpin_->value());
		return 25.4 / dp;
	}
	return moduleOrDpSpin_->value();
}

void PlanetaryGearsOverlay::updateInfoLabel() {
	if (!infoLabel_) return;
	const bool useInches = host()->usesInches();
	const double unitToMm = host()->mmPerDocUnit();
	const int zSun = sunTeethSpin_->value();
	const int zPlanet = planetTeethSpin_->value();
	const int planetCount = planetCountSpin_->value();
	const double m = computeModuleMm();
	const int zRing = zSun + 2 * zPlanet;
	const double rpSun = 0.5 * m * double(zSun);
	const double rpPlanet = 0.5 * m * double(zPlanet);
	const double planetOrbit = rpSun + rpPlanet;
	const double planetOuter = rpPlanet + m;
	const double spacing = 2.0 * planetOrbit * std::sin(M_PI / double(planetCount));
	const bool overlap = spacing < (2.0 * planetOuter + 0.5 * m);
	const bool phaseOk = ((zRing - zSun) % planetCount) == 0;

	infoLabel_->setText(QString("Ring %1T  Orbit %2%3%4%5")
		.arg(zRing)
		.arg(QString::number(planetOrbit / unitToMm, 'f', useInches ? 4 : 2))
		.arg(useInches ? " in" : " mm")
		.arg(overlap ? "  (overlap!)" : "")
		.arg(phaseOk ? "" : "  (phase!)"));
}

void PlanetaryGearsOverlay::buildForm(QFormLayout *form) {
	const bool useInches = host()->usesInches();
	const QString unitSuffix = useInches ? QStringLiteral(" in") : QStringLiteral(" mm");

	auto *note = new QLabel(QStringLiteral(
		"Generate a planetary gear set: sun, planets,\n"
		"and internal ring gear with involute teeth."), this);
	note->setWordWrap(true);
	note->setStyleSheet(QStringLiteral("color: rgba(255,255,255,0.6); font-size: 10px;"));
	form->addRow(note);

	sunTeethSpin_ = new QSpinBox(this);
	sunTeethSpin_->setRange(6, 200);
	form->addRow(QStringLiteral("Sun teeth:"), sunTeethSpin_);

	planetTeethSpin_ = new QSpinBox(this);
	planetTeethSpin_->setRange(6, 200);
	form->addRow(QStringLiteral("Planet teeth:"), planetTeethSpin_);

	planetCountSpin_ = new QSpinBox(this);
	planetCountSpin_->setRange(2, 10);
	form->addRow(QStringLiteral("Planet count:"), planetCountSpin_);

	moduleOrDpSpin_ = new QDoubleSpinBox(this);
	moduleOrDpSpin_->setDecimals(4);
	if (useInches) {
		moduleOrDpSpin_->setRange(0.5, 200.0);
		form->addRow(QStringLiteral("Diametral pitch:"), moduleOrDpSpin_);
	} else {
		moduleOrDpSpin_->setRange(0.05, 50.0);
		moduleOrDpSpin_->setSuffix(QStringLiteral(" mm"));
		form->addRow(QStringLiteral("Module:"), moduleOrDpSpin_);
	}

	pressureSpin_ = new QDoubleSpinBox(this);
	pressureSpin_->setRange(5.0, 35.0);
	pressureSpin_->setDecimals(1);
	pressureSpin_->setSuffix(QStringLiteral("\u00b0"));
	form->addRow(QStringLiteral("Pressure angle:"), pressureSpin_);

	sunBoreSpin_ = new QDoubleSpinBox(this);
	sunBoreSpin_->setRange(0.0, useInches ? 20.0 : 500.0);
	sunBoreSpin_->setDecimals(3);
	sunBoreSpin_->setSuffix(unitSuffix);
	form->addRow(QStringLiteral("Sun bore dia:"), sunBoreSpin_);

	planetBoreSpin_ = new QDoubleSpinBox(this);
	planetBoreSpin_->setRange(0.0, useInches ? 20.0 : 500.0);
	planetBoreSpin_->setDecimals(3);
	planetBoreSpin_->setSuffix(unitSuffix);
	form->addRow(QStringLiteral("Planet bore dia:"), planetBoreSpin_);

	rimSpin_ = new QDoubleSpinBox(this);
	rimSpin_->setRange(0.1, useInches ? 10.0 : 200.0);
	rimSpin_->setDecimals(3);
	rimSpin_->setSuffix(unitSuffix);
	form->addRow(QStringLiteral("Ring rim:"), rimSpin_);

	backlashSpin_ = new QDoubleSpinBox(this);
	backlashSpin_->setRange(0.0, useInches ? 0.100 : 5.0);
	backlashSpin_->setDecimals(3);
	backlashSpin_->setSuffix(unitSuffix);
	form->addRow(QStringLiteral("Backlash:"), backlashSpin_);

	clearanceSpin_ = new QDoubleSpinBox(this);
	clearanceSpin_->setRange(0.0, useInches ? 0.200 : 10.0);
	clearanceSpin_->setDecimals(3);
	clearanceSpin_->setSuffix(unitSuffix);
	form->addRow(QStringLiteral("Root clearance:"), clearanceSpin_);

	kerfSpin_ = new QDoubleSpinBox(this);
	kerfSpin_->setRange(0.0, useInches ? 0.100 : 5.0);
	kerfSpin_->setDecimals(3);
	kerfSpin_->setSuffix(unitSuffix);
	kerfSpin_->setToolTip(QStringLiteral("Measured cut kerf. 0 disables kerf compensation."));
	form->addRow(QStringLiteral("Kerf:"), kerfSpin_);

	layersSpin_ = new QSpinBox(this);
	layersSpin_->setRange(1, 64);
	form->addRow(QStringLiteral("Layers:"), layersSpin_);

	infoLabel_ = new QLabel(this);
	infoLabel_->setWordWrap(true);
	infoLabel_->setStyleSheet(QStringLiteral("color: rgba(255,255,255,0.7); font-size: 10px;"));
	form->addRow(QStringLiteral("Info:"), infoLabel_);

	// Connect all controls
	auto hookI = [this](QSpinBox *spin) {
		connect(spin, qOverload<int>(&QSpinBox::valueChanged),
				this, &GeneratorOverlay::schedulePreviewUpdate);
	};
	hookI(sunTeethSpin_);
	hookI(planetTeethSpin_);
	hookI(planetCountSpin_);
	hookI(layersSpin_);

	auto hookD = [this](QDoubleSpinBox *spin) {
		connect(spin, qOverload<double>(&QDoubleSpinBox::valueChanged),
				this, &GeneratorOverlay::schedulePreviewUpdate);
	};
	hookD(moduleOrDpSpin_);
	hookD(pressureSpin_);
	hookD(sunBoreSpin_);
	hookD(planetBoreSpin_);
	hookD(rimSpin_);
	hookD(backlashSpin_);
	hookD(clearanceSpin_);
	hookD(kerfSpin_);
}

void PlanetaryGearsOverlay::loadSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	const bool useInches = host()->usesInches();

	sunTeethSpin_->setValue(std::clamp(s.value(kb + QStringLiteral("sunTeeth"), 18).toInt(), 6, 200));
	planetTeethSpin_->setValue(std::clamp(s.value(kb + QStringLiteral("planetTeeth"), 18).toInt(), 6, 200));
	planetCountSpin_->setValue(std::clamp(s.value(kb + QStringLiteral("planetCount"), 3).toInt(), 2, 10));
	moduleOrDpSpin_->setValue(s.value(kb + QStringLiteral("moduleOrDp"), useInches ? 16.0 : 2.0).toDouble());
	pressureSpin_->setValue(s.value(kb + QStringLiteral("pressureAngle"), 20.0).toDouble());
	sunBoreSpin_->setValue(s.value(kb + QStringLiteral("sunBore"), useInches ? 0.25 : 5.0).toDouble());
	planetBoreSpin_->setValue(s.value(kb + QStringLiteral("planetBore"), useInches ? 0.20 : 4.0).toDouble());
	rimSpin_->setValue(s.value(kb + QStringLiteral("rimThickness"), useInches ? 0.25 : 6.0).toDouble());
	backlashSpin_->setValue(s.value(kb + QStringLiteral("backlash"), 0.0).toDouble());
	clearanceSpin_->setValue(s.value(kb + QStringLiteral("clearance"), 0.0).toDouble());
	kerfSpin_->setValue(s.value(kb + QStringLiteral("kerf"), useInches ? 0.004 : 0.10).toDouble());
	layersSpin_->setValue(std::clamp(s.value(kb + QStringLiteral("layers"), 1).toInt(), 1, 64));

	updateInfoLabel();
}

void PlanetaryGearsOverlay::saveSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	s.setValue(kb + QStringLiteral("sunTeeth"), sunTeethSpin_->value());
	s.setValue(kb + QStringLiteral("planetTeeth"), planetTeethSpin_->value());
	s.setValue(kb + QStringLiteral("planetCount"), planetCountSpin_->value());
	s.setValue(kb + QStringLiteral("moduleOrDp"), moduleOrDpSpin_->value());
	s.setValue(kb + QStringLiteral("pressureAngle"), pressureSpin_->value());
	s.setValue(kb + QStringLiteral("sunBore"), sunBoreSpin_->value());
	s.setValue(kb + QStringLiteral("planetBore"), planetBoreSpin_->value());
	s.setValue(kb + QStringLiteral("rimThickness"), rimSpin_->value());
	s.setValue(kb + QStringLiteral("backlash"), backlashSpin_->value());
	s.setValue(kb + QStringLiteral("clearance"), clearanceSpin_->value());
	s.setValue(kb + QStringLiteral("kerf"), kerfSpin_->value());
	s.setValue(kb + QStringLiteral("layers"), layersSpin_->value());
}

QVector<QPainterPath> PlanetaryGearsOverlay::generatePreviewPaths() {
	updateInfoLabel();

	auto *mw = static_cast<MainWindow*>(host());
	const double unitToMm = host()->mmPerDocUnit();
	const int zSun = sunTeethSpin_->value();
	const int zPlanet = planetTeethSpin_->value();
	const int planetCount = planetCountSpin_->value();
	const double m = computeModuleMm();
	const double pa = pressureSpin_->value();
	const double kerfMm = kerfSpin_->value() * unitToMm;
	const double sunBoreMm = std::max(0.0, (sunBoreSpin_->value() * unitToMm) - kerfMm);
	const double planetBoreMm = std::max(0.0, (planetBoreSpin_->value() * unitToMm) - kerfMm);
	const double backlashMm = (backlashSpin_->value() * unitToMm) - kerfMm;
	const double clearanceMm = clearanceSpin_->value() * unitToMm;
	const double rimMm = rimSpin_->value() * unitToMm;
	const int zRing = zSun + 2 * zPlanet;
	const double rpSun = 0.5 * m * double(zSun);
	const double rpPlanet = 0.5 * m * double(zPlanet);
	const double planetOrbit = rpSun + rpPlanet;

	QVector<laserapp::SvgShape> sun = mw->makeGearShapes(zSun, m, pa, sunBoreMm, backlashMm, clearanceMm);
	QVector<laserapp::SvgShape> planet = mw->makeGearShapes(zPlanet, m, pa, planetBoreMm, backlashMm, clearanceMm);
	QVector<laserapp::SvgShape> ring = mw->makeInternalGearRingShapes(zRing, m, pa, backlashMm, clearanceMm, rimMm);

	if (sun.isEmpty() || planet.isEmpty() || ring.isEmpty()) return {};

	MainWindow::rotateShapes(sun, -MainWindow::halfPitchDeg(zSun));
	MainWindow::rotateShapes(ring, -MainWindow::halfPitchDeg(zRing));
	if (!sun.isEmpty()) sun = { MainWindow::combineContoursIntoSinglePath(sun) };
	if (!planet.isEmpty()) planet = { MainWindow::combineContoursIntoSinglePath(planet) };

	// Build a single QPainterPath with all gear outlines
	QPainterPath pp;
	QRectF bounds;

	auto addShapes = [&](const QVector<laserapp::SvgShape> &shapes, const QPointF &t) {
		const QTransform tr = QTransform::fromTranslate(t.x(), t.y());
		for (const auto &s : shapes) {
			if (s.type == laserapp::SvgShapeType::Path) {
				QPainterPath p = tr.map(s.path);
				bounds = bounds.isNull() ? p.boundingRect() : bounds.united(p.boundingRect());
				pp.addPath(p);
			} else if (s.type == laserapp::SvgShapeType::Circle) {
				const double r = s.rect.width();
				QPainterPath c;
				c.addEllipse(t + s.p1, r, r);
				bounds = bounds.isNull() ? c.boundingRect() : bounds.united(c.boundingRect());
				pp.addPath(c);
			}
		}
	};

	addShapes(ring, QPointF(0, 0));
	addShapes(sun, QPointF(0, 0));

	for (int i = 0; i < planetCount; ++i) {
		const double a = (2.0 * M_PI) * (double(i) / double(planetCount));
		const QPointF c(planetOrbit * std::cos(a), planetOrbit * std::sin(a));
		QVector<laserapp::SvgShape> planetCopy = planet;
		const double aDeg = a * (180.0 / M_PI);
		MainWindow::rotateShapes(planetCopy, aDeg + 180.0);
		addShapes(planetCopy, c);
	}

	if (pp.isEmpty()) return {};
	return { centerInWorkArea(pp) };
}

void PlanetaryGearsOverlay::commitToCanvas() {
	auto *h = host();
	if (!h->hasStructuredDoc()) return;

	auto *mw = static_cast<MainWindow*>(h);
	const double unitToMm = h->mmPerDocUnit();
	const int zSun = sunTeethSpin_->value();
	const int zPlanet = planetTeethSpin_->value();
	const int planetCount = planetCountSpin_->value();
	const double m = computeModuleMm();
	const double pa = pressureSpin_->value();
	const double kerfMm = kerfSpin_->value() * unitToMm;
	const double sunBoreMm = std::max(0.0, (sunBoreSpin_->value() * unitToMm) - kerfMm);
	const double planetBoreMm = std::max(0.0, (planetBoreSpin_->value() * unitToMm) - kerfMm);
	const double backlashMm = (backlashSpin_->value() * unitToMm) - kerfMm;
	const double clearanceMm = clearanceSpin_->value() * unitToMm;
	const double rimMm = rimSpin_->value() * unitToMm;
	const int zRing = zSun + 2 * zPlanet;
	const double rpSun = 0.5 * m * double(zSun);
	const double rpPlanet = 0.5 * m * double(zPlanet);
	const double planetOrbit = rpSun + rpPlanet;

	QVector<laserapp::SvgShape> sun = mw->makeGearShapes(zSun, m, pa, sunBoreMm, backlashMm, clearanceMm);
	QVector<laserapp::SvgShape> planet = mw->makeGearShapes(zPlanet, m, pa, planetBoreMm, backlashMm, clearanceMm);
	QVector<laserapp::SvgShape> ring = mw->makeInternalGearRingShapes(zRing, m, pa, backlashMm, clearanceMm, rimMm);

	if (sun.isEmpty() || planet.isEmpty() || ring.isEmpty()) return;

	MainWindow::rotateShapes(sun, -MainWindow::halfPitchDeg(zSun));
	MainWindow::rotateShapes(ring, -MainWindow::halfPitchDeg(zRing));
	if (!sun.isEmpty()) sun = { MainWindow::combineContoursIntoSinglePath(sun) };
	if (!planet.isEmpty()) planet = { MainWindow::combineContoursIntoSinglePath(planet) };

	laserapp::SvgDocument before = h->currentDocument();
	laserapp::SvgDocument after = h->makeGeneratorBaseDoc();
	const QVector<int> layers = h->ensureGenLayers(after, layersSpin_->value(),
												   QStringLiteral("Planetary Gears"));
	const QRectF wa = h->hostWorkAreaRect();
	const QPointF center(wa.center().x(), wa.center().y());
	QVector<int> newIndices;

	for (int layerIdx : layers) {
		const QColor c = after.layers[layerIdx].color;

		// Ring
		for (auto s : ring) {
			s.layerIndex = layerIdx;
			s.style.stroke = c;
			s.translate += center;
			newIndices.push_back(after.shapes.size());
			after.shapes.push_back(std::move(s));
		}

		// Sun
		for (auto s : sun) {
			s.layerIndex = layerIdx;
			s.style.stroke = c;
			s.translate += center;
			newIndices.push_back(after.shapes.size());
			after.shapes.push_back(std::move(s));
		}

		// Planets
		for (int i = 0; i < planetCount; ++i) {
			const double a = (2.0 * M_PI) * (double(i) / double(planetCount));
			const QPointF pc(center.x() + planetOrbit * std::cos(a),
							 center.y() + planetOrbit * std::sin(a));
			QVector<laserapp::SvgShape> planetCopy = planet;
			const double aDeg = a * (180.0 / M_PI);
			MainWindow::rotateShapes(planetCopy, aDeg + 180.0);
			for (auto s : planetCopy) {
				s.layerIndex = layerIdx;
				s.style.stroke = c;
				s.translate += pc;
				newIndices.push_back(after.shapes.size());
				after.shapes.push_back(std::move(s));
			}
		}
	}

	h->pushGeneratorCommand(QStringLiteral("Generate Planetary Gears"), before, after, newIndices);
	h->showStatusMessage(QStringLiteral("Generated planetary gear set (Sun %1T, %2 planets %3T, Ring %4T).")
		.arg(zSun).arg(planetCount).arg(zPlanet).arg(zRing), 4000);
}
