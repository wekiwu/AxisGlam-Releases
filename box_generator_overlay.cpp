// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "box_generator_overlay.h"
#include "mainwindow.h"

#include <QDoubleSpinBox>
#include <QSpinBox>
#include <QComboBox>
#include <QCheckBox>
#include <QFormLayout>

BoxGeneratorOverlay::BoxGeneratorOverlay(GeneratorOverlayHost *host,
										 QWidget *canvasContainer,
										 QWidget *parent)
	: GeneratorOverlay(host, canvasContainer, parent) {}

void BoxGeneratorOverlay::buildForm(QFormLayout *form) {
	widthSpin_ = new QDoubleSpinBox(this);
	widthSpin_->setRange(1.0, 2000.0);
	widthSpin_->setDecimals(2);
	widthSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Width:"), widthSpin_);

	heightSpin_ = new QDoubleSpinBox(this);
	heightSpin_->setRange(1.0, 2000.0);
	heightSpin_->setDecimals(2);
	heightSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Height:"), heightSpin_);

	depthSpin_ = new QDoubleSpinBox(this);
	depthSpin_->setRange(1.0, 2000.0);
	depthSpin_->setDecimals(2);
	depthSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Depth:"), depthSpin_);

	thicknessSpin_ = new QDoubleSpinBox(this);
	thicknessSpin_->setRange(0.1, 50.0);
	thicknessSpin_->setDecimals(2);
	thicknessSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Thickness:"), thicknessSpin_);

	fingerSizeSpin_ = new QDoubleSpinBox(this);
	fingerSizeSpin_->setRange(0.0, 200.0);
	fingerSizeSpin_->setDecimals(2);
	fingerSizeSpin_->setSuffix(QStringLiteral(" mm"));
	fingerSizeSpin_->setToolTip(QStringLiteral("0 = auto"));
	form->addRow(QStringLiteral("Finger (0=auto):"), fingerSizeSpin_);

	kerfSpin_ = new QDoubleSpinBox(this);
	kerfSpin_->setRange(0.0, 5.0);
	kerfSpin_->setDecimals(3);
	kerfSpin_->setSingleStep(0.01);
	kerfSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Kerf:"), kerfSpin_);

	jointModeCombo_ = new QComboBox(this);
	jointModeCombo_->addItem(QStringLiteral("Tabs"), int(MainWindow::BoxJointMode::TabsOnly));
	jointModeCombo_->addItem(QStringLiteral("Slots"), int(MainWindow::BoxJointMode::SlotsOnly));
	jointModeCombo_->addItem(QStringLiteral("Tabs + Slots"), int(MainWindow::BoxJointMode::TabsAndSlots));
	form->addRow(QStringLiteral("Joints:"), jointModeCombo_);

	includeTopBottomCheck_ = new QCheckBox(QStringLiteral("Top + bottom"), this);
	form->addRow(includeTopBottomCheck_);

	layersSpin_ = new QSpinBox(this);
	layersSpin_->setRange(1, 64);
	form->addRow(QStringLiteral("Layers:"), layersSpin_);

	// Connect all controls to live preview
	connect(widthSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(heightSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(depthSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(thicknessSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(fingerSizeSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(kerfSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(jointModeCombo_, qOverload<int>(&QComboBox::currentIndexChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(includeTopBottomCheck_, &QCheckBox::toggled,
			this, &GeneratorOverlay::schedulePreviewUpdate);
}

void BoxGeneratorOverlay::loadSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	widthSpin_->setValue(s.value(kb + QStringLiteral("widthMm"), 100.0).toDouble());
	heightSpin_->setValue(s.value(kb + QStringLiteral("heightMm"), 60.0).toDouble());
	depthSpin_->setValue(s.value(kb + QStringLiteral("depthMm"), 80.0).toDouble());
	thicknessSpin_->setValue(s.value(kb + QStringLiteral("thicknessMm"), 3.0).toDouble());
	fingerSizeSpin_->setValue(s.value(kb + QStringLiteral("fingerSizeMm"), 0.0).toDouble());
	kerfSpin_->setValue(s.value(kb + QStringLiteral("kerfMm"), 0.10).toDouble());
	jointModeCombo_->setCurrentIndex(std::clamp(s.value(kb + QStringLiteral("jointModeIndex"), 2).toInt(), 0, 2));
	includeTopBottomCheck_->setChecked(s.value(kb + QStringLiteral("includeTopBottom"), true).toBool());
	layersSpin_->setValue(std::clamp(s.value(kb + QStringLiteral("layers"), 1).toInt(), 1, 64));
}

void BoxGeneratorOverlay::saveSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	s.setValue(kb + QStringLiteral("widthMm"), widthSpin_->value());
	s.setValue(kb + QStringLiteral("heightMm"), heightSpin_->value());
	s.setValue(kb + QStringLiteral("depthMm"), depthSpin_->value());
	s.setValue(kb + QStringLiteral("thicknessMm"), thicknessSpin_->value());
	s.setValue(kb + QStringLiteral("fingerSizeMm"), fingerSizeSpin_->value());
	s.setValue(kb + QStringLiteral("kerfMm"), kerfSpin_->value());
	s.setValue(kb + QStringLiteral("jointModeIndex"), jointModeCombo_->currentIndex());
	s.setValue(kb + QStringLiteral("includeTopBottom"), includeTopBottomCheck_->isChecked());
	s.setValue(kb + QStringLiteral("layers"), layersSpin_->value());
}

QVector<QPainterPath> BoxGeneratorOverlay::generatePreviewPaths() {
	auto *mw = static_cast<MainWindow*>(host());
	const auto jm = MainWindow::BoxJointMode(jointModeCombo_->currentData().toInt());

	QVector<laserapp::SvgShape> shapes = mw->makeBoxPanelShapes(
		widthSpin_->value(), heightSpin_->value(), depthSpin_->value(),
		thicknessSpin_->value(), fingerSizeSpin_->value(),
		kerfSpin_->value(), jm, includeTopBottomCheck_->isChecked());

	if (shapes.isEmpty()) return {};
	return {shapesToPreviewPath(shapes)};
}

void BoxGeneratorOverlay::commitToCanvas() {
	auto *h = host();
	if (!h->hasStructuredDoc()) return;

	auto *mw = static_cast<MainWindow*>(h);
	const auto jm = MainWindow::BoxJointMode(jointModeCombo_->currentData().toInt());

	laserapp::SvgDocument before = h->currentDocument();
	laserapp::SvgDocument after = h->makeGeneratorBaseDoc();
	const QVector<int> layers = h->ensureGenLayers(after, layersSpin_->value(), QStringLiteral("Box"));

	QVector<int> newIndices;
	for (int layerIdx : layers) {
		const QColor c = after.layers[layerIdx].color;
		QVector<laserapp::SvgShape> shapes = mw->makeBoxPanelShapes(
			widthSpin_->value(), heightSpin_->value(), depthSpin_->value(),
			thicknessSpin_->value(), fingerSizeSpin_->value(),
			kerfSpin_->value(), jm, includeTopBottomCheck_->isChecked());

		for (auto &s : shapes) {
			s.layerIndex = layerIdx;
			if (s.type == laserapp::SvgShapeType::Text) {
				s.style.fillNone = false;
				s.style.fill = c;
				s.style.stroke = Qt::transparent;
				s.style.strokeWidth = 0.0;
			} else {
				s.style.stroke = c;
				s.style.fillNone = true;
				s.style.fill = Qt::transparent;
			}
			newIndices.push_back(after.shapes.size());
			after.shapes.push_back(std::move(s));
		}
	}

	h->pushGeneratorCommand(QStringLiteral("Generate Box Panels"), before, after, newIndices);
}
