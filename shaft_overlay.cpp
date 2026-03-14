// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "shaft_overlay.h"
#include "mainwindow.h"
#include "gear_accessories.h"

#include <QComboBox>
#include <QDoubleSpinBox>
#include <QSpinBox>
#include <QFormLayout>

ShaftOverlay::ShaftOverlay(GeneratorOverlayHost *host,
						   QWidget *canvasContainer,
						   QWidget *parent)
	: GeneratorOverlay(host, canvasContainer, parent) {}

void ShaftOverlay::buildForm(QFormLayout *form) {
	diamSpin_ = new QDoubleSpinBox(this);
	diamSpin_->setRange(0.5, 200.0);
	diamSpin_->setDecimals(2);
	diamSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Diameter:"), diamSpin_);

	featureCombo_ = new QComboBox(this);
	featureCombo_->addItem(QStringLiteral("None"));
	featureCombo_->addItem(QStringLiteral("Keyway"));
	featureCombo_->addItem(QStringLiteral("D-Flat"));
	featureCombo_->addItem(QStringLiteral("Hex"));
	featureCombo_->addItem(QStringLiteral("Spline"));
	form->addRow(QStringLiteral("Feature:"), featureCombo_);

	keywayWSpin_ = new QDoubleSpinBox(this);
	keywayWSpin_->setRange(0.1, 50.0);
	keywayWSpin_->setDecimals(2);
	keywayWSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Keyway width:"), keywayWSpin_);

	keywayDSpin_ = new QDoubleSpinBox(this);
	keywayDSpin_->setRange(0.1, 50.0);
	keywayDSpin_->setDecimals(2);
	keywayDSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Keyway depth:"), keywayDSpin_);

	splineCountSpin_ = new QSpinBox(this);
	splineCountSpin_->setRange(4, 24);
	form->addRow(QStringLiteral("Spline count:"), splineCountSpin_);

	viewCombo_ = new QComboBox(this);
	viewCombo_->addItem(QStringLiteral("Cross-section (top)"));
	viewCombo_->addItem(QStringLiteral("Side view"));
	form->addRow(QStringLiteral("View:"), viewCombo_);

	lengthSpin_ = new QDoubleSpinBox(this);
	lengthSpin_->setRange(1.0, 500.0);
	lengthSpin_->setDecimals(1);
	lengthSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Length (side view):"), lengthSpin_);

	connect(diamSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(featureCombo_, qOverload<int>(&QComboBox::currentIndexChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(keywayWSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(keywayDSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(splineCountSpin_, qOverload<int>(&QSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(viewCombo_, qOverload<int>(&QComboBox::currentIndexChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(lengthSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
}

void ShaftOverlay::loadSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	diamSpin_->setValue(s.value(kb + QStringLiteral("diam"), 8.0).toDouble());
	featureCombo_->setCurrentIndex(std::clamp(s.value(kb + QStringLiteral("feature"), 0).toInt(), 0, 4));
	keywayWSpin_->setValue(s.value(kb + QStringLiteral("keyW"), 3.0).toDouble());
	keywayDSpin_->setValue(s.value(kb + QStringLiteral("keyD"), 1.5).toDouble());
	splineCountSpin_->setValue(std::clamp(s.value(kb + QStringLiteral("splines"), 6).toInt(), 4, 24));
	viewCombo_->setCurrentIndex(0);
	lengthSpin_->setValue(s.value(kb + QStringLiteral("length"), 50.0).toDouble());
}

void ShaftOverlay::saveSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	s.setValue(kb + QStringLiteral("diam"), diamSpin_->value());
	s.setValue(kb + QStringLiteral("feature"), featureCombo_->currentIndex());
	s.setValue(kb + QStringLiteral("keyW"), keywayWSpin_->value());
	s.setValue(kb + QStringLiteral("keyD"), keywayDSpin_->value());
	s.setValue(kb + QStringLiteral("splines"), splineCountSpin_->value());
	s.setValue(kb + QStringLiteral("length"), lengthSpin_->value());
}

QVector<QPainterPath> ShaftOverlay::generatePreviewPaths() {
	geargen::ShaftParams sp;
	sp.diameter = diamSpin_->value();
	sp.feature = static_cast<geargen::ShaftFeature>(featureCombo_->currentIndex());
	sp.keywayWidth = keywayWSpin_->value();
	sp.keywayDepth = keywayDSpin_->value();
	sp.splineCount = splineCountSpin_->value();
	sp.topView = (viewCombo_->currentIndex() == 0);
	sp.length = lengthSpin_->value();

	auto result = geargen::generateShaft(sp);

	QPainterPath combined;
	combined.addPath(result.cutPath);
	combined.addPath(result.engravePath);
	if (combined.isEmpty()) return {};

	return {centerInWorkArea(combined)};
}

void ShaftOverlay::commitToCanvas() {
	auto *h = host();
	if (!h->hasStructuredDoc()) return;

	geargen::ShaftParams sp;
	sp.diameter = diamSpin_->value();
	sp.feature = static_cast<geargen::ShaftFeature>(featureCombo_->currentIndex());
	sp.keywayWidth = keywayWSpin_->value();
	sp.keywayDepth = keywayDSpin_->value();
	sp.splineCount = splineCountSpin_->value();
	sp.topView = (viewCombo_->currentIndex() == 0);
	sp.length = lengthSpin_->value();

	auto result = geargen::generateShaft(sp);

	laserapp::SvgDocument before = h->currentDocument();
	laserapp::SvgDocument after = h->makeGeneratorBaseDoc();
	auto layers = h->ensureGenLayers(after, 2, QStringLiteral("Shaft"));
	const QRectF wa = h->hostWorkAreaRect();
	QPointF delta(wa.center());
	QVector<int> newIndices;

	{
		laserapp::SvgShape s;
		s.type = laserapp::SvgShapeType::Path;
		s.layerIndex = layers[0];
		s.path = result.cutPath;
		s.translate = delta;
		s.style.stroke = after.layers[layers[0]].color;
		s.style.fillNone = true;
		newIndices.push_back(after.shapes.size());
		after.shapes.push_back(std::move(s));
	}
	if (!result.engravePath.isEmpty()) {
		laserapp::SvgShape s;
		s.type = laserapp::SvgShapeType::Path;
		s.layerIndex = layers[1];
		s.path = result.engravePath;
		s.translate = delta;
		s.style.stroke = after.layers[layers[1]].color;
		s.style.fillNone = true;
		newIndices.push_back(after.shapes.size());
		after.shapes.push_back(std::move(s));
	}

	h->pushGeneratorCommand(QStringLiteral("Generate Shaft"), before, after, newIndices);
	h->showStatusMessage(QStringLiteral("Generated shaft (ø%1 mm, %2).")
		.arg(diamSpin_->value())
		.arg(featureCombo_->currentText()), 4000);
}
