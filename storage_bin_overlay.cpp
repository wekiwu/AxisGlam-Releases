// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "storage_bin_overlay.h"
#include "mainwindow.h"

#include <QCheckBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QSpinBox>

StorageBinOverlay::StorageBinOverlay(GeneratorOverlayHost *host,
									  QWidget *canvasContainer,
									  QWidget *parent)
	: GeneratorOverlay(host, canvasContainer, parent) {}

// ---------------------------------------------------------------------------
// Finger-joint edge helper
// ---------------------------------------------------------------------------

// Append a finger-jointed edge from (0,0) to (edgeLen, 0).
// Tabs protrude to y = -tabDepth (upward in screen coords).
// fingerCount: number of tab fingers along the edge.
// startsWithTab: if true, segments 0,2,4,... are tabs;
//                if false, segments 1,3,5,... are tabs.
// Mating edges use opposite startsWithTab so tabs interleave.
static void addFingers(QPainterPath &path, double edgeLen, int fingerCount,
					   double tabDepth, double kerf, bool startsWithTab)
{
	if (fingerCount < 1 || edgeLen <= 0) {
		path.lineTo(edgeLen, 0);
		return;
	}

	const int totalSegs = 2 * fingerCount + 1;
	const double segW = edgeLen / totalSegs;
	const double hk = kerf * 0.5;

	for (int i = 0; i < totalSegs; ++i) {
		const bool isTab = ((i % 2 == 0) == startsWithTab);
		const double x0 = i * segW;
		const double x1 = (i + 1) * segW;

		if (isTab) {
			path.lineTo(x0 + hk, 0);
			path.lineTo(x0 + hk, -tabDepth);
			path.lineTo(x1 - hk, -tabDepth);
			path.lineTo(x1 - hk, 0);
		} else {
			path.lineTo(x1, 0);
		}
	}
}

// ---------------------------------------------------------------------------
// Panel builder
// ---------------------------------------------------------------------------

// Build a rectangular panel with optional finger joints on each edge.
// w, h: panel dimensions.  t: material thickness (tab depth).
// fingerCount: number of fingers per edge.  kerf: kerf compensation.
// Each edge can independently have fingers or be straight, and each
// finger edge can start with a tab or a gap.
static QPainterPath makeBinPanel(double w, double h, double t, int fingerCount,
								 double kerf,
								 bool topFing, bool rightFing,
								 bool bottomFing, bool leftFing,
								 bool topTab, bool rightTab,
								 bool bottomTab, bool leftTab)
{
	QPainterPath panel;
	panel.moveTo(0, 0);

	// Top edge: left to right at y=0
	if (topFing) {
		QPainterPath edge;
		edge.moveTo(0, 0);
		addFingers(edge, w, fingerCount, t, kerf, topTab);
		panel.addPath(edge);
	} else {
		panel.lineTo(w, 0);
	}

	// Right edge: top to bottom (rotate 90, translate to top-right corner)
	if (rightFing) {
		QPainterPath edge;
		edge.moveTo(0, 0);
		addFingers(edge, h, fingerCount, t, kerf, rightTab);
		QTransform tr;
		tr.translate(w, 0);
		tr.rotate(90);
		panel.addPath(tr.map(edge));
	} else {
		panel.lineTo(w, h);
	}

	// Bottom edge: right to left at y=h (rotate 180, translate to bottom-right)
	if (bottomFing) {
		QPainterPath edge;
		edge.moveTo(0, 0);
		addFingers(edge, w, fingerCount, t, kerf, bottomTab);
		QTransform tr;
		tr.translate(w, h);
		tr.rotate(180);
		panel.addPath(tr.map(edge));
	} else {
		panel.lineTo(0, h);
	}

	// Left edge: bottom to top (rotate 270, translate to bottom-left)
	if (leftFing) {
		QPainterPath edge;
		edge.moveTo(0, 0);
		addFingers(edge, h, fingerCount, t, kerf, leftTab);
		QTransform tr;
		tr.translate(0, h);
		tr.rotate(270);
		panel.addPath(tr.map(edge));
	} else {
		panel.lineTo(0, 0);
	}

	panel.closeSubpath();
	return panel;
}

