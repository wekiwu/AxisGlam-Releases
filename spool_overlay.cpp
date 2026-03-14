// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "spool_overlay.h"
#include "mainwindow.h"

#include <QCheckBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QSpinBox>
#include <QtMath>

// ---------------------------------------------------------------------------
// Helpers
// ---------------------------------------------------------------------------

// Stadium (oblong / rounded rectangle) centered at origin, long axis along X.
// `length` is the total end-to-end extent; `width` is the narrow dimension.
static QPainterPath makeStadium(double length, double width) {
	QPainterPath p;
	if (length <= 0.0 || width <= 0.0) return p;

	const double r = width / 2.0;
	const double halfStraight = (length - width) / 2.0;

	if (halfStraight <= 0.0) {
		p.addEllipse(QPointF(0, 0), r, r);
		return p;
	}

	// Trace clockwise starting at top-left of straight section.
	p.moveTo(-halfStraight, -r);
	p.lineTo(halfStraight, -r);
	// Right semicircle (top -> bottom)
	p.arcTo(halfStraight - r, -r, width, width, 90.0, -180.0);
	p.lineTo(-halfStraight, r);
	// Left semicircle (bottom -> top)
	p.arcTo(-halfStraight - r, -r, width, width, 270.0, -180.0);
	p.closeSubpath();
	return p;
}

// ---------------------------------------------------------------------------
// SpoolOverlay
// ---------------------------------------------------------------------------

SpoolOverlay::SpoolOverlay(GeneratorOverlayHost *host,
						   QWidget *canvasContainer,
						   QWidget *parent)
	: GeneratorOverlay(host, canvasContainer, parent) {}

