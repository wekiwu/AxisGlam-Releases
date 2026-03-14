// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "wall_hook_overlay.h"
#include "mainwindow.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QSpinBox>
#include <QtMath>

WallHookOverlay::WallHookOverlay(GeneratorOverlayHost *host,
								  QWidget *canvasContainer,
								  QWidget *parent)
	: GeneratorOverlay(host, canvasContainer, parent) {}

void WallHookOverlay::buildForm(QFormLayout *form) {
	widthSpin_ = new QDoubleSpinBox(this);
	widthSpin_->setRange(50.0, 500.0);
	widthSpin_->setDecimals(1);
	widthSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Width:"), widthSpin_);

	heightSpin_ = new QDoubleSpinBox(this);
	heightSpin_->setRange(20.0, 150.0);
	heightSpin_->setDecimals(1);
	heightSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Height:"), heightSpin_);

	thicknessSpin_ = new QDoubleSpinBox(this);
	thicknessSpin_->setRange(1.0, 12.0);
	thicknessSpin_->setDecimals(1);
	thicknessSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Thickness:"), thicknessSpin_);

	hookCountSpin_ = new QSpinBox(this);
	hookCountSpin_->setRange(2, 10);
	form->addRow(QStringLiteral("Hook count:"), hookCountSpin_);

	hookStyleCombo_ = new QComboBox(this);
	hookStyleCombo_->addItem(QStringLiteral("J-Hook"));
	hookStyleCombo_->addItem(QStringLiteral("Peg"));
	hookStyleCombo_->addItem(QStringLiteral("Slot"));
	form->addRow(QStringLiteral("Hook style:"), hookStyleCombo_);

	hookLengthSpin_ = new QDoubleSpinBox(this);
	hookLengthSpin_->setRange(10.0, 60.0);
	hookLengthSpin_->setDecimals(1);
	hookLengthSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Hook length:"), hookLengthSpin_);

	mountingHolesCheck_ = new QCheckBox(QStringLiteral("Mounting holes"), this);
	form->addRow(QString(), mountingHolesCheck_);

	mountingHoleDiaSpin_ = new QDoubleSpinBox(this);
	mountingHoleDiaSpin_->setRange(3.0, 8.0);
	mountingHoleDiaSpin_->setDecimals(1);
	mountingHoleDiaSpin_->setSuffix(QStringLiteral(" mm"));
	mountingHoleDiaSpin_->setEnabled(false);
	form->addRow(QStringLiteral("Mounting hole dia:"), mountingHoleDiaSpin_);

	roundedEndsCheck_ = new QCheckBox(QStringLiteral("Rounded ends"), this);
	form->addRow(QString(), roundedEndsCheck_);

	// Connect all widget signals to schedule preview updates
	connect(widthSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(heightSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(thicknessSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(hookCountSpin_, qOverload<int>(&QSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(hookStyleCombo_, qOverload<int>(&QComboBox::currentIndexChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(hookLengthSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(mountingHolesCheck_, &QCheckBox::toggled,
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(mountingHoleDiaSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(roundedEndsCheck_, &QCheckBox::toggled,
			this, &GeneratorOverlay::schedulePreviewUpdate);

	// Enable/disable mounting hole diameter based on checkbox state
	connect(mountingHolesCheck_, &QCheckBox::toggled,
			mountingHoleDiaSpin_, &QWidget::setEnabled);
}

void WallHookOverlay::loadSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	widthSpin_->setValue(s.value(kb + QStringLiteral("widthMm"), 250.0).toDouble());
	heightSpin_->setValue(s.value(kb + QStringLiteral("heightMm"), 50.0).toDouble());
	thicknessSpin_->setValue(s.value(kb + QStringLiteral("thicknessMm"), 3.0).toDouble());
	hookCountSpin_->setValue(s.value(kb + QStringLiteral("hookCount"), 4).toInt());
	hookStyleCombo_->setCurrentIndex(std::clamp(s.value(kb + QStringLiteral("hookStyle"), 0).toInt(), 0, 2));
	hookLengthSpin_->setValue(s.value(kb + QStringLiteral("hookLengthMm"), 25.0).toDouble());
	mountingHolesCheck_->setChecked(s.value(kb + QStringLiteral("mountingHoles"), true).toBool());
	mountingHoleDiaSpin_->setValue(s.value(kb + QStringLiteral("mountingHoleDiaMm"), 4.0).toDouble());
	roundedEndsCheck_->setChecked(s.value(kb + QStringLiteral("roundedEnds"), true).toBool());
}

void WallHookOverlay::saveSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	s.setValue(kb + QStringLiteral("widthMm"), widthSpin_->value());
	s.setValue(kb + QStringLiteral("heightMm"), heightSpin_->value());
	s.setValue(kb + QStringLiteral("thicknessMm"), thicknessSpin_->value());
	s.setValue(kb + QStringLiteral("hookCount"), hookCountSpin_->value());
	s.setValue(kb + QStringLiteral("hookStyle"), hookStyleCombo_->currentIndex());
	s.setValue(kb + QStringLiteral("hookLengthMm"), hookLengthSpin_->value());
	s.setValue(kb + QStringLiteral("mountingHoles"), mountingHolesCheck_->isChecked());
	s.setValue(kb + QStringLiteral("mountingHoleDiaMm"), mountingHoleDiaSpin_->value());
	s.setValue(kb + QStringLiteral("roundedEnds"), roundedEndsCheck_->isChecked());
}

QPainterPath WallHookOverlay::buildAllPieces() const {
	const double w = widthSpin_->value();
	const double h = heightSpin_->value();
	const double thick = thicknessSpin_->value();
	const int hookCount = hookCountSpin_->value();
	const int hookStyle = hookStyleCombo_->currentIndex(); // 0=J-Hook, 1=Peg, 2=Slot
	const double hookLen = hookLengthSpin_->value();
	const bool mounting = mountingHolesCheck_->isChecked();
	const double mountR = mountingHoleDiaSpin_->value() / 2.0;
	const bool rounded = roundedEndsCheck_->isChecked();

	const double gap = 5.0; // gap between laid-out pieces

	// Slot dimensions cut into the back plate for J-Hook and Peg styles
	const double slotW = thick;  // slot width matches material thickness
	const double slotH = h * 0.4; // slot height is 40% of back plate height

	// Compute hook X positions (evenly distributed across width)
	QVector<double> hookXPositions;
	if (hookCount == 1) {
		hookXPositions.push_back(w / 2.0);
	} else {
		const double margin = w * 0.1; // 10% inset from each edge
		const double span = w - 2.0 * margin;
		for (int i = 0; i < hookCount; ++i) {
			hookXPositions.push_back(margin + span * i / (hookCount - 1));
		}
	}

	QPainterPath allPieces;

	// ---------------------------------------------------------------
	// 1. Back plate
	// ---------------------------------------------------------------
	QPainterPath backPlate;

	if (rounded) {
		// Stadium shape: rectangle with semicircular ends (radius = h/2)
		const double r = h / 2.0;
		if (w > 2.0 * r) {
			backPlate.moveTo(r, 0.0);
			backPlate.lineTo(w - r, 0.0);
			backPlate.arcTo(w - 2.0 * r, 0.0, 2.0 * r, h, 90.0, -180.0);
			backPlate.lineTo(r, h);
			backPlate.arcTo(0.0, 0.0, 2.0 * r, h, 270.0, -180.0);
			backPlate.closeSubpath();
		} else {
			// Width is too small for rounded ends -- fall back to ellipse
			backPlate.addEllipse(0.0, 0.0, w, h);
		}
	} else {
		backPlate.addRect(0.0, 0.0, w, h);
	}

	// Add slots to the back plate for J-Hook and Peg styles
	if (hookStyle == 0 || hookStyle == 1) {
		const double slotY = (h - slotH) / 2.0; // vertically centered
		for (double hx : hookXPositions) {
			backPlate.addRect(hx - slotW / 2.0, slotY, slotW, slotH);
		}
	}

	// Add keyhole-shaped slots for Slot style (cut directly into back plate)
	if (hookStyle == 2) {
		const double keyholeTopR = thick * 1.2;  // wider circle at top of keyhole
		const double keyholeNarrowW = thick * 0.5; // narrow slit width
		const double keyholeH = hookLen;  // total keyhole height

		for (double hx : hookXPositions) {
			const double cy = h * 0.3; // keyhole center Y (upper portion of plate)

			// Top circle of keyhole
			backPlate.addEllipse(QPointF(hx, cy), keyholeTopR, keyholeTopR);

			// Narrow slit extending downward from circle
			const double slitTop = cy + keyholeTopR * 0.5;
			const double slitBottom = cy + keyholeH;
			if (slitBottom <= h - 2.0) {
				backPlate.addRect(hx - keyholeNarrowW / 2.0, slitTop,
								  keyholeNarrowW, slitBottom - slitTop);
			}
		}
	}

	// Add mounting holes near each end
	if (mounting && mountR > 0.3) {
		const double mountInsetX = qMin(w * 0.06, 15.0);
		const double mountY = h / 2.0;
		backPlate.addEllipse(QPointF(mountInsetX, mountY), mountR, mountR);
		backPlate.addEllipse(QPointF(w - mountInsetX, mountY), mountR, mountR);
	}

	allPieces.addPath(backPlate);

	// ---------------------------------------------------------------
	// 2. Hook / peg pieces laid out below the back plate
	//    (only for J-Hook and Peg styles; Slot has no separate pieces)
	// ---------------------------------------------------------------
	if (hookStyle == 0) {
		// J-Hook pieces: flat J-shaped profile with a tab at the base
		//
		// Each hook piece (viewed from the side):
		//
		//   tab (inserts into slot)
		//   |
		//   +--+
		//   |  |  vertical shank
		//   |  |
		//   |  +--------+
		//   |            |  horizontal arm
		//   +--+   +-----+
		//      |   |
		//      +---+  upward curl (hook tip)
		//
		// Laid out flat, the profile is drawn in the XY plane.

		const double tabW = slotW;               // tab width matches slot
		const double tabH = slotH;               // tab height matches slot depth
		const double shankH = hookLen * 0.5;      // vertical part below tab
		const double armLen = hookLen * 0.6;       // horizontal arm length
		const double curlH = hookLen * 0.35;       // upward curl at the tip
		const double curlW = thick;               // curl thickness
		const double bodyW = thick;               // shank thickness

		const double pieceW = bodyW + armLen;

		for (int i = 0; i < hookCount; ++i) {
			const double ox = i * (pieceW + gap); // X offset for this piece
			const double oy = h + gap;            // Y offset: below back plate

			QPainterPath hook;
			hook.moveTo(ox, oy);                                          // A: tab top-left
			hook.lineTo(ox + tabW, oy);                                   // B: tab top-right
			hook.lineTo(ox + tabW, oy + tabH);                            // C: tab bottom-right / shank top-right
			hook.lineTo(ox + bodyW, oy + tabH);                           // D: body top-right (if wider)
			hook.lineTo(ox + bodyW, oy + tabH + shankH);                  // E: arm junction top-right
			hook.lineTo(ox + bodyW + armLen, oy + tabH + shankH);         // F: arm tip top
			hook.lineTo(ox + bodyW + armLen, oy + tabH + shankH + bodyW); // G: arm tip bottom
			hook.lineTo(ox + bodyW + armLen - curlW, oy + tabH + shankH + bodyW); // H: curl outer bottom
			hook.lineTo(ox + bodyW + armLen - curlW,
						oy + tabH + shankH + bodyW - curlH);              // I: curl outer top
			hook.lineTo(ox, oy + tabH + shankH + bodyW - curlH);          // J: inner arm left
			hook.lineTo(ox, oy);                                          // close back to A
			hook.closeSubpath();

			allPieces.addPath(hook);
		}
	} else if (hookStyle == 1) {
		// Peg pieces: simple rectangular pegs with a tab at one end
		//
		//   +------+
		//   | tab  |  (slotW wide x slotH tall, inserts into back plate slot)
		//   +------+
		//   | peg  |  (thick wide x hookLen tall)
		//   +------+
		//
		const double tabW = slotW;
		const double tabH = slotH;
		const double pegW = thick;
		const double pegH = hookLen;

		const double pieceW = qMax(tabW, pegW);

		for (int i = 0; i < hookCount; ++i) {
			const double ox = i * (pieceW + gap);
			const double oy = h + gap;

			QPainterPath peg;
			// Center the tab and peg horizontally relative to pieceW
			const double tabOx = ox + (pieceW - tabW) / 2.0;
			const double pegOx = ox + (pieceW - pegW) / 2.0;

			// Draw as a single outline
			peg.moveTo(tabOx, oy);                       // tab top-left
			peg.lineTo(tabOx + tabW, oy);                // tab top-right
			peg.lineTo(tabOx + tabW, oy + tabH);         // tab bottom-right
			peg.lineTo(pegOx + pegW, oy + tabH);         // peg top-right
			peg.lineTo(pegOx + pegW, oy + tabH + pegH);  // peg bottom-right
			peg.lineTo(pegOx, oy + tabH + pegH);         // peg bottom-left
			peg.lineTo(pegOx, oy + tabH);                // peg top-left
			peg.lineTo(tabOx, oy + tabH);                // tab bottom-left
			peg.closeSubpath();

			allPieces.addPath(peg);
		}
	}
	// hookStyle == 2 (Slot): no separate pieces, everything is cut into the back plate

	return allPieces;
}

QVector<QPainterPath> WallHookOverlay::generatePreviewPaths() {
	QPainterPath path = buildAllPieces();
	if (path.isEmpty()) return {};
	return {centerInWorkArea(path)};
}

void WallHookOverlay::commitToCanvas() {
	auto *h = host();
	if (!h->hasStructuredDoc()) return;

	laserapp::SvgDocument before = h->currentDocument();
	laserapp::SvgDocument after = h->makeGeneratorBaseDoc();
	const QVector<int> layers = h->ensureGenLayers(after, 1, QStringLiteral("WallHook"));
	const int layerIdx = layers.isEmpty() ? 0 : layers[0];
	const QColor c = after.layers[layerIdx].color;

	QPainterPath pp = buildAllPieces();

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

	h->pushGeneratorCommand(QStringLiteral("Generate Wall Hook Rack"), before, after, newIndices);
	h->showStatusMessage(QStringLiteral("Wall hook rack created: %1 x %2 mm, %3 x %4 hooks")
		.arg(widthSpin_->value(), 0, 'f', 1)
		.arg(heightSpin_->value(), 0, 'f', 1)
		.arg(hookCountSpin_->value())
		.arg(hookStyleCombo_->currentText()), 3000);
}