// ---------------------------------------------------------------------------
// Storage-bin piece builder
// ---------------------------------------------------------------------------
//
// Layout (all pieces in a horizontal row with spacing):
//
//   [Bottom]  [Front wall]  [Back wall]  [Left side]  [Right side]
//
// Dimensions (outer box is W x D x H):
//   Front/back walls: W x H          (full outer width)
//   Side walls:       (D - 2T) x H   (fit between front and back)
//   Bottom panel:     W x (D - 2T)
//
// Finger-joint mating (startsWithTab assignments):
//   Bottom panel all edges:        TRUE  (tabs protrude outward)
//   Wall bottom edges:             FALSE (interleave with bottom tabs)
//   Front/back wall side edges:    TRUE  (tabs wrap around side walls)
//   Side wall left/right edges:    FALSE (interleave with front/back tabs)
//
// Stackable: small registration bumps on top edge and matching notches
//            on the bottom panel edges.
// Handle cutouts: rounded-rect holes near the top of front/back walls.

QPainterPath StorageBinOverlay::buildAllPieces() const
{
	const double W = widthSpin_->value();
	const double D = depthSpin_->value();
	const double H = heightSpin_->value();
	const double T = thicknessSpin_->value();
	const int N = fingerCountSpin_->value();
	const bool stackable = stackableCheck_->isChecked();
	const bool handles = handleCutoutsCheck_->isChecked();
	const double kerf = kerfSpin_->value();

	const double sideW = D - 2.0 * T;
	if (sideW < 1.0) return {};

	const double gap = 5.0;
	QPainterPath all;
	double cx = 0.0;

	// ---------------------------------------------------------------
	// 1. Bottom panel: W x sideW
	//    All edges have tabs (startsWithTab = true).
	// ---------------------------------------------------------------
	{
		QPainterPath bottom = makeBinPanel(W, sideW, T, N, kerf,
			true, true, true, true,
			true, true, true, true);
		bottom.translate(cx, 0);

		// Stackable: add small registration notches (holes) near corners
		// so upper bin's wall bumps seat into them.
		if (stackable) {
			const double notchW = qMin(T * 2.0, 6.0);
			const double notchH = qMin(T, 3.0);
			const double insetX = W * 0.15;

			// Along front edge (y = sideW) -- two notches
			all.addPath(bottom);
			QPainterPath notches;
			notches.addRect(cx + insetX, sideW - notchH, notchW, notchH);
			notches.addRect(cx + W - insetX - notchW, sideW - notchH, notchW, notchH);
			// Along back edge (y = 0) -- two notches
			notches.addRect(cx + insetX, 0, notchW, notchH);
			notches.addRect(cx + W - insetX - notchW, 0, notchW, notchH);
			all.addPath(notches);
		} else {
			all.addPath(bottom);
		}
		cx += W + gap;
	}

	// ---------------------------------------------------------------
	// 2. Front wall: W x H
	//    Top: open (no fingers).
	//    Left/right: tabs (startsWithTab = true) for corner joints.
	//    Bottom: gaps (startsWithTab = false) to accept bottom tabs.
	// ---------------------------------------------------------------
	{
		QPainterPath front = makeBinPanel(W, H, T, N, kerf,
			false, true, true, true,
			false, true, false, true);
		front.translate(cx, 0);

		// Handle cutout: rounded-rect hole centered near top of wall
		if (handles) {
			const double handleW = qBound(10.0, W * 0.4, W - 20.0);
			const double handleH = qBound(4.0, H * 0.2, 15.0);
			if (handleW > 10.0 && handleH > 4.0) {
				const double handleR = qMin(handleW, handleH) * 0.4;
				const double handleX = cx + (W - handleW) * 0.5;
				const double handleY = H * 0.12;
				front.addRoundedRect(handleX, handleY, handleW, handleH,
									  handleR, handleR);
			}
		}

		// Stackable: small bumps on the top edge
		if (stackable) {
			const double bumpW = qMin(T * 2.0, 6.0);
			const double bumpH = qMin(T, 3.0);
			const double inset = W * 0.15;
			front.addRect(cx + inset, -bumpH, bumpW, bumpH);
			front.addRect(cx + W - inset - bumpW, -bumpH, bumpW, bumpH);
		}

		all.addPath(front);
		cx += W + gap;
	}

	// ---------------------------------------------------------------
	// 3. Back wall: W x H  (identical structure to front wall)
	// ---------------------------------------------------------------
	{
		QPainterPath back = makeBinPanel(W, H, T, N, kerf,
			false, true, true, true,
			false, true, false, true);
		back.translate(cx, 0);

		if (handles) {
			const double handleW = qBound(10.0, W * 0.4, W - 20.0);
			const double handleH = qBound(4.0, H * 0.2, 15.0);
			if (handleW > 10.0 && handleH > 4.0) {
				const double handleR = qMin(handleW, handleH) * 0.4;
				const double handleX = cx + (W - handleW) * 0.5;
				const double handleY = H * 0.12;
				back.addRoundedRect(handleX, handleY, handleW, handleH,
									 handleR, handleR);
			}
		}

		if (stackable) {
			const double bumpW = qMin(T * 2.0, 6.0);
			const double bumpH = qMin(T, 3.0);
			const double inset = W * 0.15;
			back.addRect(cx + inset, -bumpH, bumpW, bumpH);
			back.addRect(cx + W - inset - bumpW, -bumpH, bumpW, bumpH);
		}

		all.addPath(back);
		cx += W + gap;
	}

	// ---------------------------------------------------------------
	// 4. Left side wall: sideW x H
	//    Top: open (no fingers).
	//    Left/right: gaps (startsWithTab = false) for corner joints.
	//    Bottom: gaps (startsWithTab = false) to accept bottom tabs.
	// ---------------------------------------------------------------
	{
		QPainterPath leftSide = makeBinPanel(sideW, H, T, N, kerf,
			false, true, true, true,
			false, false, false, false);
		leftSide.translate(cx, 0);

		if (stackable) {
			const double bumpW = qMin(T * 2.0, 6.0);
			const double bumpH = qMin(T, 3.0);
			const double inset = sideW * 0.15;
			leftSide.addRect(cx + inset, -bumpH, bumpW, bumpH);
			leftSide.addRect(cx + sideW - inset - bumpW, -bumpH, bumpW, bumpH);
		}

		all.addPath(leftSide);
		cx += sideW + gap;
	}

	// ---------------------------------------------------------------
	// 5. Right side wall: sideW x H  (identical to left side)
	// ---------------------------------------------------------------
	{
		QPainterPath rightSide = makeBinPanel(sideW, H, T, N, kerf,
			false, true, true, true,
			false, false, false, false);
		rightSide.translate(cx, 0);

		if (stackable) {
			const double bumpW = qMin(T * 2.0, 6.0);
			const double bumpH = qMin(T, 3.0);
			const double inset = sideW * 0.15;
			rightSide.addRect(cx + inset, -bumpH, bumpW, bumpH);
			rightSide.addRect(cx + sideW - inset - bumpW, -bumpH, bumpW, bumpH);
		}

		all.addPath(rightSide);
	}

	return all;
}