void SpoolOverlay::buildForm(QFormLayout *form) {
	discDiaSpin_ = new QDoubleSpinBox(this);
	discDiaSpin_->setRange(30.0, 300.0);
	discDiaSpin_->setDecimals(1);
	discDiaSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Disc diameter:"), discDiaSpin_);

	hubDiaSpin_ = new QDoubleSpinBox(this);
	hubDiaSpin_->setRange(10.0, 100.0);
	hubDiaSpin_->setDecimals(1);
	hubDiaSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Hub diameter:"), hubDiaSpin_);

	hubWidthSpin_ = new QDoubleSpinBox(this);
	hubWidthSpin_->setRange(5.0, 100.0);
	hubWidthSpin_->setDecimals(1);
	hubWidthSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Hub width:"), hubWidthSpin_);

	boreDiaSpin_ = new QDoubleSpinBox(this);
	boreDiaSpin_->setRange(2.0, 20.0);
	boreDiaSpin_->setDecimals(1);
	boreDiaSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Bore diameter:"), boreDiaSpin_);

	thicknessSpin_ = new QDoubleSpinBox(this);
	thicknessSpin_->setRange(1.0, 12.0);
	thicknessSpin_->setDecimals(1);
	thicknessSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Thickness:"), thicknessSpin_);

	spokeCutoutsCheck_ = new QCheckBox(QStringLiteral("Spoke cutouts"), this);
	form->addRow(QString(), spokeCutoutsCheck_);

	spokeCountSpin_ = new QSpinBox(this);
	spokeCountSpin_->setRange(3, 12);
	form->addRow(QStringLiteral("Spoke count:"), spokeCountSpin_);

	kerfSpin_ = new QDoubleSpinBox(this);
	kerfSpin_->setRange(0.0, 1.0);
	kerfSpin_->setDecimals(2);
	kerfSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Kerf:"), kerfSpin_);

	connect(discDiaSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(hubDiaSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(hubWidthSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(boreDiaSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(thicknessSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(spokeCutoutsCheck_, &QCheckBox::toggled,
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(spokeCountSpin_, qOverload<int>(&QSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(kerfSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);

	// Enable/disable spoke count based on checkbox
	connect(spokeCutoutsCheck_, &QCheckBox::toggled,
			spokeCountSpin_, &QWidget::setEnabled);
}

void SpoolOverlay::loadSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	discDiaSpin_->setValue(s.value(kb + QStringLiteral("discDiaMm"), 80.0).toDouble());
	hubDiaSpin_->setValue(s.value(kb + QStringLiteral("hubDiaMm"), 30.0).toDouble());
	hubWidthSpin_->setValue(s.value(kb + QStringLiteral("hubWidthMm"), 25.0).toDouble());
	boreDiaSpin_->setValue(s.value(kb + QStringLiteral("boreDiaMm"), 6.0).toDouble());
	thicknessSpin_->setValue(s.value(kb + QStringLiteral("thicknessMm"), 3.0).toDouble());
	spokeCutoutsCheck_->setChecked(s.value(kb + QStringLiteral("spokeCutouts"), true).toBool());
	spokeCountSpin_->setValue(
		std::clamp(s.value(kb + QStringLiteral("spokeCount"), 6).toInt(), 3, 12));
	kerfSpin_->setValue(s.value(kb + QStringLiteral("kerfMm"), 0.1).toDouble());
}

void SpoolOverlay::saveSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	s.setValue(kb + QStringLiteral("discDiaMm"), discDiaSpin_->value());
	s.setValue(kb + QStringLiteral("hubDiaMm"), hubDiaSpin_->value());
	s.setValue(kb + QStringLiteral("hubWidthMm"), hubWidthSpin_->value());
	s.setValue(kb + QStringLiteral("boreDiaMm"), boreDiaSpin_->value());
	s.setValue(kb + QStringLiteral("thicknessMm"), thicknessSpin_->value());
	s.setValue(kb + QStringLiteral("spokeCutouts"), spokeCutoutsCheck_->isChecked());
	s.setValue(kb + QStringLiteral("spokeCount"), spokeCountSpin_->value());
	s.setValue(kb + QStringLiteral("kerfMm"), kerfSpin_->value());
}

// ---------------------------------------------------------------------------
// Geometry generation
// ---------------------------------------------------------------------------

QPainterPath SpoolOverlay::buildAllPieces() const {
	const double discDia   = discDiaSpin_->value();
	const double hubDia    = qMin(hubDiaSpin_->value(), discDia - 2.0);
	const double hubWidth  = hubWidthSpin_->value();
	const double boreDia   = qMin(boreDiaSpin_->value(), hubDia - 2.0);
	const double thickness = thicknessSpin_->value();
	const bool   spokes    = spokeCutoutsCheck_->isChecked();
	const int    spokeN    = spokeCountSpin_->value();
	const double kerf      = kerfSpin_->value();

	const double discR = discDia / 2.0;
	const double hubR  = hubDia / 2.0;
	const double boreR = boreDia / 2.0;
	const double k     = kerf / 2.0; // per-side kerf compensation

	if (boreR <= 0.5 || hubR <= boreR || discR <= hubR) return {};

	// Number of hub spacer rings needed to fill the hub width
	const int ringCount = qMax(1, static_cast<int>(qCeil(hubWidth / thickness)));

	// Alignment notch dimensions (proportional, clamped to sensible range)
	const double notchW = qBound(1.5, hubDia * 0.08, 4.0);
	const double notchD = qBound(0.8, qMin(thickness * 0.4, (hubR - boreR) * 0.3), 2.5);

	// Spacing between laid-out pieces
	const double gap = 3.0;

	QPainterPath pp;
	double xPos = 0.0;

	// =======================================================================
	// 1. TWO DISC FLANGES
	// =======================================================================
	for (int f = 0; f < 2; ++f) {
		const double outerPathR = discR + k;   // outer contour expanded for kerf
		const double borePathR  = qMax(0.5, boreR - k); // bore shrunk for kerf
		const double cx = xPos + outerPathR;
		const double cy = 0.0;

		// Outer disc circle
		pp.addEllipse(QPointF(cx, cy), outerPathR, outerPathR);

		// Center bore hole
		pp.addEllipse(QPointF(cx, cy), borePathR, borePathR);

		// Spoke cutouts (elongated ovals between hub and rim)
		if (spokes && spokeN >= 3) {
			const double rimMargin = qMax(3.0, discR * 0.08);
			const double hubMargin = qMax(2.0, hubR * 0.15);
			const double innerCutR = hubR + hubMargin;
			const double outerCutR = discR - rimMargin;

			if (outerCutR > innerCutR + 3.0) {
				const double cutLen = outerCutR - innerCutR;
				const double midR   = (innerCutR + outerCutR) / 2.0;
				const double angStep = 360.0 / spokeN;

				// Tangential width at mid-radius, use ~55% of available arc
				double cutWid = midR * qDegreesToRadians(angStep) * 0.55;
				cutWid = qBound(2.0, cutWid, cutLen * 0.5);

				// Kerf-adjusted cutout dimensions (holes shrink path)
				const double adjLen = qMax(2.0, cutLen - kerf);
				const double adjWid = qMax(1.5, cutWid - kerf);

				for (int i = 0; i < spokeN; ++i) {
					const double angleDeg = angStep * i;
					// Build stadium at origin along X, translate to radial
					// midpoint, rotate into place, then position on disc.
					QPainterPath cutout = makeStadium(adjLen, adjWid);
					QTransform t;
					t.translate(cx, cy);
					t.rotate(angleDeg);
					t.translate(midR, 0.0);
					pp.addPath(t.map(cutout));
				}
			}
		}

		// Alignment notches at hub-diameter circle (0 deg and 180 deg)
		// These rectangular slots match the hub-ring notches for assembly.
		pp.addRect(cx + hubR - notchD / 2.0, cy - notchW / 2.0, notchD, notchW);
		pp.addRect(cx - hubR - notchD / 2.0, cy - notchW / 2.0, notchD, notchW);

		xPos += outerPathR * 2.0 + gap;
	}

	// =======================================================================
	// 2. HUB SPACER RINGS
	// =======================================================================
	for (int r = 0; r < ringCount; ++r) {
		const double outerPathR = hubR + k;
		const double borePathR  = qMax(0.5, boreR - k);
		const double cx = xPos + outerPathR;
		const double cy = 0.0;

		// Outer hub-ring circle
		pp.addEllipse(QPointF(cx, cy), outerPathR, outerPathR);

		// Center bore hole
		pp.addEllipse(QPointF(cx, cy), borePathR, borePathR);

		// Alignment notches at outer edge (matching the flange slots)
		pp.addRect(cx + hubR - notchD / 2.0, cy - notchW / 2.0, notchD, notchW);
		pp.addRect(cx - hubR - notchD / 2.0, cy - notchW / 2.0, notchD, notchW);

		xPos += outerPathR * 2.0 + gap;
	}

	return pp;
}

// ---------------------------------------------------------------------------
// Preview
// ---------------------------------------------------------------------------

QVector<QPainterPath> SpoolOverlay::generatePreviewPaths() {
	QPainterPath all = buildAllPieces();
	if (all.isEmpty()) return {};
	return {centerInWorkArea(all)};
}

// ---------------------------------------------------------------------------
// Commit
// ---------------------------------------------------------------------------

void SpoolOverlay::commitToCanvas() {
	auto *h = host();
	if (!h->hasStructuredDoc()) return;

	QPainterPath all = buildAllPieces();
	if (all.isEmpty()) return;

	laserapp::SvgDocument before = h->currentDocument();
	laserapp::SvgDocument after  = h->makeGeneratorBaseDoc();
	const QString name = QStringLiteral("Spool");
	const QVector<int> layers = h->ensureGenLayers(after, 1, name);
	const int layerIdx = layers.isEmpty() ? 0 : layers[0];

	const QRectF  wa = h->hostWorkAreaRect();
	const QRectF  b  = all.boundingRect();
	const QPointF delta(wa.center().x() - b.center().x(),
						wa.center().y() - b.center().y());

	laserapp::SvgShape shape;
	shape.type         = laserapp::SvgShapeType::Path;
	shape.path         = all;
	shape.translate    = delta;
	shape.layerIndex   = layerIdx;
	shape.style.stroke = after.layers[layerIdx].color;
	shape.style.fillNone    = true;
	shape.style.strokeWidth = 1.0;
	shape.outputEnabled     = true;

	QVector<int> newIndices;
	newIndices.push_back(after.shapes.size());
	after.shapes.push_back(std::move(shape));

	const int ringCount = qMax(1, static_cast<int>(
		qCeil(hubWidthSpin_->value() / thicknessSpin_->value())));

	h->pushGeneratorCommand(QStringLiteral("Generate Spool"), before, after, newIndices);
	h->showStatusMessage(
		QStringLiteral("Spool created: %1 mm disc, %2 mm hub, %3 hub ring(s)")
			.arg(discDiaSpin_->value(), 0, 'f', 1)
			.arg(hubDiaSpin_->value(), 0, 'f', 1)
			.arg(ringCount), 4000);
}
