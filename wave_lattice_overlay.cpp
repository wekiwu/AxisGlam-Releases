// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "wave_lattice_overlay.h"
#include "mainwindow.h"

#include <QDoubleSpinBox>
#include <QSpinBox>
#include <QComboBox>
#include <QCheckBox>
#include <QFormLayout>

#include <cmath>

WaveLatticeOverlay::WaveLatticeOverlay(GeneratorOverlayHost *host,
										QWidget *canvasContainer,
										QWidget *parent)
	: GeneratorOverlay(host, canvasContainer, parent) {}

void WaveLatticeOverlay::buildForm(QFormLayout *form) {
	widthSpin_ = new QDoubleSpinBox(this);
	widthSpin_->setRange(10.0, 1000.0);
	widthSpin_->setDecimals(1);
	widthSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Width:"), widthSpin_);

	heightSpin_ = new QDoubleSpinBox(this);
	heightSpin_->setRange(10.0, 1000.0);
	heightSpin_->setDecimals(1);
	heightSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Height:"), heightSpin_);

	waveTypeCombo_ = new QComboBox(this);
	waveTypeCombo_->addItems({
		QStringLiteral("Sine"),
		QStringLiteral("Triangle"),
		QStringLiteral("Sawtooth"),
		QStringLiteral("Square")
	});
	form->addRow(QStringLiteral("Wave type:"), waveTypeCombo_);

	amplitudeSpin_ = new QDoubleSpinBox(this);
	amplitudeSpin_->setRange(0.5, 100.0);
	amplitudeSpin_->setDecimals(1);
	amplitudeSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Amplitude:"), amplitudeSpin_);

	frequencySpin_ = new QDoubleSpinBox(this);
	frequencySpin_->setRange(0.1, 20.0);
	frequencySpin_->setDecimals(1);
	form->addRow(QStringLiteral("Frequency:"), frequencySpin_);

	rowCountSpin_ = new QSpinBox(this);
	rowCountSpin_->setRange(1, 100);
	form->addRow(QStringLiteral("Row count:"), rowCountSpin_);

	crossHatchCheck_ = new QCheckBox(QStringLiteral("Cross-hatch"), this);
	form->addRow(QString(), crossHatchCheck_);

	connect(widthSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(heightSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(waveTypeCombo_, qOverload<int>(&QComboBox::currentIndexChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(amplitudeSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(frequencySpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(rowCountSpin_, qOverload<int>(&QSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(crossHatchCheck_, &QCheckBox::toggled,
			this, &GeneratorOverlay::schedulePreviewUpdate);
}

void WaveLatticeOverlay::loadSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	widthSpin_->setValue(s.value(kb + QStringLiteral("widthMm"), 120.0).toDouble());
	heightSpin_->setValue(s.value(kb + QStringLiteral("heightMm"), 80.0).toDouble());
	waveTypeCombo_->setCurrentIndex(std::clamp(s.value(kb + QStringLiteral("waveType"), 0).toInt(), 0, 3));
	amplitudeSpin_->setValue(s.value(kb + QStringLiteral("amplitudeMm"), 5.0).toDouble());
	frequencySpin_->setValue(s.value(kb + QStringLiteral("frequency"), 2.0).toDouble());
	rowCountSpin_->setValue(std::clamp(s.value(kb + QStringLiteral("rowCount"), 10).toInt(), 1, 100));
	crossHatchCheck_->setChecked(s.value(kb + QStringLiteral("crossHatch"), false).toBool());
}

void WaveLatticeOverlay::saveSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	s.setValue(kb + QStringLiteral("widthMm"), widthSpin_->value());
	s.setValue(kb + QStringLiteral("heightMm"), heightSpin_->value());
	s.setValue(kb + QStringLiteral("waveType"), waveTypeCombo_->currentIndex());
	s.setValue(kb + QStringLiteral("amplitudeMm"), amplitudeSpin_->value());
	s.setValue(kb + QStringLiteral("frequency"), frequencySpin_->value());
	s.setValue(kb + QStringLiteral("rowCount"), rowCountSpin_->value());
	s.setValue(kb + QStringLiteral("crossHatch"), crossHatchCheck_->isChecked());
}

QVector<QPainterPath> WaveLatticeOverlay::generatePreviewPaths() {
	const double width = widthSpin_->value();
	const double height = heightSpin_->value();
	const double amplitude = amplitudeSpin_->value();
	const double frequency = frequencySpin_->value();
	const int rowCount = rowCountSpin_->value();
	const int waveType = waveTypeCombo_->currentIndex();
	const bool crossHatch = crossHatchCheck_->isChecked();

	const int sampleCount = 200;
	constexpr double twoPi = 2.0 * M_PI;

	auto computeWave = [&](double t) -> double {
		switch (waveType) {
		case 0: // Sine
			return amplitude * std::sin(twoPi * frequency * t);
		case 1: { // Triangle
			double phase = std::fmod(frequency * t, 1.0);
			if (phase < 0.0) phase += 1.0;
			return amplitude * (1.0 - 4.0 * std::abs(phase - 0.5));
		}
		case 2: // Sawtooth
			return amplitude * (2.0 * std::fmod(frequency * t, 1.0) - 1.0);
		case 3: // Square
			return amplitude * (std::fmod(frequency * t, 1.0) < 0.5 ? 1.0 : -1.0);
		default:
			return 0.0;
		}
	};

	QPainterPath combined;

	// Horizontal waves
	for (int i = 0; i < rowCount; ++i) {
		const double yBase = i * (height / rowCount);
		for (int s = 0; s < sampleCount; ++s) {
			const double x = s * width / (sampleCount - 1);
			const double y = yBase + computeWave(x / width);
			if (s == 0)
				combined.moveTo(x, y);
			else
				combined.lineTo(x, y);
		}
	}

	// Vertical waves (cross-hatch)
	if (crossHatch) {
		for (int i = 0; i < rowCount; ++i) {
			const double xBase = i * (width / rowCount);
			for (int s = 0; s < sampleCount; ++s) {
				const double y = s * height / (sampleCount - 1);
				const double x = xBase + computeWave(y / height);
				if (s == 0)
					combined.moveTo(x, y);
				else
					combined.lineTo(x, y);
			}
		}
	}

	if (combined.isEmpty()) return {};
	return {centerInWorkArea(combined)};
}

void WaveLatticeOverlay::commitToCanvas() {
	auto *h = host();
	if (!h->hasStructuredDoc()) return;

	laserapp::SvgDocument before = h->currentDocument();
	laserapp::SvgDocument after = h->makeGeneratorBaseDoc();
	const QVector<int> layers = h->ensureGenLayers(after, 1, QStringLiteral("WaveLattice"));
	const int layerIdx = layers.isEmpty() ? 0 : layers[0];
	const QColor c = after.layers[layerIdx].color;

	// Re-generate paths for commit
	const double width = widthSpin_->value();
	const double height = heightSpin_->value();
	const double amplitude = amplitudeSpin_->value();
	const double frequency = frequencySpin_->value();
	const int rowCount = rowCountSpin_->value();
	const int waveType = waveTypeCombo_->currentIndex();
	const bool crossHatch = crossHatchCheck_->isChecked();

	const int sampleCount = 200;
	constexpr double twoPi = 2.0 * M_PI;

	auto computeWave = [&](double t) -> double {
		switch (waveType) {
		case 0:
			return amplitude * std::sin(twoPi * frequency * t);
		case 1: {
			double phase = std::fmod(frequency * t, 1.0);
			if (phase < 0.0) phase += 1.0;
			return amplitude * (1.0 - 4.0 * std::abs(phase - 0.5));
		}
		case 2:
			return amplitude * (2.0 * std::fmod(frequency * t, 1.0) - 1.0);
		case 3:
			return amplitude * (std::fmod(frequency * t, 1.0) < 0.5 ? 1.0 : -1.0);
		default:
			return 0.0;
		}
	};

	QPainterPath pp;

	for (int i = 0; i < rowCount; ++i) {
		const double yBase = i * (height / rowCount);
		for (int s = 0; s < sampleCount; ++s) {
			const double x = s * width / (sampleCount - 1);
			const double y = yBase + computeWave(x / width);
			if (s == 0)
				pp.moveTo(x, y);
			else
				pp.lineTo(x, y);
		}
	}

	if (crossHatch) {
		for (int i = 0; i < rowCount; ++i) {
			const double xBase = i * (width / rowCount);
			for (int s = 0; s < sampleCount; ++s) {
				const double y = s * height / (sampleCount - 1);
				const double x = xBase + computeWave(y / height);
				if (s == 0)
					pp.moveTo(x, y);
				else
					pp.lineTo(x, y);
			}
		}
	}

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

	h->pushGeneratorCommand(QStringLiteral("Generate Wave/Lattice"), before, after, newIndices);
	h->showStatusMessage(QStringLiteral("Wave/Lattice created: %1 rows, %2")
		.arg(rowCount)
		.arg(crossHatch ? QStringLiteral("cross-hatched") : QStringLiteral("horizontal")), 3000);
}