// ---------------------------------------------------------------------------
// Form
// ---------------------------------------------------------------------------

void StorageBinOverlay::buildForm(QFormLayout *form) {
	widthSpin_ = new QDoubleSpinBox(this);
	widthSpin_->setRange(30.0, 400.0);
	widthSpin_->setDecimals(1);
	widthSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Width:"), widthSpin_);

	depthSpin_ = new QDoubleSpinBox(this);
	depthSpin_->setRange(30.0, 300.0);
	depthSpin_->setDecimals(1);
	depthSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Depth:"), depthSpin_);

	heightSpin_ = new QDoubleSpinBox(this);
	heightSpin_->setRange(15.0, 200.0);
	heightSpin_->setDecimals(1);
	heightSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Height:"), heightSpin_);

	thicknessSpin_ = new QDoubleSpinBox(this);
	thicknessSpin_->setRange(1.0, 20.0);
	thicknessSpin_->setDecimals(1);
	thicknessSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Thickness:"), thicknessSpin_);

	fingerCountSpin_ = new QSpinBox(this);
	fingerCountSpin_->setRange(2, 15);
	form->addRow(QStringLiteral("Finger count:"), fingerCountSpin_);

	stackableCheck_ = new QCheckBox(QStringLiteral("Stackable"), this);
	form->addRow(QString(), stackableCheck_);

	handleCutoutsCheck_ = new QCheckBox(QStringLiteral("Handle cutouts"), this);
	form->addRow(QString(), handleCutoutsCheck_);

	kerfSpin_ = new QDoubleSpinBox(this);
	kerfSpin_->setRange(0.0, 1.0);
	kerfSpin_->setDecimals(2);
	kerfSpin_->setSingleStep(0.05);
	kerfSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Kerf comp:"), kerfSpin_);

	// Connect all controls to live-preview refresh
	connect(widthSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(depthSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(heightSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(thicknessSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(fingerCountSpin_, qOverload<int>(&QSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(stackableCheck_, &QCheckBox::toggled,
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(handleCutoutsCheck_, &QCheckBox::toggled,
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(kerfSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
}

// ---------------------------------------------------------------------------
// Settings persistence
// ---------------------------------------------------------------------------

void StorageBinOverlay::loadSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	widthSpin_->setValue(s.value(kb + QStringLiteral("width"), 120.0).toDouble());
	depthSpin_->setValue(s.value(kb + QStringLiteral("depth"), 80.0).toDouble());
	heightSpin_->setValue(s.value(kb + QStringLiteral("height"), 50.0).toDouble());
	thicknessSpin_->setValue(s.value(kb + QStringLiteral("thickness"), 3.0).toDouble());
	fingerCountSpin_->setValue(std::clamp(s.value(kb + QStringLiteral("fingerCount"), 4).toInt(), 2, 15));
	stackableCheck_->setChecked(s.value(kb + QStringLiteral("stackable"), false).toBool());
	handleCutoutsCheck_->setChecked(s.value(kb + QStringLiteral("handleCutouts"), false).toBool());
	kerfSpin_->setValue(s.value(kb + QStringLiteral("kerf"), 0.1).toDouble());
}

void StorageBinOverlay::saveSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	s.setValue(kb + QStringLiteral("width"), widthSpin_->value());
	s.setValue(kb + QStringLiteral("depth"), depthSpin_->value());
	s.setValue(kb + QStringLiteral("height"), heightSpin_->value());
	s.setValue(kb + QStringLiteral("thickness"), thicknessSpin_->value());
	s.setValue(kb + QStringLiteral("fingerCount"), fingerCountSpin_->value());
	s.setValue(kb + QStringLiteral("stackable"), stackableCheck_->isChecked());
	s.setValue(kb + QStringLiteral("handleCutouts"), handleCutoutsCheck_->isChecked());
	s.setValue(kb + QStringLiteral("kerf"), kerfSpin_->value());
}

// ---------------------------------------------------------------------------
// Preview
// ---------------------------------------------------------------------------

QVector<QPainterPath> StorageBinOverlay::generatePreviewPaths() {
	QPainterPath pp = buildAllPieces();
	if (pp.isEmpty()) return {};
	return {centerInWorkArea(pp)};
}

// ---------------------------------------------------------------------------
// Commit
// ---------------------------------------------------------------------------

void StorageBinOverlay::commitToCanvas() {
	auto *h = host();
	if (!h->hasStructuredDoc()) return;

	QPainterPath pp = buildAllPieces();
	if (pp.isEmpty()) return;

	laserapp::SvgDocument before = h->currentDocument();
	laserapp::SvgDocument after = h->makeGeneratorBaseDoc();
	const QVector<int> layers = h->ensureGenLayers(after, 1,
		QStringLiteral("StorageBin"));
	const int layerIdx = layers.isEmpty() ? 0 : layers[0];
	const QColor c = after.layers[layerIdx].color;

	const QRectF wa = h->hostWorkAreaRect();
	const QRectF b = pp.boundingRect();
	const QPointF delta(wa.center().x() - b.center().x(),
						wa.center().y() - b.center().y());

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

	h->pushGeneratorCommand(QStringLiteral("Generate Storage Bin"), before, after, newIndices);
	h->showStatusMessage(QStringLiteral("Storage bin created: %1\u00d7%2\u00d7%3 mm, %4 fingers")
		.arg(widthSpin_->value(), 0, 'f', 1)
		.arg(depthSpin_->value(), 0, 'f', 1)
		.arg(heightSpin_->value(), 0, 'f', 1)
		.arg(fingerCountSpin_->value()), 3000);
}
