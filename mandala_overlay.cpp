// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "mandala_overlay.h"
#include "mainwindow.h"

#include <QDoubleSpinBox>
#include <QSpinBox>
#include <QCheckBox>
#include <QFormLayout>

#include <random>
#include <cmath>

MandalaOverlay::MandalaOverlay(GeneratorOverlayHost *host,
								QWidget *canvasContainer,
								QWidget *parent)
	: GeneratorOverlay(host, canvasContainer, parent) {}

void MandalaOverlay::buildForm(QFormLayout *form) {
	radiusSpin_ = new QDoubleSpinBox(this);
	radiusSpin_->setRange(20.0, 300.0);
	radiusSpin_->setDecimals(1);
	radiusSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Radius:"), radiusSpin_);

	symmetrySpin_ = new QSpinBox(this);
	symmetrySpin_->setRange(3, 24);
	symmetrySpin_->setToolTip(QStringLiteral("Number of times each motif is repeated around the ring"));
	form->addRow(QStringLiteral("Symmetry order:"), symmetrySpin_);

	ringCountSpin_ = new QSpinBox(this);
	ringCountSpin_->setRange(1, 20);
	ringCountSpin_->setToolTip(QStringLiteral("Number of concentric rings"));
	form->addRow(QStringLiteral("Ring count:"), ringCountSpin_);

	detailSpin_ = new QSpinBox(this);
	detailSpin_->setRange(1, 5);
	detailSpin_->setToolTip(QStringLiteral("Higher values add more curves and dots within each motif"));
	form->addRow(QStringLiteral("Detail level:"), detailSpin_);

	seedSpin_ = new QSpinBox(this);
	seedSpin_->setRange(0, 99999);
	seedSpin_->setToolTip(QStringLiteral("Random seed for motif selection"));
	form->addRow(QStringLiteral("Pattern seed:"), seedSpin_);

	outerBorderCheck_ = new QCheckBox(QStringLiteral("Outer border circle"), this);
	form->addRow(outerBorderCheck_);

	connect(radiusSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(symmetrySpin_, qOverload<int>(&QSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(ringCountSpin_, qOverload<int>(&QSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(detailSpin_, qOverload<int>(&QSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(seedSpin_, qOverload<int>(&QSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(outerBorderCheck_, &QCheckBox::toggled,
			this, &GeneratorOverlay::schedulePreviewUpdate);
}

void MandalaOverlay::loadSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	radiusSpin_->setValue(s.value(kb + QStringLiteral("radiusMm"), 60.0).toDouble());
	symmetrySpin_->setValue(std::clamp(s.value(kb + QStringLiteral("symmetry"), 8).toInt(), 3, 24));
	ringCountSpin_->setValue(std::clamp(s.value(kb + QStringLiteral("ringCount"), 5).toInt(), 1, 20));
	detailSpin_->setValue(std::clamp(s.value(kb + QStringLiteral("detail"), 3).toInt(), 1, 5));
	seedSpin_->setValue(std::clamp(s.value(kb + QStringLiteral("seed"), 7777).toInt(), 0, 99999));
	outerBorderCheck_->setChecked(s.value(kb + QStringLiteral("outerBorder"), true).toBool());
}

void MandalaOverlay::saveSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	s.setValue(kb + QStringLiteral("radiusMm"), radiusSpin_->value());
	s.setValue(kb + QStringLiteral("symmetry"), symmetrySpin_->value());
	s.setValue(kb + QStringLiteral("ringCount"), ringCountSpin_->value());
	s.setValue(kb + QStringLiteral("detail"), detailSpin_->value());
	s.setValue(kb + QStringLiteral("seed"), seedSpin_->value());
	s.setValue(kb + QStringLiteral("outerBorder"), outerBorderCheck_->isChecked());
}

// ─── Mandala path construction ────────────────────────────────────────────

QPainterPath MandalaOverlay::buildMandalaPath() const {
	const double radius = radiusSpin_->value();
	const int symOrder = symmetrySpin_->value();
	const int ringCount = ringCountSpin_->value();
	const int detail = detailSpin_->value();
	const int seed = seedSpin_->value();
	const bool outerBorder = outerBorderCheck_->isChecked();

	constexpr double PI = 3.14159265358979323846;
	const double sectorAngle = 2.0 * PI / symOrder;
	const double ringWidth = radius / ringCount;

	QPainterPath mandala;

	// --- Draw each ring ---
	for (int r = 0; r < ringCount; ++r) {
		const double innerR = r * ringWidth;
		const double outerR = (r + 1) * ringWidth;
		const double midR = (innerR + outerR) * 0.5;

		// Ring outline circle
		mandala.addEllipse(QPointF(0.0, 0.0), outerR, outerR);

		// Use seeded RNG to pick motif for this ring
		std::mt19937 rng(static_cast<unsigned>(seed + r));
		std::uniform_int_distribution<int> motifDist(0, 4);
		const int motif = motifDist(rng);

		// Build one motif sector in the angular range [0, sectorAngle]
		QPainterPath sectorPath;

		switch (motif) {
		case 0: { // Petal: ellipse-like shape using cubicTo, oriented radially
			for (int d = 0; d < detail; ++d) {
				const double frac = (detail == 1) ? 0.5 : (d + 1.0) / (detail + 1.0);
				const double petalAngle = sectorAngle * frac;
				const double petalInner = innerR + ringWidth * 0.15;
				const double petalOuter = outerR - ringWidth * 0.1;
				const double petalMid = (petalInner + petalOuter) * 0.5;
				const double petalWidth = ringWidth * 0.18 * (1.0 + 0.3 * d / std::max(detail, 1));

				const double cosA = std::cos(petalAngle);
				const double sinA = std::sin(petalAngle);

				// Tip (outer end of petal)
				const QPointF tip(petalOuter * cosA, petalOuter * sinA);
				// Base (inner end of petal)
				const QPointF base(petalInner * cosA, petalInner * sinA);

				// Perpendicular direction for the bulge
				const double perpX = -sinA;
				const double perpY = cosA;

				// Control points for left and right sides of the petal
				const QPointF cp1(petalMid * cosA + petalWidth * perpX,
								  petalMid * sinA + petalWidth * perpY);
				const QPointF cp2(petalMid * cosA - petalWidth * perpX,
								  petalMid * sinA - petalWidth * perpY);

				sectorPath.moveTo(base);
				sectorPath.cubicTo(cp1, cp1, tip);
				sectorPath.cubicTo(cp2, cp2, base);
			}
			break;
		}
		case 1: { // Teardrop: pointed at inner radius, round at outer
			for (int d = 0; d < detail; ++d) {
				const double frac = (detail == 1) ? 0.5 : (d + 1.0) / (detail + 1.0);
				const double angle = sectorAngle * frac;
				const double cosA = std::cos(angle);
				const double sinA = std::sin(angle);

				const double pointR = innerR + ringWidth * 0.1;
				const double bulgeR = outerR - ringWidth * 0.05;
				const double bulgeWidth = ringWidth * 0.22;

				const QPointF pointed(pointR * cosA, pointR * sinA);
				const QPointF roundCenter(bulgeR * cosA, bulgeR * sinA);

				const double perpX = -sinA;
				const double perpY = cosA;

				const QPointF left(bulgeR * cosA + bulgeWidth * perpX,
								   bulgeR * sinA + bulgeWidth * perpY);
				const QPointF right(bulgeR * cosA - bulgeWidth * perpX,
									bulgeR * sinA - bulgeWidth * perpY);

				// Curved from point to left side, arc across top, back to point
				const double midBulgeR = (pointR + bulgeR) * 0.55;
				const QPointF cpLeft(midBulgeR * cosA + bulgeWidth * 0.7 * perpX,
									 midBulgeR * sinA + bulgeWidth * 0.7 * perpY);
				const QPointF cpRight(midBulgeR * cosA - bulgeWidth * 0.7 * perpX,
									  midBulgeR * sinA - bulgeWidth * 0.7 * perpY);

				sectorPath.moveTo(pointed);
				sectorPath.cubicTo(cpLeft, left, roundCenter);
				sectorPath.cubicTo(right, cpRight, pointed);
			}
			break;
		}
		case 2: { // Arc: curved lines between inner and outer radius
			const int arcCount = detail + 1;
			for (int d = 0; d < arcCount; ++d) {
				const double frac = (arcCount == 1) ? 0.5 : (d + 0.5) / arcCount;
				const double angle = sectorAngle * frac;
				const double cosA = std::cos(angle);
				const double sinA = std::sin(angle);

				const QPointF inner(innerR * cosA, innerR * sinA);
				const QPointF outer(outerR * cosA, outerR * sinA);

				// Bulge the arc sideways
				const double bulgeOffset = ringWidth * 0.3 * ((d % 2 == 0) ? 1.0 : -1.0);
				const double perpX = -sinA;
				const double perpY = cosA;
				const QPointF cp(midR * cosA + bulgeOffset * perpX,
								 midR * sinA + bulgeOffset * perpY);

				sectorPath.moveTo(inner);
				sectorPath.quadTo(cp, outer);
			}
			// Connect inner and outer arc segments
			for (int d = 0; d < arcCount - 1; ++d) {
				const double a1 = sectorAngle * ((d + 0.5) / arcCount);
				const double a2 = sectorAngle * ((d + 1.5) / arcCount);
				const QPointF p1(outerR * std::cos(a1), outerR * std::sin(a1));
				const QPointF p2(outerR * std::cos(a2), outerR * std::sin(a2));
				sectorPath.moveTo(p1);
				sectorPath.lineTo(p2);
				const QPointF q1(innerR * std::cos(a1), innerR * std::sin(a1));
				const QPointF q2(innerR * std::cos(a2), innerR * std::sin(a2));
				sectorPath.moveTo(q1);
				sectorPath.lineTo(q2);
			}
			break;
		}
		case 3: { // Zigzag: zigzag line between inner and outer radius
			const int zigCount = detail * 2 + 1;
			for (int d = 0; d < detail; ++d) {
				const double frac = (detail == 1) ? 0.5 : (d + 1.0) / (detail + 1.0);
				const double baseAngle = sectorAngle * frac;

				QPointF prev(innerR * std::cos(baseAngle), innerR * std::sin(baseAngle));
				sectorPath.moveTo(prev);

				const double zigStep = (outerR - innerR) / zigCount;
				const double zigWidth = sectorAngle * 0.12;

				for (int z = 0; z < zigCount; ++z) {
					const double currR = innerR + (z + 1) * zigStep;
					const double zigAngle = baseAngle + ((z % 2 == 0) ? zigWidth : -zigWidth);
					const QPointF pt(currR * std::cos(zigAngle), currR * std::sin(zigAngle));
					sectorPath.lineTo(pt);
				}
			}
			break;
		}
		case 4: { // Dots: small circles at mid-radius at even spacing
			const int dotCount = detail + 2;
			const double dotRadius = ringWidth * 0.08 * (1.0 + 0.2 * detail);
			for (int d = 0; d < dotCount; ++d) {
				const double frac = (d + 1.0) / (dotCount + 1.0);
				const double angle = sectorAngle * frac;

				// Place dots at multiple radii for higher detail
				const int radialCount = std::min(detail, 3);
				for (int rd = 0; rd < radialCount; ++rd) {
					const double dotR = innerR + ringWidth * (0.25 + 0.5 * rd / std::max(radialCount - 1, 1));
					const double cx = dotR * std::cos(angle);
					const double cy = dotR * std::sin(angle);
					sectorPath.addEllipse(QPointF(cx, cy), dotRadius, dotRadius);
				}
			}
			break;
		}
		} // switch

		// Replicate the sector motif around the full circle
		for (int i = 0; i < symOrder; ++i) {
			QTransform xform;
			xform.rotate(360.0 / symOrder * i);
			mandala.addPath(xform.map(sectorPath));
		}
	}

	// Outer border circle
	if (outerBorder) {
		mandala.addEllipse(QPointF(0.0, 0.0), radius, radius);
	}

	return mandala;
}

// ─── Preview ──────────────────────────────────────────────────────────────

QVector<QPainterPath> MandalaOverlay::generatePreviewPaths() {
	QPainterPath mandala = buildMandalaPath();
	if (mandala.isEmpty()) return {};
	return {centerInWorkArea(mandala)};
}

// ─── Commit ───────────────────────────────────────────────────────────────

void MandalaOverlay::commitToCanvas() {
	auto *h = host();
	if (!h->hasStructuredDoc()) return;

	laserapp::SvgDocument before = h->currentDocument();
	laserapp::SvgDocument after = h->makeGeneratorBaseDoc();
	const QVector<int> layers = h->ensureGenLayers(after, 1, QStringLiteral("Mandala"));
	const int layerIdx = layers.isEmpty() ? 0 : layers[0];
	const QColor c = after.layers[layerIdx].color;

	QPainterPath mandala = buildMandalaPath();

	const QRectF wa = h->hostWorkAreaRect();
	const QRectF b = mandala.boundingRect();
	const QPointF delta(wa.center().x() - b.center().x(), wa.center().y() - b.center().y());

	laserapp::SvgShape shape;
	shape.type = laserapp::SvgShapeType::Path;
	shape.path = mandala;
	shape.translate = delta;
	shape.layerIndex = layerIdx;
	shape.style.stroke = c;
	shape.style.strokeWidth = 1.0;
	shape.style.fillNone = true;
	shape.outputEnabled = true;

	QVector<int> newIndices;
	newIndices.push_back(after.shapes.size());
	after.shapes.push_back(std::move(shape));

	h->pushGeneratorCommand(QStringLiteral("Generate Mandala"), before, after, newIndices);
	h->showStatusMessage(QStringLiteral("Mandala created: %1 rings, %2-fold symmetry")
		.arg(ringCountSpin_->value())
		.arg(symmetrySpin_->value()), 3000);
}
