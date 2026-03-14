// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "picture_frame_overlay.h"
#include "mainwindow.h"

#include <QCheckBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QtMath>

PictureFrameOverlay::PictureFrameOverlay(GeneratorOverlayHost *host,
										  QWidget *canvasContainer,
										  QWidget *parent)
	: GeneratorOverlay(host, canvasContainer, parent) {}

QVector<QColor> PictureFrameOverlay::previewColors() const {
	return {
		QColor(170, 120, 80, 220),   // frame front
		QColor(120, 170, 80, 220),   // backing panel
		QColor(80, 120, 170, 220)    // stand
	};
}

void PictureFrameOverlay::buildForm(QFormLayout *form) {
	photoWidthSpin_ = new QDoubleSpinBox(this);
	photoWidthSpin_->setRange(20.0, 500.0);
	photoWidthSpin_->setDecimals(1);
	photoWidthSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Photo width:"), photoWidthSpin_);

	photoHeightSpin_ = new QDoubleSpinBox(this);
	photoHeightSpin_->setRange(20.0, 500.0);
	photoHeightSpin_->setDecimals(1);
	photoHeightSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Photo height:"), photoHeightSpin_);

	frameWidthSpin_ = new QDoubleSpinBox(this);
	frameWidthSpin_->setRange(5.0, 60.0);
	frameWidthSpin_->setDecimals(1);
	frameWidthSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Frame width:"), frameWidthSpin_);

	thicknessSpin_ = new QDoubleSpinBox(this);
	thicknessSpin_->setRange(1.0, 12.0);
	thicknessSpin_->setDecimals(1);
	thicknessSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Thickness:"), thicknessSpin_);

	standCheck_ = new QCheckBox(QStringLiteral("Include stand"), this);
	form->addRow(QString(), standCheck_);

	standAngleSpin_ = new QDoubleSpinBox(this);
	standAngleSpin_->setRange(15.0, 45.0);
	standAngleSpin_->setDecimals(0);
	standAngleSpin_->setSuffix(QStringLiteral(" deg"));
	standAngleSpin_->setEnabled(false);
	form->addRow(QStringLiteral("Stand angle:"), standAngleSpin_);

	kerfSpin_ = new QDoubleSpinBox(this);
	kerfSpin_->setRange(0.0, 1.0);
	kerfSpin_->setDecimals(2);
	kerfSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Kerf:"), kerfSpin_);

	// Connect all widget signals to live preview update
	connect(photoWidthSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(photoHeightSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(frameWidthSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(thicknessSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(standCheck_, &QCheckBox::toggled,
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(standAngleSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(kerfSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);

	// Enable/disable stand angle spin when stand checkbox is toggled
	connect(standCheck_, &QCheckBox::toggled,
			standAngleSpin_, &QWidget::setEnabled);
}

void PictureFrameOverlay::loadSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	photoWidthSpin_->setValue(s.value(kb + QStringLiteral("photoWidthMm"), 150.0).toDouble());
	photoHeightSpin_->setValue(s.value(kb + QStringLiteral("photoHeightMm"), 100.0).toDouble());
	frameWidthSpin_->setValue(s.value(kb + QStringLiteral("frameWidthMm"), 20.0).toDouble());
	thicknessSpin_->setValue(s.value(kb + QStringLiteral("thicknessMm"), 3.0).toDouble());
	standCheck_->setChecked(s.value(kb + QStringLiteral("includeStand"), true).toBool());
	standAngleSpin_->setValue(s.value(kb + QStringLiteral("standAngleDeg"), 25.0).toDouble());
	kerfSpin_->setValue(s.value(kb + QStringLiteral("kerfMm"), 0.10).toDouble());
}

void PictureFrameOverlay::saveSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	s.setValue(kb + QStringLiteral("photoWidthMm"), photoWidthSpin_->value());
	s.setValue(kb + QStringLiteral("photoHeightMm"), photoHeightSpin_->value());
	s.setValue(kb + QStringLiteral("frameWidthMm"), frameWidthSpin_->value());
	s.setValue(kb + QStringLiteral("thicknessMm"), thicknessSpin_->value());
	s.setValue(kb + QStringLiteral("includeStand"), standCheck_->isChecked());
	s.setValue(kb + QStringLiteral("standAngleDeg"), standAngleSpin_->value());
	s.setValue(kb + QStringLiteral("kerfMm"), kerfSpin_->value());
}

// ---------------------------------------------------------------------------
// Geometry helpers
// ---------------------------------------------------------------------------

/// Holds the three flat-laid cut paths for the picture frame assembly.
struct PictureFramePieces {
	QPainterPath frameFront;   // outer frame with photo opening cutout
	QPainterPath backing;      // backing panel (+ stand slot if enabled)
	QPainterPath stand;        // trapezoidal easel stand (empty if disabled)
};

/// Build all flat-laid pieces for laser cutting.
///
/// Layout (left to right with 5 mm gaps):
///   [Frame front]  [Backing panel]  [Stand]
///
/// Frame front: outer rectangle with inner photo-opening cutout.
/// Backing: outer rectangle matching frame outer dims; contains a
///          kerf-compensated slot near the top center for the stand tab.
/// Stand:   trapezoidal body (wider at bottom for stability) with a
///          rectangular insertion tab protruding from the top center.
///          Tab fits into the backing slot; the fold/hinge is at the
///          junction of tab and body.
static PictureFramePieces makePictureFramePieces(
	double photoW, double photoH, double frameW, double thickness,
	bool includeStand, double standAngleDeg, double kerf)
{
	PictureFramePieces result;

	const double outerW = photoW + 2.0 * frameW;
	const double outerH = photoH + 2.0 * frameW;
	const double gap = 5.0;

	// Slot/tab dimensions (shared between backing slot and stand tab)
	const double slotW = thickness + kerf;               // kerf widens the slot
	const double tabW  = thickness;                      // kerf narrows the tab naturally
	const double tabH  = qBound(8.0, thickness * 3.0, 20.0);

	// -----------------------------------------------------------------
	// Layer 1 -- Frame front
	// Outer rectangle defines the frame outline. Inner rectangle is the
	// photo opening cutout. QPainterPath even-odd fill makes the inner
	// rect appear as a hole in preview.
	// -----------------------------------------------------------------
	result.frameFront.addRect(0.0, 0.0, outerW, outerH);
	result.frameFront.addRect(frameW, frameW, photoW, photoH);

	// -----------------------------------------------------------------
	// Layer 2 -- Backing panel
	// Same outer dimensions as the frame front so they stack perfectly.
	// If a stand is included, a rectangular slot is cut near the top
	// center for the stand tab to insert into.
	// -----------------------------------------------------------------
	const double bx = outerW + gap;
	result.backing.addRect(bx, 0.0, outerW, outerH);

	if (includeStand) {
		const double slotX = bx + (outerW - slotW) / 2.0;
		const double slotY = qMax(2.0, outerH * 0.12);
		result.backing.addRect(slotX, slotY, slotW, tabH);
	}

	// -----------------------------------------------------------------
	// Layer 3 -- Stand (easel)
	// Trapezoidal body wider at the bottom (proportional to stand angle)
	// with a narrow rectangular tab protruding upward from the top
	// center. The tab inserts into the backing slot; the user folds at
	// the hinge line where tab meets body.
	//
	// Outline (clockwise from body top-left):
	//
	//            |--tabW--|
	//            |  tab   |
	//   _________|        |_________     <- tabH from top
	//  |            body            |
	//  |                            |
	//   \                          /     <- tapered sides
	//    \________________________/      <- botW at bottom
	//
	// -----------------------------------------------------------------
	if (includeStand) {
		const double angleRad = qDegreesToRadians(standAngleDeg);
		const double standH = outerH * 0.8;
		const double topW = qMax(30.0, outerW * 0.25);
		const double taper = 2.0 * standH * qTan(angleRad) * 0.3;
		const double botW = qMin(topW + taper, outerW * 0.6);

		// Position stand to the right of the backing panel
		const double maxW = qMax(topW, botW);
		const double cx = 2.0 * (outerW + gap) + maxW / 2.0;

		result.stand.moveTo(cx - topW / 2.0, tabH);              // body top-left
		result.stand.lineTo(cx - tabW / 2.0, tabH);              // tab base left
		result.stand.lineTo(cx - tabW / 2.0, 0.0);               // tab top-left
		result.stand.lineTo(cx + tabW / 2.0, 0.0);               // tab top-right
		result.stand.lineTo(cx + tabW / 2.0, tabH);              // tab base right
		result.stand.lineTo(cx + topW / 2.0, tabH);              // body top-right
		result.stand.lineTo(cx + botW / 2.0, tabH + standH);     // body bottom-right
		result.stand.lineTo(cx - botW / 2.0, tabH + standH);     // body bottom-left
		result.stand.closeSubpath();                               // back to body top-left
	}

	return result;
}

// ---------------------------------------------------------------------------
// Preview
// ---------------------------------------------------------------------------

QVector<QPainterPath> PictureFrameOverlay::generatePreviewPaths() {
	auto pieces = makePictureFramePieces(
		photoWidthSpin_->value(), photoHeightSpin_->value(),
		frameWidthSpin_->value(), thicknessSpin_->value(),
		standCheck_->isChecked(), standAngleSpin_->value(),
		kerfSpin_->value());

	// Combined bounding rect so all pieces are centered as a group
	QPainterPath combined;
	combined.addPath(pieces.frameFront);
	combined.addPath(pieces.backing);
	if (!pieces.stand.isEmpty())
		combined.addPath(pieces.stand);

	if (combined.isEmpty()) return {};

	const QRectF wa = host()->hostWorkAreaRect();
	const QRectF b = combined.boundingRect();
	const QPointF delta(wa.center().x() - b.center().x(),
						wa.center().y() - b.center().y());
	const QTransform tr = QTransform::fromTranslate(delta.x(), delta.y());

	return {
		tr.map(pieces.frameFront),
		tr.map(pieces.backing),
		pieces.stand.isEmpty() ? QPainterPath() : tr.map(pieces.stand)
	};
}

// ---------------------------------------------------------------------------
// Commit
// ---------------------------------------------------------------------------

void PictureFrameOverlay::commitToCanvas() {
	auto *h = host();
	if (!h->hasStructuredDoc()) return;

	laserapp::SvgDocument before = h->currentDocument();
	laserapp::SvgDocument after = h->makeGeneratorBaseDoc();
	const QVector<int> layers = h->ensureGenLayers(after, 3, QStringLiteral("PictureFrame"));

	auto pieces = makePictureFramePieces(
		photoWidthSpin_->value(), photoHeightSpin_->value(),
		frameWidthSpin_->value(), thicknessSpin_->value(),
		standCheck_->isChecked(), standAngleSpin_->value(),
		kerfSpin_->value());

	// Center all pieces together in the work area
	QPainterPath combined;
	combined.addPath(pieces.frameFront);
	combined.addPath(pieces.backing);
	if (!pieces.stand.isEmpty())
		combined.addPath(pieces.stand);

	const QRectF wa = h->hostWorkAreaRect();
	const QRectF b = combined.boundingRect();
	const QPointF delta(wa.center().x() - b.center().x(),
						wa.center().y() - b.center().y());

	QVector<int> newIndices;

	// Layer 0: Frame front (outer rectangle + photo opening cutout)
	{
		laserapp::SvgShape s;
		s.type = laserapp::SvgShapeType::Path;
		s.path = pieces.frameFront;
		s.translate = delta;
		s.layerIndex = layers[0];
		s.style.stroke = after.layers[layers[0]].color;
		s.style.strokeWidth = 1.0;
		s.style.fillNone = true;
		s.outputEnabled = true;
		newIndices.push_back(after.shapes.size());
		after.shapes.push_back(std::move(s));
	}

	// Layer 1: Backing panel (outer rectangle + stand slot)
	{
		laserapp::SvgShape s;
		s.type = laserapp::SvgShapeType::Path;
		s.path = pieces.backing;
		s.translate = delta;
		s.layerIndex = layers[1];
		s.style.stroke = after.layers[layers[1]].color;
		s.style.strokeWidth = 1.0;
		s.style.fillNone = true;
		s.outputEnabled = true;
		newIndices.push_back(after.shapes.size());
		after.shapes.push_back(std::move(s));
	}

	// Layer 2: Stand (trapezoidal easel with insertion tab)
	if (!pieces.stand.isEmpty()) {
		laserapp::SvgShape s;
		s.type = laserapp::SvgShapeType::Path;
		s.path = pieces.stand;
		s.translate = delta;
		s.layerIndex = layers[2];
		s.style.stroke = after.layers[layers[2]].color;
		s.style.strokeWidth = 1.0;
		s.style.fillNone = true;
		s.outputEnabled = true;
		newIndices.push_back(after.shapes.size());
		after.shapes.push_back(std::move(s));
	}

	h->pushGeneratorCommand(QStringLiteral("Generate Picture Frame"), before, after, newIndices);
	h->showStatusMessage(QStringLiteral("Picture frame created: %1 x %2 mm photo, %3 mm frame")
		.arg(photoWidthSpin_->value(), 0, 'f', 1)
		.arg(photoHeightSpin_->value(), 0, 'f', 1)
		.arg(frameWidthSpin_->value(), 0, 'f', 1), 3000);
}
