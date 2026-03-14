// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "nameplate_overlay.h"
#include "mainwindow.h"

#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QtMath>

NameplateOverlay::NameplateOverlay(GeneratorOverlayHost *host,
								    QWidget *canvasContainer,
								    QWidget *parent)
	: GeneratorOverlay(host, canvasContainer, parent) {}

QVector<QColor> NameplateOverlay::previewColors() const {
	return {
		QColor(200, 170, 80, 220),  // sign face
		QColor(120, 200, 160, 220)  // support legs
	};
}

void NameplateOverlay::buildForm(QFormLayout *form) {
	widthSpin_ = new QDoubleSpinBox(this);
	widthSpin_->setRange(50.0, 500.0);
	widthSpin_->setDecimals(1);
	widthSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Width:"), widthSpin_);

	heightSpin_ = new QDoubleSpinBox(this);
	heightSpin_->setRange(20.0, 200.0);
	heightSpin_->setDecimals(1);
	heightSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Height:"), heightSpin_);

	thicknessSpin_ = new QDoubleSpinBox(this);
	thicknessSpin_->setRange(1.0, 12.0);
	thicknessSpin_->setDecimals(1);
	thicknessSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Thickness:"), thicknessSpin_);

	borderStyleCombo_ = new QComboBox(this);
	borderStyleCombo_->addItem(QStringLiteral("Rectangle"));
	borderStyleCombo_->addItem(QStringLiteral("Rounded"));
	borderStyleCombo_->addItem(QStringLiteral("Arch"));
	form->addRow(QStringLiteral("Border style:"), borderStyleCombo_);

	borderMarginSpin_ = new QDoubleSpinBox(this);
	borderMarginSpin_->setRange(2.0, 20.0);
	borderMarginSpin_->setDecimals(1);
	borderMarginSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Border margin:"), borderMarginSpin_);

	legStyleCombo_ = new QComboBox(this);
	legStyleCombo_->addItem(QStringLiteral("A-Frame"));
	legStyleCombo_->addItem(QStringLiteral("L-Bracket"));
	form->addRow(QStringLiteral("Leg style:"), legStyleCombo_);

	legAngleSpin_ = new QDoubleSpinBox(this);
	legAngleSpin_->setRange(15.0, 75.0);
	legAngleSpin_->setDecimals(0);
	legAngleSpin_->setSuffix(QStringLiteral(" deg"));
	form->addRow(QStringLiteral("Leg angle:"), legAngleSpin_);

	kerfSpin_ = new QDoubleSpinBox(this);
	kerfSpin_->setRange(0.0, 1.0);
	kerfSpin_->setDecimals(2);
	kerfSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Kerf:"), kerfSpin_);

	connect(widthSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(heightSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(thicknessSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(borderStyleCombo_, qOverload<int>(&QComboBox::currentIndexChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(borderMarginSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(legStyleCombo_, qOverload<int>(&QComboBox::currentIndexChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(legAngleSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(kerfSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
}

void NameplateOverlay::loadSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	widthSpin_->setValue(s.value(kb + QStringLiteral("widthMm"), 200.0).toDouble());
	heightSpin_->setValue(s.value(kb + QStringLiteral("heightMm"), 60.0).toDouble());
	thicknessSpin_->setValue(s.value(kb + QStringLiteral("thicknessMm"), 3.0).toDouble());
	borderStyleCombo_->setCurrentIndex(std::clamp(s.value(kb + QStringLiteral("borderStyle"), 0).toInt(), 0, 2));
	borderMarginSpin_->setValue(s.value(kb + QStringLiteral("borderMarginMm"), 5.0).toDouble());
	legStyleCombo_->setCurrentIndex(std::clamp(s.value(kb + QStringLiteral("legStyle"), 0).toInt(), 0, 1));
	legAngleSpin_->setValue(s.value(kb + QStringLiteral("legAngleDeg"), 30.0).toDouble());
	kerfSpin_->setValue(s.value(kb + QStringLiteral("kerfMm"), 0.10).toDouble());
}

void NameplateOverlay::saveSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	s.setValue(kb + QStringLiteral("widthMm"), widthSpin_->value());
	s.setValue(kb + QStringLiteral("heightMm"), heightSpin_->value());
	s.setValue(kb + QStringLiteral("thicknessMm"), thicknessSpin_->value());
	s.setValue(kb + QStringLiteral("borderStyle"), borderStyleCombo_->currentIndex());
	s.setValue(kb + QStringLiteral("borderMarginMm"), borderMarginSpin_->value());
	s.setValue(kb + QStringLiteral("legStyle"), legStyleCombo_->currentIndex());
	s.setValue(kb + QStringLiteral("legAngleDeg"), legAngleSpin_->value());
	s.setValue(kb + QStringLiteral("kerfMm"), kerfSpin_->value());
}

// ---------------------------------------------------------------------------
// Geometry helpers
// ---------------------------------------------------------------------------

// Build the sign face outline path based on border style.
// Origin is at bottom-left corner of the sign.
static QPainterPath makeSignOutline(double w, double h, int borderStyle) {
	QPainterPath path;
	switch (borderStyle) {
	default:
	case 0: // Rectangle
		path.addRect(0, 0, w, h);
		break;
	case 1: { // Rounded rectangle
		const double r = qMin(h * 0.25, w * 0.1);
		path.addRoundedRect(0, 0, w, h, r, r);
		break;
	}
	case 2: { // Arch (flat bottom, semicircular top)
		// The arch radius equals half the width; the arch center sits at the
		// top of the rectangular portion.  Total height = rectHeight + archRise.
		// We distribute h so the rectangular portion is h minus the arch rise.
		const double archRadius = w / 2.0;
		const double archRise = qMin(archRadius, h * 0.4);
		const double rectH = h - archRise;

		path.moveTo(0, 0);
		path.lineTo(w, 0);
		path.lineTo(w, rectH);
		// Arc from right side to left side over the top
		// arcTo takes (x, y, w, h) of the bounding rect, startAngle, spanAngle
		// Bounding rect of the ellipse for the arch: centered at (w/2, rectH)
		const double arcW = w;
		const double arcH = archRise * 2.0;
		path.arcTo(0, rectH - archRise, arcW, arcH, 0, 180);
		path.closeSubpath();
		break;
	}
	}
	return path;
}

// Build the decorative inner border path (inset from the outline).
static QPainterPath makeSignBorder(double w, double h, int borderStyle, double margin) {
	const double iw = w - 2.0 * margin;
	const double ih = h - 2.0 * margin;
	if (iw <= 0 || ih <= 0) return {};

	QPainterPath path;
	switch (borderStyle) {
	default:
	case 0: // Rectangle
		path.addRect(margin, margin, iw, ih);
		break;
	case 1: { // Rounded
		const double r = qMin(ih * 0.25, iw * 0.1);
		path.addRoundedRect(margin, margin, iw, ih, r, r);
		break;
	}
	case 2: { // Arch
		const double archRadius = w / 2.0;
		const double archRise = qMin(archRadius, h * 0.4);
		const double rectH = h - archRise;

		const double innerArchRise = qMax(0.0, archRise - margin);
		const double innerRectH = rectH - margin;
		if (innerRectH <= 0) break;

		path.moveTo(margin, margin);
		path.lineTo(w - margin, margin);
		path.lineTo(w - margin, innerRectH);
		const double arcW = iw;
		const double arcH = innerArchRise * 2.0;
		path.arcTo(margin, innerRectH - innerArchRise, arcW, arcH, 0, 180);
		path.closeSubpath();
		break;
	}
	}
	return path;
}

// Build sign face with outline, border, and two insertion slots at the bottom.
static QPainterPath makeSignFace(double w, double h, int borderStyle,
								  double margin, double thickness, double kerf) {
	QPainterPath face;

	// Outer outline
	face.addPath(makeSignOutline(w, h, borderStyle));

	// Inner decorative border
	QPainterPath border = makeSignBorder(w, h, borderStyle, margin);
	if (!border.isEmpty())
		face.addPath(border);

	// Two insertion slots near each end of the bottom edge for leg insertion.
	// Each slot is centered horizontally at 15% and 85% of the width.
	// Slot dimensions: width = thickness + kerf, height = h * 0.25
	const double slotW = thickness + kerf;
	const double slotH = h * 0.25;
	const double slotInset = w * 0.15;

	// Left slot
	{
		const double sx = slotInset - slotW / 2.0;
		face.addRect(sx, 0, slotW, slotH);
	}

	// Right slot
	{
		const double sx = (w - slotInset) - slotW / 2.0;
		face.addRect(sx, 0, slotW, slotH);
	}

	return face;
}

// Build a single A-Frame leg piece.
// The leg is a triangle with a slot at the top center to grip the sign.
//   - legHeight: total height of the leg piece
//   - baseWidth: width of the base (bottom edge)
//   - thickness: material thickness (for slot width)
//   - kerf: kerf compensation
// Origin is at bottom-left of the leg.
static QPainterPath makeAFrameLeg(double legHeight, double baseWidth,
								   double thickness, double kerf) {
	const double slotW = thickness + kerf;
	const double slotH = legHeight * 0.35;

	// The triangular leg has a flat bottom of baseWidth, and converges to
	// a narrow top.  We split the top into two halves separated by the slot.
	const double topW = slotW + 4.0; // top is just wider than the slot
	const double topLeft = (baseWidth - topW) / 2.0;
	const double topRight = topLeft + topW;
	const double slotLeft = (baseWidth - slotW) / 2.0;
	const double slotRight = slotLeft + slotW;

	QPainterPath leg;
	leg.moveTo(0, 0);                              // bottom-left
	leg.lineTo(baseWidth, 0);                       // bottom-right
	leg.lineTo(topRight, legHeight);                // top-right outer
	leg.lineTo(slotRight, legHeight);               // slot top-right
	leg.lineTo(slotRight, legHeight - slotH);       // slot bottom-right
	leg.lineTo(slotLeft, legHeight - slotH);        // slot bottom-left
	leg.lineTo(slotLeft, legHeight);                // slot top-left
	leg.lineTo(topLeft, legHeight);                 // top-left outer
	leg.closeSubpath();                             // back to bottom-left

	return leg;
}

// Build a single L-Bracket leg piece.
// An L-shape with a vertical portion (containing a slot for the sign) and
// a horizontal foot for stability.
//   - legHeight: height of the vertical portion
//   - footLength: length of the horizontal foot
//   - thickness: material thickness
//   - kerf: kerf compensation
// Origin is at the bottom-left of the foot.
static QPainterPath makeLBracketLeg(double legHeight, double footLength,
									 double thickness, double kerf) {
	const double slotW = thickness + kerf;
	const double slotH = legHeight * 0.45;
	const double vertW = thickness * 3.0;  // vertical portion width

	// The L-bracket: horizontal foot on the bottom, vertical arm on the left.
	//
	//    (0, legH) ---- (vertW, legH)
	//        |               |
	//        |   slot        |
	//        |               |
	//    (0, vertW) ----(vertW, vertW)
	//                          \-------(footLen, vertW)
	//                                     |
	//                          (footLen, 0)
	//    (0, 0) -------------------------/
	//
	// Actually let's draw a cleaner L:
	// Foot goes along the bottom from (0,0) to (footLength, 0) up to
	// (footLength, thickness) back to (vertW, thickness) then up the
	// vertical arm to (vertW, legHeight) across to (0, legHeight) down.

	const double footH = thickness * 2.0;  // foot thickness

	QPainterPath leg;
	leg.moveTo(0, 0);
	leg.lineTo(footLength, 0);
	leg.lineTo(footLength, footH);
	leg.lineTo(vertW, footH);
	leg.lineTo(vertW, legHeight);
	leg.lineTo(0, legHeight);
	leg.closeSubpath();

	// Vertical slot centered in the vertical arm, opening from the top
	const double slotX = (vertW - slotW) / 2.0;
	const double slotY = legHeight - slotH;
	leg.addRect(slotX, slotY, slotW, slotH);

	return leg;
}

// Arrange all pieces flat with gaps between them.
// Returns two paths: [0] = sign face, [1] = all legs combined.
struct NameplatePieces {
	QPainterPath facePath;
	QPainterPath legsPath;
};

static NameplatePieces makeNameplatePieces(double width, double height,
											double thickness, int borderStyle,
											double margin, int legStyle,
											double legAngleDeg, double kerf) {
	const double gap = 5.0;

	// --- Sign face ---
	QPainterPath face = makeSignFace(width, height, borderStyle, margin, thickness, kerf);

	// --- Support legs ---
	const double legHeight = height * 0.7;
	QPainterPath legs;

	if (legStyle == 0) {
		// A-Frame: base width determined by leg angle
		const double angleRad = qDegreesToRadians(legAngleDeg);
		const double baseWidth = qMax(thickness * 3.0, 2.0 * legHeight * qTan(angleRad));

		QPainterPath leg1 = makeAFrameLeg(legHeight, baseWidth, thickness, kerf);

		// Translate leg 1 below the sign with a gap
		leg1.translate(0, -(legHeight + gap));
		legs.addPath(leg1);

		// Leg 2 next to leg 1
		QPainterPath leg2 = makeAFrameLeg(legHeight, baseWidth, thickness, kerf);
		leg2.translate(baseWidth + gap, -(legHeight + gap));
		legs.addPath(leg2);
	} else {
		// L-Bracket
		const double footLength = height * 0.5;
		const double vertW = thickness * 3.0;

		QPainterPath leg1 = makeLBracketLeg(legHeight, footLength, thickness, kerf);
		leg1.translate(0, -(legHeight + gap));
		legs.addPath(leg1);

		QPainterPath leg2 = makeLBracketLeg(legHeight, footLength, thickness, kerf);
		leg2.translate(qMax(footLength, vertW) + gap, -(legHeight + gap));
		legs.addPath(leg2);
	}

	return {face, legs};
}

QVector<QPainterPath> NameplateOverlay::generatePreviewPaths() {
	const auto pieces = makeNameplatePieces(
		widthSpin_->value(), heightSpin_->value(),
		thicknessSpin_->value(), borderStyleCombo_->currentIndex(),
		borderMarginSpin_->value(), legStyleCombo_->currentIndex(),
		legAngleSpin_->value(), kerfSpin_->value());

	QPainterPath combined;
	combined.addPath(pieces.facePath);
	combined.addPath(pieces.legsPath);
	if (combined.isEmpty()) return {};

	QPainterPath faceCentered = centerInWorkArea(combined);
	// Compute the same offset so we can split face and legs after centering
	const QRectF cb = combined.boundingRect();
	const QRectF wa = host()->hostWorkAreaRect();
	const QPointF delta(wa.center().x() - cb.center().x(),
						wa.center().y() - cb.center().y());

	QPainterPath faceP = pieces.facePath;
	faceP.translate(delta);

	QPainterPath legsP = pieces.legsPath;
	legsP.translate(delta);

	return {faceP, legsP};
}

void NameplateOverlay::commitToCanvas() {
	auto *h = host();
	if (!h->hasStructuredDoc()) return;

	const auto pieces = makeNameplatePieces(
		widthSpin_->value(), heightSpin_->value(),
		thicknessSpin_->value(), borderStyleCombo_->currentIndex(),
		borderMarginSpin_->value(), legStyleCombo_->currentIndex(),
		legAngleSpin_->value(), kerfSpin_->value());

	QPainterPath combined;
	combined.addPath(pieces.facePath);
	combined.addPath(pieces.legsPath);
	if (combined.isEmpty()) return;

	laserapp::SvgDocument before = h->currentDocument();
	laserapp::SvgDocument after = h->makeGeneratorBaseDoc();
	const QVector<int> layers = h->ensureGenLayers(after, 2, QStringLiteral("Nameplate"));

	const QRectF wa = h->hostWorkAreaRect();
	const QRectF cb = combined.boundingRect();
	const QPointF delta(wa.center().x() - cb.center().x(),
						wa.center().y() - cb.center().y());

	QVector<int> newIndices;

	// Layer 0: sign face
	{
		laserapp::SvgShape s;
		s.type = laserapp::SvgShapeType::Path;
		s.path = pieces.facePath;
		s.translate = delta;
		s.layerIndex = layers[0];
		s.style.stroke = after.layers[layers[0]].color;
		s.style.fillNone = true;
		s.style.strokeWidth = 1.0;
		s.outputEnabled = true;
		newIndices.push_back(after.shapes.size());
		after.shapes.push_back(std::move(s));
	}

	// Layer 1: support legs
	{
		laserapp::SvgShape s;
		s.type = laserapp::SvgShapeType::Path;
		s.path = pieces.legsPath;
		s.translate = delta;
		s.layerIndex = layers[1];
		s.style.stroke = after.layers[layers[1]].color;
		s.style.fillNone = true;
		s.style.strokeWidth = 1.0;
		s.outputEnabled = true;
		newIndices.push_back(after.shapes.size());
		after.shapes.push_back(std::move(s));
	}

	h->pushGeneratorCommand(QStringLiteral("Generate Nameplate"), before, after, newIndices);
	h->showStatusMessage(QStringLiteral("Nameplate created: %1 x %2 mm, %3 border, %4 legs")
		.arg(widthSpin_->value(), 0, 'f', 1)
		.arg(heightSpin_->value(), 0, 'f', 1)
		.arg(borderStyleCombo_->currentText())
		.arg(legStyleCombo_->currentText()), 3000);
}
