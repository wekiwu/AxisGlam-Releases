// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "wreath_overlay.h"
#include "mainwindow.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFont>
#include <QFormLayout>
#include <QLineEdit>
#include <QPainterPath>
#include <QSpinBox>
#include <QtMath>

WreathOverlay::WreathOverlay(GeneratorOverlayHost *host,
							 QWidget *canvasContainer,
							 QWidget *parent)
	: GeneratorOverlay(host, canvasContainer, parent)
{
	setPreviewDebounceMs(60);
}

void WreathOverlay::buildForm(QFormLayout *form) {
	outerDiameterSpin_ = new QDoubleSpinBox(this);
	outerDiameterSpin_->setRange(50.0, 300.0);
	outerDiameterSpin_->setDecimals(1);
	outerDiameterSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Outer diameter:"), outerDiameterSpin_);

	ringWidthSpin_ = new QDoubleSpinBox(this);
	ringWidthSpin_->setRange(5.0, 30.0);
	ringWidthSpin_->setDecimals(1);
	ringWidthSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Ring width:"), ringWidthSpin_);

	decorationCombo_ = new QComboBox(this);
	decorationCombo_->addItem(QStringLiteral("Holly Leaves"));
	decorationCombo_->addItem(QStringLiteral("Pine Branches"));
	decorationCombo_->addItem(QStringLiteral("Bells"));
	decorationCombo_->addItem(QStringLiteral("Candy Canes"));
	decorationCombo_->addItem(QStringLiteral("None"));
	form->addRow(QStringLiteral("Decoration:"), decorationCombo_);

	decorationCountSpin_ = new QSpinBox(this);
	decorationCountSpin_->setRange(4, 16);
	form->addRow(QStringLiteral("Decoration count:"), decorationCountSpin_);

	bowCheck_ = new QCheckBox(QStringLiteral("Bow at bottom"), this);
	form->addRow(QString(), bowCheck_);

	centerTextEdit_ = new QLineEdit(this);
	centerTextEdit_->setPlaceholderText(QStringLiteral("Optional text"));
	form->addRow(QStringLiteral("Center text:"), centerTextEdit_);

	hangingHoleDiaSpin_ = new QDoubleSpinBox(this);
	hangingHoleDiaSpin_->setRange(0.0, 8.0);
	hangingHoleDiaSpin_->setDecimals(1);
	hangingHoleDiaSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Hanging hole dia:"), hangingHoleDiaSpin_);

	connect(outerDiameterSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(ringWidthSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(decorationCombo_, qOverload<int>(&QComboBox::currentIndexChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(decorationCountSpin_, qOverload<int>(&QSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(bowCheck_, &QCheckBox::toggled,
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(centerTextEdit_, &QLineEdit::textChanged,
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(hangingHoleDiaSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
}

void WreathOverlay::loadSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	outerDiameterSpin_->setValue(s.value(kb + QStringLiteral("outerDiameterMm"), 120.0).toDouble());
	ringWidthSpin_->setValue(s.value(kb + QStringLiteral("ringWidthMm"), 12.0).toDouble());
	decorationCombo_->setCurrentIndex(std::clamp(s.value(kb + QStringLiteral("decoration"), 0).toInt(), 0, 4));
	decorationCountSpin_->setValue(std::clamp(s.value(kb + QStringLiteral("decorationCount"), 8).toInt(), 4, 16));
	bowCheck_->setChecked(s.value(kb + QStringLiteral("bow"), true).toBool());
	centerTextEdit_->setText(s.value(kb + QStringLiteral("centerText"), QString()).toString());
	hangingHoleDiaSpin_->setValue(s.value(kb + QStringLiteral("hangingHoleDiaMm"), 3.0).toDouble());
}

void WreathOverlay::saveSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	s.setValue(kb + QStringLiteral("outerDiameterMm"), outerDiameterSpin_->value());
	s.setValue(kb + QStringLiteral("ringWidthMm"), ringWidthSpin_->value());
	s.setValue(kb + QStringLiteral("decoration"), decorationCombo_->currentIndex());
	s.setValue(kb + QStringLiteral("decorationCount"), decorationCountSpin_->value());
	s.setValue(kb + QStringLiteral("bow"), bowCheck_->isChecked());
	s.setValue(kb + QStringLiteral("centerText"), centerTextEdit_->text());
	s.setValue(kb + QStringLiteral("hangingHoleDiaMm"), hangingHoleDiaSpin_->value());
}

// ---------- Wreath geometry helpers ----------

/// Add holly leaves and berries at the given position on the ring.
/// Three elliptical leaves fanned out along the ring tangent, plus 3 berries.
static void addHollyLeaves(QPainterPath &path, double cx, double cy,
						   double angleRad, double leafLen)
{
	const double leafW = leafLen / 3.0;
	const double berryR = leafLen * 0.12;

	// Three leaves fanned at -30, 0, +30 degrees relative to ring tangent
	for (int i = -1; i <= 1; ++i) {
		const double fanOffset = qDegreesToRadians(i * 30.0);
		const double leafAngle = angleRad + fanOffset;
		const double lx = cx + (leafLen * 0.5) * qCos(leafAngle);
		const double ly = cy + (leafLen * 0.5) * qSin(leafAngle);

		QPainterPath leaf;
		leaf.addEllipse(QPointF(0, 0), leafLen * 0.5, leafW * 0.5);

		// Rotate the leaf to align with the fan angle
		QTransform t;
		t.translate(lx, ly);
		t.rotateRadians(leafAngle);
		path.addPath(t.map(leaf));
	}

	// Three small berries clustered at the base of the leaves
	for (int i = -1; i <= 1; ++i) {
		const double bAngle = angleRad + qDegreesToRadians(i * 15.0);
		const double bx = cx + berryR * 2.5 * qCos(bAngle);
		const double by = cy + berryR * 2.5 * qSin(bAngle);
		path.addEllipse(QPointF(bx, by), berryR, berryR);
	}
}

/// Add a pine branch (fishbone pattern) at the given position.
/// Center spine along the ring tangent with angled barbs.
static void addPineBranch(QPainterPath &path, double cx, double cy,
						  double angleRad, double branchLen)
{
	const double spineHalf = branchLen * 0.5;
	const double cosA = qCos(angleRad);
	const double sinA = qSin(angleRad);

	// Spine line along the tangent direction
	const double x0 = cx - spineHalf * cosA;
	const double y0 = cy - spineHalf * sinA;
	const double x1 = cx + spineHalf * cosA;
	const double y1 = cy + spineHalf * sinA;
	path.moveTo(x0, y0);
	path.lineTo(x1, y1);

	// Barbs along the spine at ~30 degrees, alternating sides
	const int barbCount = 5;
	const double barbLen = branchLen * 0.25;
	const double barbAngle = qDegreesToRadians(30.0);
	for (int i = 0; i < barbCount; ++i) {
		const double t = (i + 1.0) / (barbCount + 1.0);
		const double bx = x0 + t * (x1 - x0);
		const double by = y0 + t * (y1 - y0);

		// Two barbs per position, one on each side
		for (int side = -1; side <= 1; side += 2) {
			const double barbDir = angleRad + side * (M_PI / 2.0 - barbAngle);
			const double ex = bx + barbLen * qCos(barbDir);
			const double ey = by + barbLen * qSin(barbDir);
			path.moveTo(bx, by);
			path.lineTo(ex, ey);
		}
	}
}

/// Add a bell silhouette at the given position.
/// Dome arc on top + rectangular body + clapper.
static void addBell(QPainterPath &path, double cx, double cy,
					double angleRad, double bellH)
{
	const double bellW = bellH * 0.6;
	const double halfW = bellW * 0.5;
	const double halfH = bellH * 0.5;

	// Build bell in local coordinates (upright), then transform
	QPainterPath bell;
	// Start at bottom-left
	bell.moveTo(-halfW, halfH);
	// Left side up to dome start
	bell.lineTo(-halfW, 0);
	// Dome arc across the top
	bell.cubicTo(-halfW, -halfH * 1.2,
				 halfW, -halfH * 1.2,
				 halfW, 0);
	// Right side down to bottom-right
	bell.lineTo(halfW, halfH);
	// Bottom edge
	bell.lineTo(-halfW, halfH);

	// Clapper: small circle at center-bottom
	const double clapperR = bellW * 0.1;
	bell.addEllipse(QPointF(0, halfH + clapperR), clapperR, clapperR);

	// Transform to position on ring
	QTransform t;
	t.translate(cx, cy);
	t.rotateRadians(angleRad - M_PI / 2.0); // orient outward from ring center
	path.addPath(t.map(bell));
}

/// Add a candy cane (J-shaped hook) at the given position.
/// Straight shaft + semicircular hook at top.
static void addCandyCane(QPainterPath &path, double cx, double cy,
						 double angleRad, double caneLen)
{
	const double hookR = caneLen * 0.2;
	const double shaftLen = caneLen * 0.6;

	QPainterPath cane;
	// Straight shaft going up
	cane.moveTo(0, shaftLen * 0.5);
	cane.lineTo(0, -shaftLen * 0.5);
	// Semicircular hook at top, curving to the right
	cane.arcTo(QRectF(0, -shaftLen * 0.5 - hookR * 2.0, hookR * 2.0, hookR * 2.0),
			   180.0, -180.0);

	// Transform to position on ring
	QTransform t;
	t.translate(cx, cy);
	t.rotateRadians(angleRad - M_PI / 2.0);
	path.addPath(t.map(cane));
}

/// Add a bow silhouette at the bottom of the wreath (6 o'clock).
/// Two loopy ellipses for loops + two curved ribbon tails.
static void addBow(QPainterPath &path, double cx, double cy, double bowSize)
{
	const double loopW = bowSize * 0.45;
	const double loopH = bowSize * 0.3;
	const double tailLen = bowSize * 0.6;

	// Left loop: rotated ellipse
	{
		QPainterPath loop;
		loop.addEllipse(QPointF(0, 0), loopW, loopH);
		QTransform t;
		t.translate(cx - loopW * 0.5, cy);
		t.rotate(-30.0);
		path.addPath(t.map(loop));
	}

	// Right loop: rotated ellipse (mirrored)
	{
		QPainterPath loop;
		loop.addEllipse(QPointF(0, 0), loopW, loopH);
		QTransform t;
		t.translate(cx + loopW * 0.5, cy);
		t.rotate(30.0);
		path.addPath(t.map(loop));
	}

	// Center knot: small circle
	const double knotR = bowSize * 0.1;
	path.addEllipse(QPointF(cx, cy), knotR, knotR);

	// Left ribbon tail
	path.moveTo(cx - knotR, cy + knotR);
	path.cubicTo(cx - bowSize * 0.3, cy + tailLen * 0.5,
				 cx - bowSize * 0.15, cy + tailLen * 0.7,
				 cx - bowSize * 0.35, cy + tailLen);

	// Right ribbon tail
	path.moveTo(cx + knotR, cy + knotR);
	path.cubicTo(cx + bowSize * 0.3, cy + tailLen * 0.5,
				 cx + bowSize * 0.15, cy + tailLen * 0.7,
				 cx + bowSize * 0.35, cy + tailLen);
}

/// Build the wreath geometry into a single QPainterPath centered at (0,0).
static QPainterPath buildWreathPath(double outerRadius, double ringWidth,
									int decorationStyle, int decorationCount,
									bool bow, const QString &centerText,
									double hangingHoleRadius)
{
	QPainterPath path;

	const double innerRadius = outerRadius - ringWidth;

	// 1. Base ring: outer circle minus inner circle
	path.addEllipse(QPointF(0, 0), outerRadius, outerRadius);
	if (innerRadius > 0.5) {
		path.addEllipse(QPointF(0, 0), innerRadius, innerRadius);
	}

	// 2. Decorative elements placed evenly around the ring
	if (decorationStyle != 4 && decorationCount > 0) { // 4 = None
		const double midRadius = outerRadius - ringWidth * 0.5;
		const double elemSize = ringWidth * 0.8;

		for (int i = 0; i < decorationCount; ++i) {
			const double angleDeg = i * (360.0 / decorationCount);
			const double angleRad = qDegreesToRadians(angleDeg);
			// Position on the ring center line
			const double cx = midRadius * qSin(angleRad);
			const double cy = -midRadius * qCos(angleRad);
			// Tangent angle (perpendicular to radial direction)
			const double tangentRad = angleRad;

			switch (decorationStyle) {
			case 0: // Holly Leaves
				addHollyLeaves(path, cx, cy, tangentRad, elemSize);
				break;
			case 1: // Pine Branches
				addPineBranch(path, cx, cy, tangentRad, elemSize);
				break;
			case 2: // Bells
				addBell(path, cx, cy, tangentRad, elemSize);
				break;
			case 3: // Candy Canes
				addCandyCane(path, cx, cy, tangentRad, elemSize);
				break;
			default:
				break;
			}
		}
	}

	// 3. Bow at bottom (6 o'clock position)
	if (bow) {
		const double bowCy = outerRadius;
		const double bowSize = ringWidth * 1.5;
		addBow(path, 0, bowCy, bowSize);
	}

	// 4. Center text
	if (!centerText.isEmpty()) {
		const double textAreaRadius = innerRadius > 1.0 ? innerRadius * 0.7 : outerRadius * 0.3;
		const double fontSize = qMax(4.0, textAreaRadius * 0.5);
		const QFont font(QStringLiteral("Arial"), static_cast<int>(fontSize));

		QPainterPath textPath;
		textPath.addText(0, 0, font, centerText);
		const QRectF tb = textPath.boundingRect();
		// Center the text in the wreath opening
		const double dx = -tb.center().x();
		const double dy = -tb.center().y();
		path.addPath(textPath.translated(dx, dy));
	}

	// 5. Hanging hole at top (12 o'clock)
	if (hangingHoleRadius > 0.1) {
		const double holeY = -outerRadius + hangingHoleRadius + 0.5;
		path.addEllipse(QPointF(0, holeY), hangingHoleRadius, hangingHoleRadius);
	}

	return path;
}

QVector<QPainterPath> WreathOverlay::generatePreviewPaths() {
	const double outerRadius = outerDiameterSpin_->value() / 2.0;
	const double ringW = ringWidthSpin_->value();
	const int decoStyle = decorationCombo_->currentIndex();
	const int decoCount = decorationCountSpin_->value();
	const bool bowEnabled = bowCheck_->isChecked();
	const QString text = centerTextEdit_->text();
	const double holeR = hangingHoleDiaSpin_->value() / 2.0;

	QPainterPath combined = buildWreathPath(
		outerRadius, ringW, decoStyle, decoCount, bowEnabled, text, holeR);

	if (combined.isEmpty()) return {};
	return {centerInWorkArea(combined)};
}

void WreathOverlay::commitToCanvas() {
	auto *h = host();
	if (!h->hasStructuredDoc()) return;

	const double outerRadius = outerDiameterSpin_->value() / 2.0;
	const double ringW = ringWidthSpin_->value();
	const int decoStyle = decorationCombo_->currentIndex();
	const int decoCount = decorationCountSpin_->value();
	const bool bowEnabled = bowCheck_->isChecked();
	const QString text = centerTextEdit_->text();
	const double holeR = hangingHoleDiaSpin_->value() / 2.0;

	QPainterPath wreathPath = buildWreathPath(
		outerRadius, ringW, decoStyle, decoCount, bowEnabled, text, holeR);

	if (wreathPath.isEmpty()) return;

	// Center in work area
	const QRectF wa = h->hostWorkAreaRect();
	const QRectF b = wreathPath.boundingRect();
	const QPointF delta(wa.center().x() - b.center().x(),
						wa.center().y() - b.center().y());

	laserapp::SvgDocument before = h->currentDocument();
	laserapp::SvgDocument after = h->makeGeneratorBaseDoc();
	auto layers = h->ensureGenLayers(after, 1, QStringLiteral("Wreath Ornament"));

	QVector<int> newIndices;

	// Single layer with all wreath geometry
	{
		laserapp::SvgShape s;
		s.type = laserapp::SvgShapeType::Path;
		s.layerIndex = layers[0];
		s.path = wreathPath;
		s.translate = delta;
		s.style.stroke = after.layers[layers[0]].color;
		s.style.strokeWidth = 1.0;
		s.style.fillNone = true;
		s.outputEnabled = true;
		newIndices.push_back(after.shapes.size());
		after.shapes.push_back(std::move(s));
	}

	h->pushGeneratorCommand(QStringLiteral("Generate Wreath Ornament"), before, after, newIndices);
	h->showStatusMessage(QStringLiteral("Wreath ornament created: %1 mm diameter, %2 decorations")
		.arg(outerDiameterSpin_->value(), 0, 'f', 1)
		.arg(decorationCombo_->currentText()), 3000);
}
