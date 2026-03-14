// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "spirograph_overlay.h"

#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QSpinBox>

#include <cmath>
#include <numeric>

SpirographOverlay::SpirographOverlay(GeneratorOverlayHost *host,
									  QWidget *canvasContainer,
									  QWidget *parent)
	: GeneratorOverlay(host, canvasContainer, parent) {}

void SpirographOverlay::buildForm(QFormLayout *form) {
	outerRadiusSpin_ = new QDoubleSpinBox(this);
	outerRadiusSpin_->setRange(10.0, 200.0);
	outerRadiusSpin_->setDecimals(1);
	outerRadiusSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Outer radius:"), outerRadiusSpin_);

	innerRadiusSpin_ = new QDoubleSpinBox(this);
	innerRadiusSpin_->setRange(1.0, 199.0);
	innerRadiusSpin_->setDecimals(1);
	innerRadiusSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Inner radius:"), innerRadiusSpin_);

	penDistSpin_ = new QDoubleSpinBox(this);
	penDistSpin_->setRange(1.0, 199.0);
	penDistSpin_->setDecimals(1);
	penDistSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Pen distance:"), penDistSpin_);

	curveTypeCombo_ = new QComboBox(this);
	curveTypeCombo_->addItem(QStringLiteral("Hypotrochoid"));
	curveTypeCombo_->addItem(QStringLiteral("Epitrochoid"));
	form->addRow(QStringLiteral("Curve type:"), curveTypeCombo_);

	resolutionSpin_ = new QSpinBox(this);
	resolutionSpin_->setRange(100, 10000);
	form->addRow(QStringLiteral("Resolution:"), resolutionSpin_);

	lineCountSpin_ = new QSpinBox(this);
	lineCountSpin_->setRange(1, 20);
	form->addRow(QStringLiteral("Line count:"), lineCountSpin_);

	lineOffsetSpin_ = new QDoubleSpinBox(this);
	lineOffsetSpin_->setRange(0.0, 50.0);
	lineOffsetSpin_->setDecimals(1);
	lineOffsetSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Line offset:"), lineOffsetSpin_);

	connect(outerRadiusSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(innerRadiusSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(penDistSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(curveTypeCombo_, qOverload<int>(&QComboBox::currentIndexChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(resolutionSpin_, qOverload<int>(&QSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(lineCountSpin_, qOverload<int>(&QSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(lineOffsetSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
}

void SpirographOverlay::loadSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	outerRadiusSpin_->setValue(s.value(kb + QStringLiteral("outerRadius"), 50.0).toDouble());
	innerRadiusSpin_->setValue(s.value(kb + QStringLiteral("innerRadius"), 30.0).toDouble());
	penDistSpin_->setValue(s.value(kb + QStringLiteral("penDist"), 20.0).toDouble());
	curveTypeCombo_->setCurrentIndex(std::clamp(s.value(kb + QStringLiteral("curveType"), 0).toInt(), 0, 1));
	resolutionSpin_->setValue(std::clamp(s.value(kb + QStringLiteral("resolution"), 2000).toInt(), 100, 10000));
	lineCountSpin_->setValue(std::clamp(s.value(kb + QStringLiteral("lineCount"), 1).toInt(), 1, 20));
	lineOffsetSpin_->setValue(s.value(kb + QStringLiteral("lineOffset"), 2.0).toDouble());
}

void SpirographOverlay::saveSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	s.setValue(kb + QStringLiteral("outerRadius"), outerRadiusSpin_->value());
	s.setValue(kb + QStringLiteral("innerRadius"), innerRadiusSpin_->value());
	s.setValue(kb + QStringLiteral("penDist"), penDistSpin_->value());
	s.setValue(kb + QStringLiteral("curveType"), curveTypeCombo_->currentIndex());
	s.setValue(kb + QStringLiteral("resolution"), resolutionSpin_->value());
	s.setValue(kb + QStringLiteral("lineCount"), lineCountSpin_->value());
	s.setValue(kb + QStringLiteral("lineOffset"), lineOffsetSpin_->value());
}

QVector<QPainterPath> SpirographOverlay::generatePreviewPaths() {
	const double R = outerRadiusSpin_->value();
	const double r = innerRadiusSpin_->value();
	const double d = penDistSpin_->value();
	const bool isHypo = (curveTypeCombo_->currentIndex() == 0);
	const int resolution = resolutionSpin_->value();
	const int lineCount = lineCountSpin_->value();
	const double lineOffset = lineOffsetSpin_->value();

	if (r < std::numeric_limits<double>::epsilon()) return {};

	// Compute the number of full rotations needed to close the curve.
	// Scale to integers, find GCD, then period = 2*PI * (r_scaled / gcd).
	const int R_scaled = static_cast<int>(R * 1000.0);
	const int r_scaled = static_cast<int>(r * 1000.0);
	const int g = std::gcd(R_scaled, r_scaled);
	double periods = (g > 0) ? static_cast<double>(r_scaled) / g : 1.0;
	if (periods > 100.0) periods = 100.0;

	const double tMax = 2.0 * M_PI * periods;

	QPainterPath combinedPath;

	for (int line = 0; line < lineCount; ++line) {
		const double currentD = d + line * lineOffset;
		QPainterPath linePath;

		for (int i = 0; i <= resolution; ++i) {
			const double t = tMax * i / resolution;
			double x, y;

			if (isHypo) {
				x = (R - r) * std::cos(t) + currentD * std::cos((R - r) / r * t);
				y = (R - r) * std::sin(t) - currentD * std::sin((R - r) / r * t);
			} else {
				x = (R + r) * std::cos(t) - currentD * std::cos((R + r) / r * t);
				y = (R + r) * std::sin(t) - currentD * std::sin((R + r) / r * t);
			}

			if (i == 0)
				linePath.moveTo(x, y);
			else
				linePath.lineTo(x, y);
		}

		combinedPath.addPath(linePath);
	}

	if (combinedPath.isEmpty()) return {};
	return {centerInWorkArea(combinedPath)};
}

void SpirographOverlay::commitToCanvas() {
	auto *h = host();
	if (!h->hasStructuredDoc()) return;

	const double R = outerRadiusSpin_->value();
	const double r = innerRadiusSpin_->value();
	const double d = penDistSpin_->value();
	const bool isHypo = (curveTypeCombo_->currentIndex() == 0);
	const int resolution = resolutionSpin_->value();
	const int lineCount = lineCountSpin_->value();
	const double lineOffset = lineOffsetSpin_->value();

	if (r < std::numeric_limits<double>::epsilon()) return;

	const int R_scaled = static_cast<int>(R * 1000.0);
	const int r_scaled = static_cast<int>(r * 1000.0);
	const int g = std::gcd(R_scaled, r_scaled);
	double periods = (g > 0) ? static_cast<double>(r_scaled) / g : 1.0;
	if (periods > 100.0) periods = 100.0;

	const double tMax = 2.0 * M_PI * periods;

	QPainterPath pp;

	for (int line = 0; line < lineCount; ++line) {
		const double currentD = d + line * lineOffset;

		for (int i = 0; i <= resolution; ++i) {
			const double t = tMax * i / resolution;
			double x, y;

			if (isHypo) {
				x = (R - r) * std::cos(t) + currentD * std::cos((R - r) / r * t);
				y = (R - r) * std::sin(t) - currentD * std::sin((R - r) / r * t);
			} else {
				x = (R + r) * std::cos(t) - currentD * std::cos((R + r) / r * t);
				y = (R + r) * std::sin(t) - currentD * std::sin((R + r) / r * t);
			}

			if (i == 0)
				pp.moveTo(x, y);
			else
				pp.lineTo(x, y);
		}
	}

	if (pp.isEmpty()) return;

	laserapp::SvgDocument before = h->currentDocument();
	laserapp::SvgDocument after = h->makeGeneratorBaseDoc();
	const QVector<int> layers = h->ensureGenLayers(after, 1, QStringLiteral("Spirograph"));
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

	h->pushGeneratorCommand(QStringLiteral("Generate Spirograph"), before, after, newIndices);
	h->showStatusMessage(QStringLiteral("Spirograph created: %1, R=%2 r=%3 d=%4")
		.arg(isHypo ? QStringLiteral("Hypotrochoid") : QStringLiteral("Epitrochoid"))
		.arg(R, 0, 'f', 1)
		.arg(r, 0, 'f', 1)
		.arg(d, 0, 'f', 1), 3000);
}
