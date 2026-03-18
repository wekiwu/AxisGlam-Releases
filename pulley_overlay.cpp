// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "pulley_overlay.h"
#include "mainwindow.h"
#include "main_helpers.h"

#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QSpinBox>

#include <cmath>

PulleyOverlay::PulleyOverlay(GeneratorOverlayHost *host,
							 QWidget *canvasContainer,
							 QWidget *parent)
	: GeneratorOverlay(host, canvasContainer, parent) {}

void PulleyOverlay::buildForm(QFormLayout *form) {
	outerDiaSpin_ = new QDoubleSpinBox(this);
	outerDiaSpin_->setRange(10.0, 300.0);
	outerDiaSpin_->setDecimals(1);
	outerDiaSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Outer diameter:"), outerDiaSpin_);

	grooveDiaSpin_ = new QDoubleSpinBox(this);
	grooveDiaSpin_->setRange(8.0, 280.0);
	grooveDiaSpin_->setDecimals(1);
	grooveDiaSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Groove diameter:"), grooveDiaSpin_);

	boreDiaSpin_ = new QDoubleSpinBox(this);
	boreDiaSpin_->setRange(2.0, 50.0);
	boreDiaSpin_->setDecimals(1);
	boreDiaSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Bore diameter:"), boreDiaSpin_);

	thicknessSpin_ = new QDoubleSpinBox(this);
	thicknessSpin_->setRange(1.0, 10.0);
	thicknessSpin_->setDecimals(1);
	thicknessSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Layer thickness:"), thicknessSpin_);

	flangeLayersSpin_ = new QSpinBox(this);
	flangeLayersSpin_->setRange(1, 5);
	form->addRow(QStringLiteral("Flange layers:"), flangeLayersSpin_);

	grooveLayersSpin_ = new QSpinBox(this);
	grooveLayersSpin_->setRange(1, 10);
	form->addRow(QStringLiteral("Groove layers:"), grooveLayersSpin_);

	boreShapeCombo_ = new QComboBox(this);
	boreShapeCombo_->addItems({QStringLiteral("Round"),
							   QStringLiteral("D-Shaft"),
							   QStringLiteral("Hex"),
							   QStringLiteral("Square")});
	form->addRow(QStringLiteral("Bore shape:"), boreShapeCombo_);

	spokeCountSpin_ = new QSpinBox(this);
	spokeCountSpin_->setRange(0, 12);
	spokeCountSpin_->setToolTip(QStringLiteral("0 = solid disc (no spokes)"));
	form->addRow(QStringLiteral("Spoke count:"), spokeCountSpin_);

	connect(outerDiaSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(grooveDiaSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(boreDiaSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(thicknessSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(flangeLayersSpin_, qOverload<int>(&QSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(grooveLayersSpin_, qOverload<int>(&QSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(boreShapeCombo_, qOverload<int>(&QComboBox::currentIndexChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(spokeCountSpin_, qOverload<int>(&QSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
}

void PulleyOverlay::loadSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	outerDiaSpin_->setValue(s.value(kb + QStringLiteral("outerDia"), 60.0).toDouble());
	grooveDiaSpin_->setValue(s.value(kb + QStringLiteral("grooveDia"), 50.0).toDouble());
	boreDiaSpin_->setValue(s.value(kb + QStringLiteral("boreDia"), 8.0).toDouble());
	thicknessSpin_->setValue(s.value(kb + QStringLiteral("thickness"), 3.0).toDouble());
	flangeLayersSpin_->setValue(std::clamp(s.value(kb + QStringLiteral("flangeLayers"), 2).toInt(), 1, 5));
	grooveLayersSpin_->setValue(std::clamp(s.value(kb + QStringLiteral("grooveLayers"), 3).toInt(), 1, 10));
	boreShapeCombo_->setCurrentIndex(std::clamp(s.value(kb + QStringLiteral("boreShape"), 0).toInt(), 0, 3));
	spokeCountSpin_->setValue(std::clamp(s.value(kb + QStringLiteral("spokeCount"), 0).toInt(), 0, 12));
}

void PulleyOverlay::saveSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	s.setValue(kb + QStringLiteral("outerDia"), outerDiaSpin_->value());
	s.setValue(kb + QStringLiteral("grooveDia"), grooveDiaSpin_->value());
	s.setValue(kb + QStringLiteral("boreDia"), boreDiaSpin_->value());
	s.setValue(kb + QStringLiteral("thickness"), thicknessSpin_->value());
	s.setValue(kb + QStringLiteral("flangeLayers"), flangeLayersSpin_->value());
	s.setValue(kb + QStringLiteral("grooveLayers"), grooveLayersSpin_->value());
	s.setValue(kb + QStringLiteral("boreShape"), boreShapeCombo_->currentIndex());
	s.setValue(kb + QStringLiteral("spokeCount"), spokeCountSpin_->value());
}

QPainterPath PulleyOverlay::buildAllPieces() const {
	const double outerDia = outerDiaSpin_->value();
	const double grooveDia = std::min(grooveDiaSpin_->value(), outerDia - 2.0);
	const double boreDia = boreDiaSpin_->value();
	const int flangeLayers = flangeLayersSpin_->value();
	const int grooveLayers = grooveLayersSpin_->value();
	const int boreShape = boreShapeCombo_->currentIndex();
	const int spokeCount = spokeCountSpin_->value();

	const double outerR = outerDia / 2.0;
	const double grooveR = grooveDia / 2.0;
	const double boreR = boreDia / 2.0;

	if (outerR <= boreR + 2.0)
		return {};

	// Alignment notch dimensions (small rectangular indent at disc top edge)
	const double notchW = 2.0;
	const double notchD = 1.5;

	// --- Bore path based on selected shape ---
	auto makeBore = [&]() -> QPainterPath {
		QPainterPath bore;
		switch (boreShape) {
			case 0: // Round
				bore.addEllipse(QPointF(0.0, 0.0), boreR, boreR);
				break;
			case 1: { // D-Shaft – circle with a flat chord on the right side
				QPainterPath circle;
				circle.addEllipse(QPointF(0.0, 0.0), boreR, boreR);
				QPainterPath flat;
				const double flatX = boreR * 0.7;
				flat.addRect(flatX, -boreR - 1.0, boreR, 2.0 * boreR + 2.0);
				bore = main_helpers::safeDiff(circle, flat);
				break;
			}
			case 2: { // Hex – regular hexagon inscribed in bore circle
				const double a60 = M_PI / 3.0;
				for (int i = 0; i < 6; ++i) {
					const double a = a60 * i - M_PI / 6.0;
					const double x = boreR * std::cos(a);
					const double y = boreR * std::sin(a);
					if (i == 0)
						bore.moveTo(x, y);
					else
						bore.lineTo(x, y);
				}
				bore.closeSubpath();
				break;
			}
			case 3: { // Square – inscribed in bore circle (corners on circle)
				const double half = boreR * std::cos(M_PI / 4.0);
				bore.addRect(-half, -half, half * 2.0, half * 2.0);
				break;
			}
		}
		return bore;
	};

	// --- Spoke cutouts (arc-shaped slots between bore and rim) ---
	auto makeSpokeCutouts = [&](double rimR) -> QPainterPath {
		QPainterPath spokes;
		if (spokeCount <= 0)
			return spokes;

		const double innerCutR = boreR + 4.0;
		const double outerCutR = rimR - 3.0;
		if (outerCutR <= innerCutR + 2.0)
			return spokes;

		const double segAngle = 2.0 * M_PI / spokeCount;
		const double cutAngle = segAngle * 0.6; // cutout occupies 60% of each segment
		const int arcPts = 16;

		for (int i = 0; i < spokeCount; ++i) {
			const double midAngle = segAngle * i;
			const double startA = midAngle - cutAngle / 2.0;
			const double endA = midAngle + cutAngle / 2.0;

			QPainterPath cutout;
			// Outer arc from startA to endA
			for (int j = 0; j <= arcPts; ++j) {
				const double a = startA + (endA - startA) * j / arcPts;
				const double x = outerCutR * std::cos(a);
				const double y = outerCutR * std::sin(a);
				if (j == 0)
					cutout.moveTo(x, y);
				else
					cutout.lineTo(x, y);
			}
			// Inner arc from endA back to startA
			for (int j = 0; j <= arcPts; ++j) {
				const double a = endA - (endA - startA) * j / arcPts;
				const double x = innerCutR * std::cos(a);
				const double y = innerCutR * std::sin(a);
				cutout.lineTo(x, y);
			}
			cutout.closeSubpath();
			spokes.addPath(cutout);
		}
		return spokes;
	};

	// --- Build a single disc centered at the origin ---
	auto buildDisc = [&](double radius) -> QPainterPath {
		QPainterPath disc;
		disc.addEllipse(QPointF(0.0, 0.0), radius, radius);

		// Subtract bore hole
		disc = main_helpers::safeDiff(disc, makeBore());

		// Subtract spoke cutouts
		if (spokeCount > 0) {
			QPainterPath spokes = makeSpokeCutouts(radius);
			if (!spokes.isEmpty())
				disc = main_helpers::safeDiff(disc, spokes);
		}

		// Subtract alignment notch at top of disc
		QPainterPath notch;
		notch.addRect(-notchW / 2.0, -radius - 0.01, notchW, notchD + 0.01);
		disc = main_helpers::safeDiff(disc, notch);

		return disc;
	};

	// --- Layout all discs in a grid ---
	// Stack order: flangeLayers + grooveLayers + flangeLayers
	const int totalDiscs = flangeLayers * 2 + grooveLayers;
	const int perRow = std::max(1, static_cast<int>(std::ceil(
		std::sqrt(static_cast<double>(totalDiscs)))));
	const double spacing = 5.0;
	const double cellW = outerDia + spacing;
	const double cellH = outerDia + spacing;

	QPainterPath result;
	int idx = 0;

	// Bottom flange discs (full outer diameter)
	for (int i = 0; i < flangeLayers; ++i, ++idx) {
		QPainterPath disc = buildDisc(outerR);
		const int col = idx % perRow;
		const int row = idx / perRow;
		disc.translate(col * cellW + outerR, row * cellH + outerR);
		result.addPath(disc);
	}

	// Groove discs (smaller diameter)
	for (int i = 0; i < grooveLayers; ++i, ++idx) {
		QPainterPath disc = buildDisc(grooveR);
		const int col = idx % perRow;
		const int row = idx / perRow;
		disc.translate(col * cellW + outerR, row * cellH + outerR);
		result.addPath(disc);
	}

	// Top flange discs (full outer diameter)
	for (int i = 0; i < flangeLayers; ++i, ++idx) {
		QPainterPath disc = buildDisc(outerR);
		const int col = idx % perRow;
		const int row = idx / perRow;
		disc.translate(col * cellW + outerR, row * cellH + outerR);
		result.addPath(disc);
	}

	return result;
}

QVector<QPainterPath> PulleyOverlay::generatePreviewPaths() {
	QPainterPath pp = buildAllPieces();
	if (pp.isEmpty())
		return {};
	return {centerInWorkArea(pp)};
}

void PulleyOverlay::commitToCanvas() {
	auto *h = host();
	if (!h->hasStructuredDoc())
		return;

	QPainterPath pp = buildAllPieces();
	if (pp.isEmpty())
		return;

	laserapp::SvgDocument before = h->currentDocument();
	laserapp::SvgDocument after = h->makeGeneratorBaseDoc();
	const QVector<int> layers = h->ensureGenLayers(after, 1, QStringLiteral("Pulley"));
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

	const int totalDiscs = flangeLayersSpin_->value() * 2 + grooveLayersSpin_->value();
	h->pushGeneratorCommand(QStringLiteral("Generate Pulley"), before, after, newIndices);
	h->showStatusMessage(QStringLiteral("Pulley created: %1mm outer, %2mm groove, %3 discs")
		.arg(outerDiaSpin_->value(), 0, 'f', 1)
		.arg(grooveDiaSpin_->value(), 0, 'f', 1)
		.arg(totalDiscs), 3000);
}
