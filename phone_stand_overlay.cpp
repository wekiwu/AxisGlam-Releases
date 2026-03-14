// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "phone_stand_overlay.h"
#include "mainwindow.h"

#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QtMath>

PhoneStandOverlay::PhoneStandOverlay(GeneratorOverlayHost *host,
									  QWidget *canvasContainer,
									  QWidget *parent)
	: GeneratorOverlay(host, canvasContainer, parent) {}

void PhoneStandOverlay::buildForm(QFormLayout *form) {
	deviceWidthSpin_ = new QDoubleSpinBox(this);
	deviceWidthSpin_->setRange(50.0, 400.0);
	deviceWidthSpin_->setDecimals(1);
	deviceWidthSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Device width:"), deviceWidthSpin_);

	angleSpin_ = new QDoubleSpinBox(this);
	angleSpin_->setRange(30.0, 80.0);
	angleSpin_->setDecimals(0);
	angleSpin_->setSuffix(QStringLiteral(" deg"));
	form->addRow(QStringLiteral("Viewing angle:"), angleSpin_);

	thicknessSpin_ = new QDoubleSpinBox(this);
	thicknessSpin_->setRange(2.0, 12.0);
	thicknessSpin_->setDecimals(1);
	thicknessSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Material thickness:"), thicknessSpin_);

	baseDepthSpin_ = new QDoubleSpinBox(this);
	baseDepthSpin_->setRange(30.0, 200.0);
	baseDepthSpin_->setDecimals(1);
	baseDepthSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Base depth:"), baseDepthSpin_);

	lipHeightSpin_ = new QDoubleSpinBox(this);
	lipHeightSpin_->setRange(3.0, 30.0);
	lipHeightSpin_->setDecimals(1);
	lipHeightSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Lip height:"), lipHeightSpin_);

	kerfSpin_ = new QDoubleSpinBox(this);
	kerfSpin_->setRange(0.0, 5.0);
	kerfSpin_->setDecimals(2);
	kerfSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Kerf:"), kerfSpin_);

	connect(deviceWidthSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(angleSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(thicknessSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(baseDepthSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(lipHeightSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(kerfSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
}

void PhoneStandOverlay::loadSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	deviceWidthSpin_->setValue(s.value(kb + QStringLiteral("deviceWidthMm"), 75.0).toDouble());
	angleSpin_->setValue(s.value(kb + QStringLiteral("angleDeg"), 60.0).toDouble());
	thicknessSpin_->setValue(s.value(kb + QStringLiteral("thicknessMm"), 3.0).toDouble());
	baseDepthSpin_->setValue(s.value(kb + QStringLiteral("baseDepthMm"), 80.0).toDouble());
	lipHeightSpin_->setValue(s.value(kb + QStringLiteral("lipHeightMm"), 10.0).toDouble());
	kerfSpin_->setValue(s.value(kb + QStringLiteral("kerfMm"), 0.10).toDouble());
}

void PhoneStandOverlay::saveSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	s.setValue(kb + QStringLiteral("deviceWidthMm"), deviceWidthSpin_->value());
	s.setValue(kb + QStringLiteral("angleDeg"), angleSpin_->value());
	s.setValue(kb + QStringLiteral("thicknessMm"), thicknessSpin_->value());
	s.setValue(kb + QStringLiteral("baseDepthMm"), baseDepthSpin_->value());
	s.setValue(kb + QStringLiteral("lipHeightMm"), lipHeightSpin_->value());
	s.setValue(kb + QStringLiteral("kerfMm"), kerfSpin_->value());
}

// Build all 3 flat pieces for the phone stand, arranged with gaps for laser cutting.
static QPainterPath makeStandPieces(double deviceWidth, double angle,
									 double thickness, double baseDepth,
									 double lipHeight, double kerf) {
	const double angleRad = qDegreesToRadians(angle);
	const double backHeight = baseDepth * 0.7;
	const double gap = 5.0;

	// Slot in side panel: kerf-compensated width for the back support to insert
	const double slotW = thickness + kerf;
	const double slotH = backHeight * 0.6;

	// Tab on back support: drawn at nominal thickness (kerf naturally narrows it)
	const double tabW = thickness;
	const double tabH = slotH;

	// x4: where the angled rest surface meets the top (y = backHeight).
	// The rest surface rises from the lip at (baseDepth, lipHeight) toward the
	// back at the viewing angle.  Solve for x where y reaches backHeight.
	const double tanA = qTan(angleRad);
	const double x4 = (tanA > 0.01)
		? qBound(0.0, baseDepth - (backHeight - lipHeight) / tanA, baseDepth)
		: 0.0;

	// ---------------------------------------------------------------
	// Side panel (left) -- 7-point outline with slot notch at back-bottom.
	// The slot is a rectangular notch cut from the bottom-back corner so
	// the back support tabs can slide in from below.
	//
	//  (0, backHeight) -------- (x4, backHeight)
	//       |                          \
	//       |                           \  angled rest surface
	//       |                            \
	//  (0, slotH) ___                (baseDepth, lipHeight)
	//             |  |                    |
	//             |  (slotW, 0)----(baseDepth, 0)
	//             (slotW, slotH)
	// ---------------------------------------------------------------
	QPainterPath sidePanel;
	sidePanel.moveTo(0, backHeight);                // back top
	sidePanel.lineTo(0, slotH);                     // down back edge to slot top
	sidePanel.lineTo(slotW, slotH);                 // slot top (inward)
	sidePanel.lineTo(slotW, 0);                     // slot right wall down
	sidePanel.lineTo(baseDepth, 0);                 // bottom edge to front
	sidePanel.lineTo(baseDepth, lipHeight);          // lip (front edge up)
	sidePanel.lineTo(x4, backHeight);                // angled rest surface
	sidePanel.closeSubpath();                        // top edge back to start

	// Right side panel: identical shape, offset to the right
	const double rOff = baseDepth + gap;
	QPainterPath rightPanel;
	rightPanel.moveTo(rOff, backHeight);
	rightPanel.lineTo(rOff, slotH);
	rightPanel.lineTo(rOff + slotW, slotH);
	rightPanel.lineTo(rOff + slotW, 0);
	rightPanel.lineTo(rOff + baseDepth, 0);
	rightPanel.lineTo(rOff + baseDepth, lipHeight);
	rightPanel.lineTo(rOff + x4, backHeight);
	rightPanel.closeSubpath();

	// ---------------------------------------------------------------
	// Back support piece -- rectangle with tab protrusions at bottom edges.
	// Tabs are at the left and right ends; they slide into the side panel slots.
	//
	//  (0, tabH+backH) -------------------- (backW, tabH+backH)
	//       |                                       |
	//       |              body                     |
	//       |                                       |
	//  (0, 0)---+  (tabW, tabH)------(bW-tabW, tabH)  +---(backW, 0)
	//           |   |                          |   |
	//      (tabW,0) +                          + (bW-tabW, 0)
	//
	// ---------------------------------------------------------------
	const double backW = deviceWidth;
	const double backH = backHeight;
	const double bOff = 2.0 * baseDepth + 2.0 * gap;

	QPainterPath backSupport;
	backSupport.moveTo(bOff, tabH + backH);                   // top-left
	backSupport.lineTo(bOff + backW, tabH + backH);            // top-right
	backSupport.lineTo(bOff + backW, 0);                       // right edge down (body + right tab)
	backSupport.lineTo(bOff + backW - tabW, 0);                // right tab bottom-left
	backSupport.lineTo(bOff + backW - tabW, tabH);             // right tab top-left (body bottom)
	backSupport.lineTo(bOff + tabW, tabH);                     // body bottom to left tab top-right
	backSupport.lineTo(bOff + tabW, 0);                        // left tab bottom-right
	backSupport.lineTo(bOff, 0);                               // left edge bottom (left tab)
	backSupport.closeSubpath();                                 // left edge up to top-left

	QPainterPath allPieces;
	allPieces.addPath(sidePanel);
	allPieces.addPath(rightPanel);
	allPieces.addPath(backSupport);

	return allPieces;
}

QVector<QPainterPath> PhoneStandOverlay::generatePreviewPaths() {
	QPainterPath pp = makeStandPieces(
		deviceWidthSpin_->value(), angleSpin_->value(),
		thicknessSpin_->value(), baseDepthSpin_->value(),
		lipHeightSpin_->value(), kerfSpin_->value());

	if (pp.isEmpty()) return {};
	return {centerInWorkArea(pp)};
}

void PhoneStandOverlay::commitToCanvas() {
	auto *h = host();
	if (!h->hasStructuredDoc()) return;

	laserapp::SvgDocument before = h->currentDocument();
	laserapp::SvgDocument after = h->makeGeneratorBaseDoc();
	const QVector<int> layers = h->ensureGenLayers(after, 1, QStringLiteral("PhoneStand"));
	const int layerIdx = layers.isEmpty() ? 0 : layers[0];
	const QColor c = after.layers[layerIdx].color;

	QPainterPath pp = makeStandPieces(
		deviceWidthSpin_->value(), angleSpin_->value(),
		thicknessSpin_->value(), baseDepthSpin_->value(),
		lipHeightSpin_->value(), kerfSpin_->value());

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

	h->pushGeneratorCommand(QStringLiteral("Generate Phone Stand"), before, after, newIndices);
	h->showStatusMessage(QStringLiteral("Phone stand created: %1 mm wide, %2 deg angle")
		.arg(deviceWidthSpin_->value(), 0, 'f', 1)
		.arg(angleSpin_->value(), 0, 'f', 0), 3000);
}
