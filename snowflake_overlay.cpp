// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "snowflake_overlay.h"
#include "mainwindow.h"

#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QPainterPath>
#include <QRandomGenerator>
#include <QSpinBox>
#include <QTransform>
#include <QtMath>

SnowflakeOverlay::SnowflakeOverlay(GeneratorOverlayHost *host,
								   QWidget *canvasContainer,
								   QWidget *parent)
	: GeneratorOverlay(host, canvasContainer, parent)
{
	setPreviewDebounceMs(80);
}

// ---------- form / settings ----------

void SnowflakeOverlay::buildForm(QFormLayout *form)
{
	diameterSpin_ = new QDoubleSpinBox(this);
	diameterSpin_->setRange(20.0, 300.0);
	diameterSpin_->setDecimals(1);
	diameterSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Diameter:"), diameterSpin_);

	levelsSpin_ = new QSpinBox(this);
	levelsSpin_->setRange(1, 4);
	form->addRow(QStringLiteral("Branch levels:"), levelsSpin_);

	armStyleCombo_ = new QComboBox(this);
	armStyleCombo_->addItem(QStringLiteral("Needle"));
	armStyleCombo_->addItem(QStringLiteral("Dendrite"));
	armStyleCombo_->addItem(QStringLiteral("Plate"));
	armStyleCombo_->addItem(QStringLiteral("Fern"));
	form->addRow(QStringLiteral("Arm style:"), armStyleCombo_);

	branchAngleSpin_ = new QDoubleSpinBox(this);
	branchAngleSpin_->setRange(15.0, 75.0);
	branchAngleSpin_->setDecimals(1);
	branchAngleSpin_->setSuffix(QStringLiteral("\u00B0"));
	form->addRow(QStringLiteral("Branch angle:"), branchAngleSpin_);

	thicknessSpin_ = new QDoubleSpinBox(this);
	thicknessSpin_->setRange(0.5, 5.0);
	thicknessSpin_->setDecimals(2);
	thicknessSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Branch thickness:"), thicknessSpin_);

	holeDiaSpin_ = new QDoubleSpinBox(this);
	holeDiaSpin_->setRange(0.0, 8.0);
	holeDiaSpin_->setDecimals(1);
	holeDiaSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Hanging hole dia:"), holeDiaSpin_);

	holeInsetSpin_ = new QDoubleSpinBox(this);
	holeInsetSpin_->setRange(2.0, 20.0);
	holeInsetSpin_->setDecimals(1);
	holeInsetSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Hanging hole inset:"), holeInsetSpin_);

	seedSpin_ = new QSpinBox(this);
	seedSpin_->setRange(0, 9999);
	form->addRow(QStringLiteral("Seed:"), seedSpin_);

	connect(diameterSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(levelsSpin_, qOverload<int>(&QSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(armStyleCombo_, qOverload<int>(&QComboBox::currentIndexChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(branchAngleSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(thicknessSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(holeDiaSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(holeInsetSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(seedSpin_, qOverload<int>(&QSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
}

void SnowflakeOverlay::loadSettings(QSettings &s)
{
	const QString kb = settingsKeyBase();
	diameterSpin_->setValue(s.value(kb + QStringLiteral("diameterMm"), 100.0).toDouble());
	levelsSpin_->setValue(std::clamp(s.value(kb + QStringLiteral("branchLevels"), 2).toInt(), 1, 4));
	armStyleCombo_->setCurrentIndex(std::clamp(s.value(kb + QStringLiteral("armStyle"), 1).toInt(), 0, 3));
	branchAngleSpin_->setValue(s.value(kb + QStringLiteral("branchAngleDeg"), 60.0).toDouble());
	thicknessSpin_->setValue(s.value(kb + QStringLiteral("branchThicknessMm"), 1.5).toDouble());
	holeDiaSpin_->setValue(s.value(kb + QStringLiteral("hangingHoleDiaMm"), 3.0).toDouble());
	holeInsetSpin_->setValue(s.value(kb + QStringLiteral("hangingHoleInsetMm"), 5.0).toDouble());
	seedSpin_->setValue(std::clamp(s.value(kb + QStringLiteral("seed"), 0).toInt(), 0, 9999));
}

void SnowflakeOverlay::saveSettings(QSettings &s)
{
	const QString kb = settingsKeyBase();
	s.setValue(kb + QStringLiteral("diameterMm"), diameterSpin_->value());
	s.setValue(kb + QStringLiteral("branchLevels"), levelsSpin_->value());
	s.setValue(kb + QStringLiteral("armStyle"), armStyleCombo_->currentIndex());
	s.setValue(kb + QStringLiteral("branchAngleDeg"), branchAngleSpin_->value());
	s.setValue(kb + QStringLiteral("branchThicknessMm"), thicknessSpin_->value());
	s.setValue(kb + QStringLiteral("hangingHoleDiaMm"), holeDiaSpin_->value());
	s.setValue(kb + QStringLiteral("hangingHoleInsetMm"), holeInsetSpin_->value());
	s.setValue(kb + QStringLiteral("seed"), seedSpin_->value());
}

// ---------- snowflake geometry ----------

/// Recursively build the skeleton path for a single arm segment.
///
/// @param skeleton   Output path that line/curve segments are appended to.
/// @param start      Starting point of this segment.
/// @param dirRad     Direction of travel in radians.
/// @param length     Length of this segment.
/// @param level      Current recursion depth (1 = trunk).
/// @param maxLevel   Maximum recursion depth (user-chosen branch levels).
/// @param armStyle   0 Needle, 1 Dendrite, 2 Plate, 3 Fern.
/// @param branchRad  Angle in radians at which sub-branches fork from parent.
/// @param rng        Seeded RNG for deterministic sub-branch length variation.
static void buildArmSkeleton(QPainterPath &skeleton,
							 const QPointF &start, double dirRad, double length,
							 int level, int maxLevel, int armStyle,
							 double branchRad, QRandomGenerator &rng)
{
	const QPointF end(start.x() + length * qCos(dirRad),
					  start.y() + length * qSin(dirRad));

	// --- draw this segment ---
	if (armStyle == 3) {
		// Fern: curved frond using a quadratic Bezier
		const QPointF mid((start.x() + end.x()) * 0.5,
						  (start.y() + end.y()) * 0.5);
		const double perpOff = length * 0.15;
		const double perpRad = dirRad + qDegreesToRadians(90.0);
		const QPointF ctrl(mid.x() + perpOff * qCos(perpRad),
						   mid.y() + perpOff * qSin(perpRad));
		skeleton.moveTo(start);
		skeleton.quadTo(ctrl, end);
	} else {
		// Needle / Dendrite / Plate: straight line
		skeleton.moveTo(start);
		skeleton.lineTo(end);
	}

	// --- style-specific decorations ---

	// Dendrite: perpendicular barbs at each segment endpoint
	if (armStyle == 1) {
		const double barbLen = length * 0.15;
		const double perpRad = dirRad + qDegreesToRadians(90.0);
		skeleton.moveTo(end);
		skeleton.lineTo(end.x() + barbLen * qCos(perpRad),
						end.y() + barbLen * qSin(perpRad));
		skeleton.moveTo(end);
		skeleton.lineTo(end.x() - barbLen * qCos(perpRad),
						end.y() - barbLen * qSin(perpRad));
	}

	// Plate: hexagonal plate at the tips of the deepest branches
	if (armStyle == 2 && level == maxLevel) {
		const double plateR = length * 0.3;
		const double hexStep = qDegreesToRadians(60.0);
		QPointF first;
		for (int i = 0; i < 6; ++i) {
			const double a = i * hexStep;
			const QPointF p(end.x() + plateR * qCos(a),
							end.y() + plateR * qSin(a));
			if (i == 0) {
				skeleton.moveTo(p);
				first = p;
			} else {
				skeleton.lineTo(p);
			}
		}
		skeleton.lineTo(first);
	}

	// --- recurse into sub-branches ---
	if (level < maxLevel) {
		constexpr double spawnFracs[] = {0.33, 0.55, 0.78};
		for (int s = 0; s < 3; ++s) {
			const double frac = spawnFracs[s];
			const QPointF branchStart(start.x() + length * frac * qCos(dirRad),
									  start.y() + length * frac * qSin(dirRad));

			// Sub-branch length ~60 % of parent, varied +-20 % by seed
			const double variation = 1.0 + (rng.bounded(41) - 20) / 100.0;
			const double subLen = length * 0.6 * variation;

			buildArmSkeleton(skeleton, branchStart, dirRad + branchRad,
							 subLen, level + 1, maxLevel, armStyle, branchRad, rng);
			buildArmSkeleton(skeleton, branchStart, dirRad - branchRad,
							 subLen, level + 1, maxLevel, armStyle, branchRad, rng);
		}
	}
}

QPainterPath SnowflakeOverlay::buildSnowflakePath() const
{
	const double radius = diameterSpin_->value() / 2.0;
	const int levels = levelsSpin_->value();
	const int armStyle = armStyleCombo_->currentIndex();
	const double branchRad = qDegreesToRadians(branchAngleSpin_->value());
	const double thickness = thicknessSpin_->value();
	const double holeDia = holeDiaSpin_->value();
	const double holeInset = holeInsetSpin_->value();
	const int seed = seedSpin_->value();

	// Build skeleton for one arm pointing upward (-90 deg in screen coords)
	QPainterPath skeleton;
	QRandomGenerator rng(static_cast<quint32>(seed));
	buildArmSkeleton(skeleton, QPointF(0, 0), qDegreesToRadians(-90.0), radius,
					 1, levels, armStyle, branchRad, rng);

	// Stroke the skeleton to give branches their thickness
	QPainterPathStroker stroker;
	stroker.setWidth(thickness);
	stroker.setCapStyle(Qt::RoundCap);
	stroker.setJoinStyle(Qt::RoundJoin);
	QPainterPath strokedArm = stroker.createStroke(skeleton);

	// Apply 6-fold rotational symmetry
	QPainterPath snowflake;
	for (int i = 0; i < 6; ++i) {
		QTransform t;
		t.rotate(i * 60.0);
		snowflake.addPath(t.map(strokedArm));
	}

	// Hanging hole at the top of the snowflake
	if (holeDia > 0.0) {
		const double holeR = holeDia / 2.0;
		const double holeY = -(radius - holeInset);
		snowflake.addEllipse(QPointF(0, holeY), holeR, holeR);
	}

	return snowflake;
}

// ---------- preview / commit ----------

QVector<QPainterPath> SnowflakeOverlay::generatePreviewPaths()
{
	QPainterPath path = buildSnowflakePath();
	if (path.isEmpty()) return {};
	return {centerInWorkArea(path)};
}

void SnowflakeOverlay::commitToCanvas()
{
	auto *h = host();
	if (!h->hasStructuredDoc()) return;

	QPainterPath path = buildSnowflakePath();
	if (path.isEmpty()) return;

	// Centre in work area
	const QRectF wa = h->hostWorkAreaRect();
	const QRectF b = path.boundingRect();
	const QPointF delta(wa.center().x() - b.center().x(),
						wa.center().y() - b.center().y());

	laserapp::SvgDocument before = h->currentDocument();
	laserapp::SvgDocument after = h->makeGeneratorBaseDoc();
	auto layers = h->ensureGenLayers(after, 1, QStringLiteral("Snowflake"));

	QVector<int> newIndices;

	{
		laserapp::SvgShape s;
		s.type = laserapp::SvgShapeType::Path;
		s.layerIndex = layers[0];
		s.path = path;
		s.translate = delta;
		s.style.stroke = after.layers[layers[0]].color;
		s.style.strokeWidth = 1.0;
		s.style.fillNone = true;
		s.outputEnabled = true;
		newIndices.push_back(after.shapes.size());
		after.shapes.push_back(std::move(s));
	}

	h->pushGeneratorCommand(QStringLiteral("Generate Snowflake"), before, after, newIndices);
	h->showStatusMessage(QStringLiteral("Snowflake created: %1 mm diameter, %2 branch levels, %3 style")
		.arg(diameterSpin_->value(), 0, 'f', 1)
		.arg(levelsSpin_->value())
		.arg(armStyleCombo_->currentText()), 3000);
}
