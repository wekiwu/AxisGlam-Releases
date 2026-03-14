// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "articulated_figure_overlay.h"
#include "mainwindow.h"

#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QPainterPath>
#include <QtMath>

ArticulatedFigureOverlay::ArticulatedFigureOverlay(GeneratorOverlayHost *host,
													QWidget *canvasContainer,
													QWidget *parent)
	: GeneratorOverlay(host, canvasContainer, parent)
{
	setPreviewDebounceMs(50);
}

void ArticulatedFigureOverlay::buildForm(QFormLayout *form)
{
	figureTypeCombo_ = new QComboBox(this);
	figureTypeCombo_->addItem(QStringLiteral("Angel"));
	figureTypeCombo_->addItem(QStringLiteral("Nutcracker"));
	figureTypeCombo_->addItem(QStringLiteral("Reindeer"));
	figureTypeCombo_->addItem(QStringLiteral("Gingerbread Man"));
	form->addRow(QStringLiteral("Figure type:"), figureTypeCombo_);

	heightSpin_ = new QDoubleSpinBox(this);
	heightSpin_->setRange(50.0, 200.0);
	heightSpin_->setDecimals(1);
	heightSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Overall height:"), heightSpin_);

	jointHoleDiaSpin_ = new QDoubleSpinBox(this);
	jointHoleDiaSpin_->setRange(1.5, 5.0);
	jointHoleDiaSpin_->setDecimals(1);
	jointHoleDiaSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Joint hole dia:"), jointHoleDiaSpin_);

	detailLevelCombo_ = new QComboBox(this);
	detailLevelCombo_->addItem(QStringLiteral("Simple"));
	detailLevelCombo_->addItem(QStringLiteral("Detailed"));
	form->addRow(QStringLiteral("Detail level:"), detailLevelCombo_);

	hangingHoleDiaSpin_ = new QDoubleSpinBox(this);
	hangingHoleDiaSpin_->setRange(0.0, 8.0);
	hangingHoleDiaSpin_->setDecimals(1);
	hangingHoleDiaSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Hanging hole dia:"), hangingHoleDiaSpin_);

	connect(figureTypeCombo_, qOverload<int>(&QComboBox::currentIndexChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(heightSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(jointHoleDiaSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(detailLevelCombo_, qOverload<int>(&QComboBox::currentIndexChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(hangingHoleDiaSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
}

void ArticulatedFigureOverlay::loadSettings(QSettings &s)
{
	const QString kb = settingsKeyBase();
	figureTypeCombo_->setCurrentIndex(std::clamp(s.value(kb + QStringLiteral("figureType"), 0).toInt(), 0, 3));
	heightSpin_->setValue(s.value(kb + QStringLiteral("heightMm"), 100.0).toDouble());
	jointHoleDiaSpin_->setValue(s.value(kb + QStringLiteral("jointHoleDiaMm"), 2.5).toDouble());
	detailLevelCombo_->setCurrentIndex(std::clamp(s.value(kb + QStringLiteral("detailLevel"), 0).toInt(), 0, 1));
	hangingHoleDiaSpin_->setValue(s.value(kb + QStringLiteral("hangingHoleDiaMm"), 3.0).toDouble());
}

void ArticulatedFigureOverlay::saveSettings(QSettings &s)
{
	const QString kb = settingsKeyBase();
	s.setValue(kb + QStringLiteral("figureType"), figureTypeCombo_->currentIndex());
	s.setValue(kb + QStringLiteral("heightMm"), heightSpin_->value());
	s.setValue(kb + QStringLiteral("jointHoleDiaMm"), jointHoleDiaSpin_->value());
	s.setValue(kb + QStringLiteral("detailLevel"), detailLevelCombo_->currentIndex());
	s.setValue(kb + QStringLiteral("hangingHoleDiaMm"), hangingHoleDiaSpin_->value());
}

// ---------- Geometry helpers ----------

static void addHole(QPainterPath &path, double cx, double cy, double dia)
{
	if (dia > 0.0)
		path.addEllipse(QPointF(cx, cy), dia / 2.0, dia / 2.0);
}

/// Build a rounded-rectangle (pill shape) centered at the origin.
static QPainterPath makePill(double w, double h)
{
	QPainterPath p;
	const double r = qMin(w, h) / 2.0;
	p.addRoundedRect(-w / 2.0, -h / 2.0, w, h, r, r);
	return p;
}

// ---------- Angel ----------

static QPainterPath buildAngelFigure(double H, double jd, double hd, bool detailed)
{
	QPainterPath result;
	const double gap = 3.0;

	// --- Body piece (head + dress) centered at origin ---
	QPainterPath body;
	const double headR  = H * 0.09;
	const double headCY = -H / 2.0 + headR;
	const double shoulderY     = headCY + headR + H * 0.02;
	const double dressBottomY  = H / 2.0;
	const double shoulderHW    = H * 0.12;
	const double dressBottomHW = H * 0.22;

	// Head circle
	body.addEllipse(QPointF(0.0, headCY), headR, headR);

	// Dress trapezoid
	body.moveTo(-shoulderHW, shoulderY);
	body.lineTo(-dressBottomHW, dressBottomY);
	body.lineTo(dressBottomHW, dressBottomY);
	body.lineTo(shoulderHW, shoulderY);
	body.closeSubpath();

	// Hanging hole at top of head
	if (hd > 0.0)
		addHole(body, 0.0, headCY - headR + hd / 2.0 + 0.8, hd);

	// Shoulder joint holes on body
	const double sjX = shoulderHW - jd / 2.0 - 0.8;
	const double sjY = shoulderY + jd / 2.0 + 0.8;
	addHole(body, -sjX, sjY, jd);
	addHole(body,  sjX, sjY, jd);

	if (detailed) {
		// Eyes
		const double eyeR = headR * 0.12;
		body.addEllipse(QPointF(-headR * 0.30, headCY - headR * 0.08), eyeR, eyeR);
		body.addEllipse(QPointF( headR * 0.30, headCY - headR * 0.08), eyeR, eyeR);
		// Mouth
		body.addEllipse(QPointF(0.0, headCY + headR * 0.30), headR * 0.08, headR * 0.06);
	}

	result.addPath(body);
	const QRectF bodyBR = body.boundingRect();

	// --- Wings (teardrop-ish ellipses) ---
	const double wingRX = H * 0.10;
	const double wingRY = H * 0.16;

	QPainterPath wingL;
	wingL.addEllipse(QPointF(0.0, 0.0), wingRX, wingRY);
	addHole(wingL, wingRX * 0.45, -wingRY * 0.55, jd);

	if (detailed) {
		// Feather detail lines
		for (int i = 1; i <= 3; ++i) {
			const double fy = -wingRY * 0.6 + wingRY * 1.2 * i / 4.0;
			wingL.moveTo(-wingRX * 0.55, fy);
			wingL.lineTo( wingRX * 0.45, fy);
		}
	}

	const QRectF wingBR = wingL.boundingRect();
	const double lwX = bodyBR.left() - gap - wingBR.right();
	const double wingCY = shoulderY;
	result.addPath(wingL.translated(lwX, wingCY));

	QPainterPath wingR;
	wingR.addEllipse(QPointF(0.0, 0.0), wingRX, wingRY);
	addHole(wingR, -wingRX * 0.45, -wingRY * 0.55, jd);

	if (detailed) {
		for (int i = 1; i <= 3; ++i) {
			const double fy = -wingRY * 0.6 + wingRY * 1.2 * i / 4.0;
			wingR.moveTo(-wingRX * 0.45, fy);
			wingR.lineTo( wingRX * 0.55, fy);
		}
	}

	const double rwX = bodyBR.right() + gap - wingBR.left();
	result.addPath(wingR.translated(rwX, wingCY));

	// --- Arms (pill shapes) ---
	const double armL = H * 0.25;
	const double armW = H * 0.055;

	QPainterPath arm = makePill(armW, armL);
	addHole(arm, 0.0, -armL / 2.0 + jd / 2.0 + 1.0, jd);

	const double armY = wingCY + wingRY + gap + armL / 2.0;
	result.addPath(arm.translated(lwX, armY));
	result.addPath(arm.translated(rwX, armY));

	return result;
}

// ---------- Nutcracker ----------

static QPainterPath buildNutcrackerFigure(double H, double jd, double hd, bool detailed)
{
	QPainterPath result;
	const double gap = 3.0;

	// --- Body piece (hat + head + torso) ---
	QPainterPath body;
	const double hatTopY    = -H / 2.0;
	const double hatBaseY   = hatTopY + H * 0.10;
	const double hatHW      = H * 0.07;
	const double headTopY   = hatBaseY;
	const double headBottomY = headTopY + H * 0.14;
	const double headHW     = H * 0.08;
	const double bodyTopY   = headBottomY;
	const double bodyBottomY = bodyTopY + H * 0.36;
	const double bodyHW     = H * 0.11;

	// Hat triangle
	body.moveTo(0.0, hatTopY);
	body.lineTo(-hatHW, hatBaseY);
	body.lineTo(hatHW, hatBaseY);
	body.closeSubpath();

	// Head rectangle
	body.addRect(-headHW, headTopY, headHW * 2.0, headBottomY - headTopY);

	// Body rectangle
	body.addRect(-bodyHW, bodyTopY, bodyHW * 2.0, bodyBottomY - bodyTopY);

	// Hanging hole at top of hat
	if (hd > 0.0)
		addHole(body, 0.0, hatTopY + hd / 2.0 + 0.8, hd);

	// Shoulder joint holes
	const double shY = bodyTopY + jd / 2.0 + 1.5;
	addHole(body, -bodyHW + jd / 2.0 + 1.0, shY, jd);
	addHole(body,  bodyHW - jd / 2.0 - 1.0, shY, jd);

	// Hip joint holes
	const double hipY = bodyBottomY - jd / 2.0 - 1.5;
	addHole(body, -bodyHW + jd / 2.0 + 1.5, hipY, jd);
	addHole(body,  bodyHW - jd / 2.0 - 1.5, hipY, jd);

	if (detailed) {
		// Belt across torso
		const double beltY = bodyTopY + (bodyBottomY - bodyTopY) * 0.55;
		body.addRect(-bodyHW * 0.85, beltY, bodyHW * 1.70, H * 0.02);

		// Eyes
		const double eyeR = headHW * 0.12;
		const double eyeY = headTopY + (headBottomY - headTopY) * 0.35;
		body.addEllipse(QPointF(-headHW * 0.38, eyeY), eyeR, eyeR);
		body.addEllipse(QPointF( headHW * 0.38, eyeY), eyeR, eyeR);

		// Mouth
		const double mouthY = headTopY + (headBottomY - headTopY) * 0.72;
		body.addEllipse(QPointF(0.0, mouthY), headHW * 0.20, headHW * 0.08);
	}

	result.addPath(body);
	const QRectF bodyBR = body.boundingRect();

	// --- Arms ---
	const double armLen = H * 0.22;
	const double armW   = H * 0.05;

	QPainterPath arm;
	if (detailed) {
		// Upper arm + angled forearm
		const double upperH = armLen * 0.55;
		const double foreH  = armLen * 0.50;
		arm.addRect(-armW / 2.0, -armLen / 2.0, armW, upperH);
		const double elbowY = -armLen / 2.0 + upperH;
		arm.moveTo(-armW / 2.0, elbowY);
		arm.lineTo(-armW / 2.0 - armW * 0.3, elbowY + foreH);
		arm.lineTo( armW / 2.0 - armW * 0.3, elbowY + foreH);
		arm.lineTo( armW / 2.0, elbowY);
		arm.closeSubpath();
	} else {
		arm = makePill(armW, armLen);
	}
	addHole(arm, 0.0, -armLen / 2.0 + jd / 2.0 + 1.0, jd);

	const QRectF armBR = arm.boundingRect();
	const double laX = bodyBR.left() - gap - armBR.right();
	const double armCY = bodyTopY + armLen * 0.35;
	result.addPath(arm.translated(laX, armCY));

	const double raX = bodyBR.right() + gap - armBR.left();
	result.addPath(arm.translated(raX, armCY));

	// --- Legs ---
	const double legLen = H * 0.28;
	const double legW   = H * 0.06;

	QPainterPath leg;
	if (detailed) {
		// Leg with boot: wider rectangle at bottom
		leg.addRect(-legW / 2.0, -legLen / 2.0, legW, legLen * 0.75);
		const double bootTop = -legLen / 2.0 + legLen * 0.75;
		leg.addRect(-legW * 0.7, bootTop, legW * 1.4, legLen * 0.25);
	} else {
		leg = makePill(legW, legLen);
	}
	addHole(leg, 0.0, -legLen / 2.0 + jd / 2.0 + 1.0, jd);

	const QRectF legBR = leg.boundingRect();
	const double legY = bodyBR.bottom() + gap - legBR.top();
	const double legSpacing = bodyHW * 0.6;
	result.addPath(leg.translated(-legSpacing, legY));
	result.addPath(leg.translated( legSpacing, legY));

	return result;
}

// ---------- Reindeer ----------

static QPainterPath buildReindeerFigure(double H, double jd, double hd, bool detailed)
{
	QPainterPath result;
	const double gap = 3.0;

	// --- Body piece (horizontal ellipse) ---
	QPainterPath body;
	const double bodyRX = H * 0.20;
	const double bodyRY = H * 0.11;

	body.addEllipse(QPointF(0.0, 0.0), bodyRX, bodyRY);

	// Neck joint hole at top-center of body
	addHole(body, 0.0, -bodyRY + jd / 2.0 + 1.0, jd);

	// Hanging hole at very top of body
	if (hd > 0.0)
		addHole(body, 0.0, -bodyRY + hd / 2.0 + 0.5, hd);

	// Four leg joint holes along the bottom of the body
	const double legJY = bodyRY - jd / 2.0 - 1.0;
	const double frontX = bodyRX * 0.50;
	const double rearX  = bodyRX * 0.50;
	addHole(body, -frontX, legJY, jd);   // front-left
	addHole(body, -frontX + jd + 2.0, legJY, jd); // front-right (slightly offset)
	addHole(body,  rearX - jd - 2.0, legJY, jd);  // rear-left
	addHole(body,  rearX, legJY, jd);    // rear-right

	result.addPath(body);
	const QRectF bodyBR = body.boundingRect();

	// --- Head + Antlers piece ---
	QPainterPath head;
	const double headRX = H * 0.06;
	const double headRY = H * 0.08;

	// Head oval
	head.addEllipse(QPointF(0.0, 0.0), headRX, headRY);

	// Antlers: two Y-shapes on top of head
	const double stemW = H * 0.012;
	const double stemH = H * 0.06;
	const double prongSpread = H * 0.035;
	const double prongH = H * 0.05;

	for (int side = -1; side <= 1; side += 2) {
		const double ax = side * headRX * 0.50;
		const double ay = -headRY;

		// Y-shaped antler outline
		QPainterPath antler;
		antler.moveTo(-stemW, 0.0);
		antler.lineTo(-stemW, -stemH);
		antler.lineTo(-prongSpread, -stemH - prongH);
		antler.lineTo(-prongSpread + stemW, -stemH - prongH);
		antler.lineTo(-stemW * 0.2, -stemH);
		antler.lineTo( stemW * 0.2, -stemH);
		antler.lineTo( prongSpread - stemW, -stemH - prongH);
		antler.lineTo( prongSpread, -stemH - prongH);
		antler.lineTo( stemW, -stemH);
		antler.lineTo( stemW, 0.0);
		antler.closeSubpath();

		head.addPath(antler.translated(ax, ay));
	}

	// Neck joint hole at bottom of head
	addHole(head, 0.0, headRY - jd / 2.0 - 0.5, jd);

	if (detailed) {
		// Eye
		const double eyeR = headRX * 0.15;
		head.addEllipse(QPointF(headRX * 0.25, -headRY * 0.15), eyeR, eyeR);
		// Nose
		head.addEllipse(QPointF(headRX * 0.6, headRY * 0.15), eyeR * 0.8, eyeR * 0.8);
	}

	const QRectF headBR = head.boundingRect();
	const double headY = bodyBR.top() - gap - headBR.bottom();
	result.addPath(head.translated(0.0, headY));

	// --- Four legs ---
	const double legLen = H * 0.18;
	const double legW   = H * 0.04;

	QPainterPath leg;
	if (detailed) {
		// Leg with small hoof (wider rectangle at bottom)
		leg.addRect(-legW / 2.0, -legLen / 2.0, legW, legLen * 0.85);
		leg.addRect(-legW * 0.7, -legLen / 2.0 + legLen * 0.85,
					legW * 1.4, legLen * 0.15);
	} else {
		leg = makePill(legW, legLen);
	}
	addHole(leg, 0.0, -legLen / 2.0 + jd / 2.0 + 1.0, jd);

	const QRectF legBR = leg.boundingRect();
	const double legTopY = bodyBR.bottom() + gap - legBR.top();
	const double legStep = legW + gap;
	const double legsStartX = -1.5 * legStep;
	for (int i = 0; i < 4; ++i) {
		result.addPath(leg.translated(legsStartX + i * legStep, legTopY));
	}

	return result;
}

// ---------- Gingerbread Man ----------

static QPainterPath buildGingerbreadManFigure(double H, double jd, double hd, bool detailed)
{
	QPainterPath result;
	const double gap = 3.0;

	// --- Body+Head piece ---
	QPainterPath body;
	const double headR   = H * 0.10;
	const double headCY  = -H / 2.0 + headR;
	const double torsoRX = H * 0.12;
	const double torsoRY = H * 0.20;
	const double torsoCY = headCY + headR + H * 0.02 + torsoRY;

	// Head circle
	body.addEllipse(QPointF(0.0, headCY), headR, headR);

	// Torso oval
	body.addEllipse(QPointF(0.0, torsoCY), torsoRX, torsoRY);

	// Hanging hole at top of head
	if (hd > 0.0)
		addHole(body, 0.0, headCY - headR + hd / 2.0 + 0.8, hd);

	// Shoulder joint holes (upper part of torso, on sides)
	const double shJY = torsoCY - torsoRY + jd / 2.0 + 1.5;
	addHole(body, -torsoRX + jd / 2.0 + 1.0, shJY, jd);
	addHole(body,  torsoRX - jd / 2.0 - 1.0, shJY, jd);

	// Hip joint holes (lower part of torso, on sides)
	const double hipJY = torsoCY + torsoRY - jd / 2.0 - 1.5;
	addHole(body, -torsoRX + jd / 2.0 + 1.0, hipJY, jd);
	addHole(body,  torsoRX - jd / 2.0 - 1.0, hipJY, jd);

	// Button cutouts (3 small circles down the center of the torso)
	const double btnR = H * 0.012;
	for (int i = 0; i < 3; ++i) {
		const double by = torsoCY - torsoRY * 0.45 + torsoRY * 0.45 * i;
		body.addEllipse(QPointF(0.0, by), btnR, btnR);
	}

	if (detailed) {
		// Eyes
		const double eyeR = headR * 0.12;
		body.addEllipse(QPointF(-headR * 0.30, headCY - headR * 0.10), eyeR, eyeR);
		body.addEllipse(QPointF( headR * 0.30, headCY - headR * 0.10), eyeR, eyeR);
		// Smile arc (approximated as a small ellipse)
		body.addEllipse(QPointF(0.0, headCY + headR * 0.28), headR * 0.15, headR * 0.06);
		// Icing lines on torso (wavy horizontal lines)
		for (int i = 0; i < 2; ++i) {
			const double iy = torsoCY + torsoRY * 0.20 + torsoRY * 0.25 * i;
			const double iw = torsoRX * 0.70;
			body.moveTo(-iw, iy);
			body.cubicTo(-iw * 0.33, iy - H * 0.01,
						  iw * 0.33, iy + H * 0.01,
						  iw, iy);
		}
	}

	result.addPath(body);
	const QRectF bodyBR = body.boundingRect();

	// --- Arms (rounded rects, slightly wider at hand end for cookie look) ---
	const double armLen = H * 0.22;
	const double armW   = H * 0.055;

	QPainterPath arm;
	if (detailed) {
		// Tapered arm: slightly wider at the hand (bottom)
		arm.moveTo(-armW / 2.0, -armLen / 2.0);
		arm.lineTo(-armW * 0.65, armLen / 2.0);
		arm.lineTo( armW * 0.65, armLen / 2.0);
		arm.lineTo( armW / 2.0, -armLen / 2.0);
		arm.closeSubpath();
		// Round the hand end
		arm.addEllipse(QPointF(0.0, armLen / 2.0), armW * 0.65, armW * 0.35);
	} else {
		arm = makePill(armW, armLen);
	}
	addHole(arm, 0.0, -armLen / 2.0 + jd / 2.0 + 1.0, jd);

	const QRectF armBR = arm.boundingRect();
	const double laX = bodyBR.left() - gap - armBR.right();
	const double armCY = shJY;
	result.addPath(arm.translated(laX, armCY));

	const double raX = bodyBR.right() + gap - armBR.left();
	result.addPath(arm.translated(raX, armCY));

	// --- Legs (rounded rects, slightly wider at foot end) ---
	const double legLen = H * 0.25;
	const double legW   = H * 0.065;

	QPainterPath leg;
	if (detailed) {
		// Tapered leg with wider foot
		leg.moveTo(-legW / 2.0, -legLen / 2.0);
		leg.lineTo(-legW * 0.70, legLen / 2.0);
		leg.lineTo( legW * 0.70, legLen / 2.0);
		leg.lineTo( legW / 2.0, -legLen / 2.0);
		leg.closeSubpath();
		leg.addEllipse(QPointF(0.0, legLen / 2.0), legW * 0.70, legW * 0.40);
	} else {
		leg = makePill(legW, legLen);
	}
	addHole(leg, 0.0, -legLen / 2.0 + jd / 2.0 + 1.0, jd);

	const QRectF legBR = leg.boundingRect();
	const double legY = bodyBR.bottom() + gap - legBR.top();
	const double legSpacing = torsoRX * 0.6;
	result.addPath(leg.translated(-legSpacing, legY));
	result.addPath(leg.translated( legSpacing, legY));

	return result;
}

// ---------- Top-level builder ----------

static QPainterPath buildArticulatedFigure(int figureType, double height,
											double jointHoleDia, double hangingHoleDia,
											int detailLevel)
{
	const bool det = (detailLevel == 1);
	switch (figureType) {
	case 0:  return buildAngelFigure(height, jointHoleDia, hangingHoleDia, det);
	case 1:  return buildNutcrackerFigure(height, jointHoleDia, hangingHoleDia, det);
	case 2:  return buildReindeerFigure(height, jointHoleDia, hangingHoleDia, det);
	case 3:  return buildGingerbreadManFigure(height, jointHoleDia, hangingHoleDia, det);
	default: return {};
	}
}

// ---------- Preview and commit ----------

QVector<QPainterPath> ArticulatedFigureOverlay::generatePreviewPaths()
{
	const int figureType   = figureTypeCombo_->currentIndex();
	const double height    = heightSpin_->value();
	const double jointDia  = jointHoleDiaSpin_->value();
	const int detailLevel  = detailLevelCombo_->currentIndex();
	const double hangDia   = hangingHoleDiaSpin_->value();

	QPainterPath combined = buildArticulatedFigure(
		figureType, height, jointDia, hangDia, detailLevel);

	if (combined.isEmpty()) return {};
	return {centerInWorkArea(combined)};
}

void ArticulatedFigureOverlay::commitToCanvas()
{
	auto *h = host();
	if (!h->hasStructuredDoc()) return;

	const int figureType   = figureTypeCombo_->currentIndex();
	const double height    = heightSpin_->value();
	const double jointDia  = jointHoleDiaSpin_->value();
	const int detailLevel  = detailLevelCombo_->currentIndex();
	const double hangDia   = hangingHoleDiaSpin_->value();

	QPainterPath figurePath = buildArticulatedFigure(
		figureType, height, jointDia, hangDia, detailLevel);

	if (figurePath.isEmpty()) return;

	// Center in work area
	const QRectF wa = h->hostWorkAreaRect();
	const QRectF b = figurePath.boundingRect();
	const QPointF delta(wa.center().x() - b.center().x(),
						wa.center().y() - b.center().y());

	laserapp::SvgDocument before = h->currentDocument();
	laserapp::SvgDocument after = h->makeGeneratorBaseDoc();
	auto layers = h->ensureGenLayers(after, 1, QStringLiteral("Articulated Figure"));

	QVector<int> newIndices;

	{
		laserapp::SvgShape s;
		s.type = laserapp::SvgShapeType::Path;
		s.layerIndex = layers[0];
		s.path = figurePath;
		s.translate = delta;
		s.style.stroke = after.layers[layers[0]].color;
		s.style.strokeWidth = 1.0;
		s.style.fillNone = true;
		s.outputEnabled = true;
		newIndices.push_back(after.shapes.size());
		after.shapes.push_back(std::move(s));
	}

	h->pushGeneratorCommand(QStringLiteral("Generate Articulated Figure"), before, after, newIndices);
	h->showStatusMessage(QStringLiteral("Articulated figure created: %1, %2 mm height")
		.arg(figureTypeCombo_->currentText())
		.arg(height, 0, 'f', 1), 3000);
}
