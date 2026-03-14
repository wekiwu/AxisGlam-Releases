// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "clock_face_overlay.h"
#include "mainwindow.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFont>
#include <QFormLayout>
#include <QPainterPath>
#include <QtMath>

ClockFaceOverlay::ClockFaceOverlay(GeneratorOverlayHost *host,
									QWidget *canvasContainer,
									QWidget *parent)
	: GeneratorOverlay(host, canvasContainer, parent) {}

void ClockFaceOverlay::buildForm(QFormLayout *form) {
	diameterSpin_ = new QDoubleSpinBox(this);
	diameterSpin_->setRange(50.0, 500.0);
	diameterSpin_->setDecimals(1);
	diameterSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Diameter:"), diameterSpin_);

	centerBoreSpin_ = new QDoubleSpinBox(this);
	centerBoreSpin_->setRange(3.0, 15.0);
	centerBoreSpin_->setDecimals(1);
	centerBoreSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Center bore:"), centerBoreSpin_);

	hourMarkerCombo_ = new QComboBox(this);
	hourMarkerCombo_->addItem(QStringLiteral("Lines"));
	hourMarkerCombo_->addItem(QStringLiteral("Dots"));
	hourMarkerCombo_->addItem(QStringLiteral("Roman"));
	hourMarkerCombo_->addItem(QStringLiteral("Arabic"));
	hourMarkerCombo_->addItem(QStringLiteral("None"));
	form->addRow(QStringLiteral("Hour markers:"), hourMarkerCombo_);

	minuteTickCheck_ = new QCheckBox(QStringLiteral("Show minute ticks"), this);
	form->addRow(QString(), minuteTickCheck_);

	outerBorderCheck_ = new QCheckBox(QStringLiteral("Outer border"), this);
	form->addRow(QString(), outerBorderCheck_);

	mountingHoleCheck_ = new QCheckBox(QStringLiteral("Mounting hole"), this);
	form->addRow(QString(), mountingHoleCheck_);

	mountingHoleDiaSpin_ = new QDoubleSpinBox(this);
	mountingHoleDiaSpin_->setRange(2.0, 8.0);
	mountingHoleDiaSpin_->setDecimals(1);
	mountingHoleDiaSpin_->setSuffix(QStringLiteral(" mm"));
	mountingHoleDiaSpin_->setEnabled(false);
	form->addRow(QStringLiteral("Mounting hole dia:"), mountingHoleDiaSpin_);

	connect(diameterSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(centerBoreSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(hourMarkerCombo_, qOverload<int>(&QComboBox::currentIndexChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(minuteTickCheck_, &QCheckBox::toggled,
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(outerBorderCheck_, &QCheckBox::toggled,
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(mountingHoleCheck_, &QCheckBox::toggled,
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(mountingHoleDiaSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);

	connect(mountingHoleCheck_, &QCheckBox::toggled,
			mountingHoleDiaSpin_, &QWidget::setEnabled);
}

void ClockFaceOverlay::loadSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	diameterSpin_->setValue(s.value(kb + QStringLiteral("diameterMm"), 200.0).toDouble());
	centerBoreSpin_->setValue(s.value(kb + QStringLiteral("centerBoreMm"), 8.0).toDouble());
	hourMarkerCombo_->setCurrentIndex(std::clamp(s.value(kb + QStringLiteral("hourMarkers"), 0).toInt(), 0, 4));
	minuteTickCheck_->setChecked(s.value(kb + QStringLiteral("minuteTicks"), true).toBool());
	outerBorderCheck_->setChecked(s.value(kb + QStringLiteral("outerBorder"), true).toBool());
	mountingHoleCheck_->setChecked(s.value(kb + QStringLiteral("mountingHole"), false).toBool());
	mountingHoleDiaSpin_->setValue(s.value(kb + QStringLiteral("mountingHoleDiaMm"), 4.0).toDouble());
}

void ClockFaceOverlay::saveSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	s.setValue(kb + QStringLiteral("diameterMm"), diameterSpin_->value());
	s.setValue(kb + QStringLiteral("centerBoreMm"), centerBoreSpin_->value());
	s.setValue(kb + QStringLiteral("hourMarkers"), hourMarkerCombo_->currentIndex());
	s.setValue(kb + QStringLiteral("minuteTicks"), minuteTickCheck_->isChecked());
	s.setValue(kb + QStringLiteral("outerBorder"), outerBorderCheck_->isChecked());
	s.setValue(kb + QStringLiteral("mountingHole"), mountingHoleCheck_->isChecked());
	s.setValue(kb + QStringLiteral("mountingHoleDiaMm"), mountingHoleDiaSpin_->value());
}

// ---------- Clock face geometry helpers ----------

/// Build the clock face geometry into a single QPainterPath centered at (0,0).
static QPainterPath buildClockFacePath(double radius, double boreRadius,
									   int hourMarkerStyle, bool minuteTicks,
									   bool outerBorder, bool mountingHole,
									   double mountingHoleRadius)
{
	QPainterPath path;

	// 1. Outer circle (border)
	if (outerBorder) {
		path.addEllipse(QPointF(0, 0), radius, radius);
	}

	// 2. Center bore
	path.addEllipse(QPointF(0, 0), boreRadius, boreRadius);

	// 3. Hour markers at 30-degree intervals (12 positions)
	//    Angle 0 = 12 o'clock (top), proceeding clockwise.
	//    In QPainterPath coordinates, Y increases downward, so 12 o'clock is -Y.
	//    We use angle measured from 12 o'clock clockwise:
	//      x =  radius * sin(angle)
	//      y = -radius * cos(angle)

	if (hourMarkerStyle != 4) { // 4 = None
		for (int i = 0; i < 12; ++i) {
			const double angleDeg = i * 30.0;
			const double angleRad = qDegreesToRadians(angleDeg);
			const double sinA = qSin(angleRad);
			const double cosA = qCos(angleRad);

			switch (hourMarkerStyle) {
			case 0: { // Lines: radial lines from 80% to 90% of radius
				const double rInner = radius * 0.80;
				const double rOuter = radius * 0.90;
				path.moveTo(rInner * sinA, -rInner * cosA);
				path.lineTo(rOuter * sinA, -rOuter * cosA);
				break;
			}
			case 1: { // Dots: small circles at 85% of radius
				const double rPos = radius * 0.85;
				const double dotR = radius * 0.02;
				path.addEllipse(QPointF(rPos * sinA, -rPos * cosA), dotR, dotR);
				break;
			}
			case 2: { // Roman numerals
				static const QString romanNumerals[12] = {
					QStringLiteral("XII"), QStringLiteral("I"),   QStringLiteral("II"),
					QStringLiteral("III"), QStringLiteral("IV"),  QStringLiteral("V"),
					QStringLiteral("VI"),  QStringLiteral("VII"), QStringLiteral("VIII"),
					QStringLiteral("IX"),  QStringLiteral("X"),   QStringLiteral("XI")
				};
				const double fontSize = qMax(4.0, radius * 0.10);
				const QFont font(QStringLiteral("Times New Roman"), static_cast<int>(fontSize));
				const double rPos = radius * 0.80;
				const double cx = rPos * sinA;
				const double cy = -rPos * cosA;

				QPainterPath textPath;
				textPath.addText(0, 0, font, romanNumerals[i]);
				const QRectF tb = textPath.boundingRect();
				// Center the text on the computed position
				const double dx = cx - tb.center().x();
				const double dy = cy - tb.center().y();
				path.addPath(textPath.translated(dx, dy));
				break;
			}
			case 3: { // Arabic numerals
				const QString numStr = QString::number(i == 0 ? 12 : i);
				const double fontSize = qMax(4.0, radius * 0.10);
				const QFont font(QStringLiteral("Times New Roman"), static_cast<int>(fontSize));
				const double rPos = radius * 0.80;
				const double cx = rPos * sinA;
				const double cy = -rPos * cosA;

				QPainterPath textPath;
				textPath.addText(0, 0, font, numStr);
				const QRectF tb = textPath.boundingRect();
				const double dx = cx - tb.center().x();
				const double dy = cy - tb.center().y();
				path.addPath(textPath.translated(dx, dy));
				break;
			}
			default:
				break;
			}
		}
	}

	// 4. Minute ticks: 60 short radial lines at 6-degree intervals,
	//    skipping positions where hour markers already exist (every 30 degrees).
	if (minuteTicks) {
		const double rInner = radius * 0.88;
		const double rOuter = radius * 0.92;
		for (int i = 0; i < 60; ++i) {
			// Skip hour marker positions (multiples of 5 minutes = multiples of 30 degrees)
			if (i % 5 == 0) continue;

			const double angleDeg = i * 6.0;
			const double angleRad = qDegreesToRadians(angleDeg);
			const double sinA = qSin(angleRad);
			const double cosA = qCos(angleRad);

			path.moveTo(rInner * sinA, -rInner * cosA);
			path.lineTo(rOuter * sinA, -rOuter * cosA);
		}
	}

	// 5. Mounting hole near the 12 o'clock position (top) at 95% of radius
	if (mountingHole && mountingHoleRadius > 0.5) {
		const double mountY = -radius * 0.95;
		path.addEllipse(QPointF(0, mountY), mountingHoleRadius, mountingHoleRadius);
	}

	return path;
}

QVector<QPainterPath> ClockFaceOverlay::generatePreviewPaths() {
	const double radius = diameterSpin_->value() / 2.0;
	const double boreRadius = centerBoreSpin_->value() / 2.0;
	const int hourStyle = hourMarkerCombo_->currentIndex();
	const bool minTicks = minuteTickCheck_->isChecked();
	const bool border = outerBorderCheck_->isChecked();
	const bool mounting = mountingHoleCheck_->isChecked();
	const double mountR = mountingHoleDiaSpin_->value() / 2.0;

	QPainterPath combined = buildClockFacePath(
		radius, boreRadius, hourStyle, minTicks, border, mounting, mountR);

	if (combined.isEmpty()) return {};
	return {centerInWorkArea(combined)};
}

void ClockFaceOverlay::commitToCanvas() {
	auto *h = host();
	if (!h->hasStructuredDoc()) return;

	const double radius = diameterSpin_->value() / 2.0;
	const double boreRadius = centerBoreSpin_->value() / 2.0;
	const int hourStyle = hourMarkerCombo_->currentIndex();
	const bool minTicks = minuteTickCheck_->isChecked();
	const bool border = outerBorderCheck_->isChecked();
	const bool mounting = mountingHoleCheck_->isChecked();
	const double mountR = mountingHoleDiaSpin_->value() / 2.0;

	QPainterPath clockPath = buildClockFacePath(
		radius, boreRadius, hourStyle, minTicks, border, mounting, mountR);

	if (clockPath.isEmpty()) return;

	// Center in work area
	const QRectF wa = h->hostWorkAreaRect();
	const QRectF b = clockPath.boundingRect();
	const QPointF delta(wa.center().x() - b.center().x(),
						wa.center().y() - b.center().y());

	laserapp::SvgDocument before = h->currentDocument();
	laserapp::SvgDocument after = h->makeGeneratorBaseDoc();
	auto layers = h->ensureGenLayers(after, 1, QStringLiteral("Clock Face"));

	QVector<int> newIndices;

	// Single layer with all clock face geometry
	{
		laserapp::SvgShape s;
		s.type = laserapp::SvgShapeType::Path;
		s.layerIndex = layers[0];
		s.path = clockPath;
		s.translate = delta;
		s.style.stroke = after.layers[layers[0]].color;
		s.style.strokeWidth = 1.0;
		s.style.fillNone = true;
		s.outputEnabled = true;
		newIndices.push_back(after.shapes.size());
		after.shapes.push_back(std::move(s));
	}

	h->pushGeneratorCommand(QStringLiteral("Generate Clock Face"), before, after, newIndices);
	h->showStatusMessage(QStringLiteral("Clock face created: %1 mm diameter, %2 markers")
		.arg(diameterSpin_->value(), 0, 'f', 1)
		.arg(hourMarkerCombo_->currentText()), 3000);
}
