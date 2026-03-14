// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "material_test_overlay.h"
#include "mainwindow.h"
#include "material_test_generator.h"

#include <QComboBox>
#include <QCheckBox>
#include <QDoubleSpinBox>
#include <QSpinBox>
#include <QFormLayout>
#include <QLabel>

MaterialTestOverlay::MaterialTestOverlay(GeneratorOverlayHost *host,
										 QWidget *canvasContainer,
										 QWidget *parent)
	: GeneratorOverlay(host, canvasContainer, parent) {}

void MaterialTestOverlay::buildForm(QFormLayout *form) {
	auto *note = new QLabel(QStringLiteral(
		"Create a power \u00d7 speed test grid to find optimal\n"
		"settings for your material."), this);
	note->setWordWrap(true);
	note->setStyleSheet(QStringLiteral("color: rgba(255,255,255,0.6); font-size: 10px;"));
	form->addRow(note);

	powerMinSpin_ = new QDoubleSpinBox(this);
	powerMinSpin_->setRange(1.0, 100.0);
	powerMinSpin_->setDecimals(1);
	powerMinSpin_->setSuffix(QStringLiteral(" %"));
	form->addRow(QStringLiteral("Min power:"), powerMinSpin_);

	powerMaxSpin_ = new QDoubleSpinBox(this);
	powerMaxSpin_->setRange(1.0, 100.0);
	powerMaxSpin_->setDecimals(1);
	powerMaxSpin_->setSuffix(QStringLiteral(" %"));
	form->addRow(QStringLiteral("Max power:"), powerMaxSpin_);

	speedMinSpin_ = new QDoubleSpinBox(this);
	speedMinSpin_->setRange(1.0, 10000.0);
	speedMinSpin_->setDecimals(0);
	speedMinSpin_->setSuffix(QStringLiteral(" mm/min"));
	form->addRow(QStringLiteral("Min speed:"), speedMinSpin_);

	speedMaxSpin_ = new QDoubleSpinBox(this);
	speedMaxSpin_->setRange(1.0, 10000.0);
	speedMaxSpin_->setDecimals(0);
	speedMaxSpin_->setSuffix(QStringLiteral(" mm/min"));
	form->addRow(QStringLiteral("Max speed:"), speedMaxSpin_);

	colsSpin_ = new QSpinBox(this);
	colsSpin_->setRange(2, 20);
	form->addRow(QStringLiteral("Power steps:"), colsSpin_);

	rowsSpin_ = new QSpinBox(this);
	rowsSpin_->setRange(2, 20);
	form->addRow(QStringLiteral("Speed steps:"), rowsSpin_);

	cellSizeSpin_ = new QDoubleSpinBox(this);
	cellSizeSpin_->setRange(2.0, 50.0);
	cellSizeSpin_->setDecimals(1);
	cellSizeSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Cell size:"), cellSizeSpin_);

	shapeCombo_ = new QComboBox(this);
	shapeCombo_->addItem(QStringLiteral("Square"), 0);
	shapeCombo_->addItem(QStringLiteral("Circle"), 1);
	shapeCombo_->addItem(QStringLiteral("Line"), 2);
	shapeCombo_->addItem(QStringLiteral("Diagonal"), 3);
	form->addRow(QStringLiteral("Shape:"), shapeCombo_);

	labelCheck_ = new QCheckBox(QStringLiteral("Add labels"), this);
	form->addRow(QString(), labelCheck_);

	connect(powerMinSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(powerMaxSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(speedMinSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(speedMaxSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(colsSpin_, qOverload<int>(&QSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(rowsSpin_, qOverload<int>(&QSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(cellSizeSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(shapeCombo_, qOverload<int>(&QComboBox::currentIndexChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
}

void MaterialTestOverlay::loadSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	powerMinSpin_->setValue(s.value(kb + QStringLiteral("powerMin"), 10.0).toDouble());
	powerMaxSpin_->setValue(s.value(kb + QStringLiteral("powerMax"), 100.0).toDouble());
	speedMinSpin_->setValue(s.value(kb + QStringLiteral("speedMin"), 100.0).toDouble());
	speedMaxSpin_->setValue(s.value(kb + QStringLiteral("speedMax"), 1500.0).toDouble());
	colsSpin_->setValue(std::clamp(s.value(kb + QStringLiteral("cols"), 5).toInt(), 2, 20));
	rowsSpin_->setValue(std::clamp(s.value(kb + QStringLiteral("rows"), 5).toInt(), 2, 20));
	cellSizeSpin_->setValue(s.value(kb + QStringLiteral("cellSize"), 10.0).toDouble());
	shapeCombo_->setCurrentIndex(std::clamp(s.value(kb + QStringLiteral("shape"), 0).toInt(), 0, 3));
	labelCheck_->setChecked(s.value(kb + QStringLiteral("labels"), true).toBool());
}

void MaterialTestOverlay::saveSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	s.setValue(kb + QStringLiteral("powerMin"), powerMinSpin_->value());
	s.setValue(kb + QStringLiteral("powerMax"), powerMaxSpin_->value());
	s.setValue(kb + QStringLiteral("speedMin"), speedMinSpin_->value());
	s.setValue(kb + QStringLiteral("speedMax"), speedMaxSpin_->value());
	s.setValue(kb + QStringLiteral("cols"), colsSpin_->value());
	s.setValue(kb + QStringLiteral("rows"), rowsSpin_->value());
	s.setValue(kb + QStringLiteral("cellSize"), cellSizeSpin_->value());
	s.setValue(kb + QStringLiteral("shape"), shapeCombo_->currentIndex());
	s.setValue(kb + QStringLiteral("labels"), labelCheck_->isChecked());
}

QVector<QPainterPath> MaterialTestOverlay::generatePreviewPaths() {
	laserapp::MaterialTestConfig cfg;
	cfg.powerMinPct = powerMinSpin_->value();
	cfg.powerMaxPct = powerMaxSpin_->value();
	cfg.speedMinMmMin = speedMinSpin_->value();
	cfg.speedMaxMmMin = speedMaxSpin_->value();
	cfg.powerSteps = colsSpin_->value();
	cfg.speedSteps = rowsSpin_->value();
	cfg.cellWidthMm = cellSizeSpin_->value();
	cfg.cellHeightMm = cellSizeSpin_->value();
	cfg.shape = static_cast<laserapp::TestGridShape>(shapeCombo_->currentIndex());
	cfg.showLabels = false; // no labels in preview

	QPainterPath pp = laserapp::generateMaterialTestPath(cfg);
	if (pp.isEmpty()) return {};

	return {centerInWorkArea(pp)};
}

void MaterialTestOverlay::commitToCanvas() {
	auto *h = host();
	if (!h->hasStructuredDoc()) return;

	laserapp::MaterialTestConfig cfg;
	cfg.powerMinPct = powerMinSpin_->value();
	cfg.powerMaxPct = powerMaxSpin_->value();
	cfg.speedMinMmMin = speedMinSpin_->value();
	cfg.speedMaxMmMin = speedMaxSpin_->value();
	cfg.powerSteps = colsSpin_->value();
	cfg.speedSteps = rowsSpin_->value();
	cfg.cellWidthMm = cellSizeSpin_->value();
	cfg.cellHeightMm = cellSizeSpin_->value();
	cfg.shape = static_cast<laserapp::TestGridShape>(shapeCombo_->currentIndex());
	cfg.showLabels = labelCheck_->isChecked();

	laserapp::MaterialTestResult result = laserapp::generateMaterialTest(cfg);

	laserapp::SvgDocument before = h->currentDocument();
	laserapp::SvgDocument after = h->makeGeneratorBaseDoc();
	const QVector<int> layers = h->ensureGenLayers(after, colsSpin_->value(), QStringLiteral("Test"));
	QVector<int> newIndices;

	const QRectF wa = h->hostWorkAreaRect();
	const QPointF delta(wa.center().x() - result.totalBounds.center().x(),
						wa.center().y() - result.totalBounds.center().y());

	for (const auto &cell : result.cells) {
		const int layerIdx = layers[std::clamp(static_cast<int>(cell.col), 0,
			static_cast<int>(layers.size()) - 1)];
		const QColor c = after.layers[layerIdx].color;
		after.layers[layerIdx].feedRateMmPerMin = cell.speedMmMin;
		after.layers[layerIdx].powerS = cell.powerS;

		laserapp::SvgShape s;
		s.type = laserapp::SvgShapeType::Rect;
		s.layerIndex = layerIdx;
		s.rect = cell.bounds;
		s.translate = delta;
		s.style.stroke = c;
		s.style.fillNone = true;
		newIndices.push_back(after.shapes.size());
		after.shapes.push_back(std::move(s));

		if (cfg.showLabels) {
			const QString lbl = QStringLiteral("%1%/%2")
				.arg(cell.powerPct, 0, 'f', 0)
				.arg(cell.speedMmMin, 0, 'f', 0);
			laserapp::SvgShape t;
			t.type = laserapp::SvgShapeType::Text;
			t.layerIndex = layerIdx;
			t.p1 = QPointF(cell.bounds.left(), cell.bounds.top() - 1.0);
			t.translate = delta;
			t.text = lbl;
			t.fontSize = std::max(2.0, cellSizeSpin_->value() * 0.25);
			t.style.fillNone = false;
			t.style.fill = c;
			t.style.stroke = Qt::transparent;
			newIndices.push_back(after.shapes.size());
			after.shapes.push_back(std::move(t));
		}
	}

	h->pushGeneratorCommand(QStringLiteral("Generate Material Test Grid"), before, after, newIndices);
	h->showStatusMessage(QStringLiteral("Generated %1\u00d7%2 material test grid (%3 cells).")
		.arg(colsSpin_->value())
		.arg(rowsSpin_->value())
		.arg(result.cells.size()), 4000);
}
