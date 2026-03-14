// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "divider_tray_overlay.h"
#include "mainwindow.h"

#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QSpinBox>

#include <algorithm>
#include <cmath>

DividerTrayOverlay::DividerTrayOverlay(GeneratorOverlayHost *host,
										 QWidget *canvasContainer,
										 QWidget *parent)
	: GeneratorOverlay(host, canvasContainer, parent) {}

QVector<QColor> DividerTrayOverlay::previewColors() const {
	return {QColor(220, 140, 50, 220),   // outer walls + bottom
			QColor(180, 100, 30, 220),   // X dividers
			QColor(140, 80, 20, 220)};   // Y dividers
}

void DividerTrayOverlay::buildForm(QFormLayout *form) {
	trayWidthSpin_ = new QDoubleSpinBox(this);
	trayWidthSpin_->setRange(20.0, 1000.0);
	trayWidthSpin_->setDecimals(1);
	trayWidthSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Tray width:"), trayWidthSpin_);

	trayDepthSpin_ = new QDoubleSpinBox(this);
	trayDepthSpin_->setRange(20.0, 1000.0);
	trayDepthSpin_->setDecimals(1);
	trayDepthSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Tray depth:"), trayDepthSpin_);

	wallHeightSpin_ = new QDoubleSpinBox(this);
	wallHeightSpin_->setRange(5.0, 300.0);
	wallHeightSpin_->setDecimals(1);
	wallHeightSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Wall height:"), wallHeightSpin_);

	thicknessSpin_ = new QDoubleSpinBox(this);
	thicknessSpin_->setRange(1.0, 30.0);
	thicknessSpin_->setDecimals(1);
	thicknessSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Thickness:"), thicknessSpin_);

	columnsSpin_ = new QSpinBox(this);
	columnsSpin_->setRange(1, 20);
	form->addRow(QStringLiteral("Columns:"), columnsSpin_);

	rowsSpin_ = new QSpinBox(this);
	rowsSpin_->setRange(1, 20);
	form->addRow(QStringLiteral("Rows:"), rowsSpin_);

	kerfSpin_ = new QDoubleSpinBox(this);
	kerfSpin_->setRange(0.0, 1.0);
	kerfSpin_->setDecimals(2);
	kerfSpin_->setSingleStep(0.05);
	kerfSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Kerf comp:"), kerfSpin_);

	connect(trayWidthSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(trayDepthSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(wallHeightSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(thicknessSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(columnsSpin_, qOverload<int>(&QSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(rowsSpin_, qOverload<int>(&QSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(kerfSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
}

void DividerTrayOverlay::loadSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	trayWidthSpin_->setValue(s.value(kb + QStringLiteral("trayWidth"), 200.0).toDouble());
	trayDepthSpin_->setValue(s.value(kb + QStringLiteral("trayDepth"), 150.0).toDouble());
	wallHeightSpin_->setValue(s.value(kb + QStringLiteral("wallHeight"), 40.0).toDouble());
	thicknessSpin_->setValue(s.value(kb + QStringLiteral("thickness"), 3.0).toDouble());
	columnsSpin_->setValue(std::clamp(s.value(kb + QStringLiteral("columns"), 3).toInt(), 1, 20));
	rowsSpin_->setValue(std::clamp(s.value(kb + QStringLiteral("rows"), 2).toInt(), 1, 20));
	kerfSpin_->setValue(s.value(kb + QStringLiteral("kerf"), 0.1).toDouble());
}

void DividerTrayOverlay::saveSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	s.setValue(kb + QStringLiteral("trayWidth"), trayWidthSpin_->value());
	s.setValue(kb + QStringLiteral("trayDepth"), trayDepthSpin_->value());
	s.setValue(kb + QStringLiteral("wallHeight"), wallHeightSpin_->value());
	s.setValue(kb + QStringLiteral("thickness"), thicknessSpin_->value());
	s.setValue(kb + QStringLiteral("columns"), columnsSpin_->value());
	s.setValue(kb + QStringLiteral("rows"), rowsSpin_->value());
	s.setValue(kb + QStringLiteral("kerf"), kerfSpin_->value());
}

// ─── Path generation ────────────────────────────────────────────────────────

void DividerTrayOverlay::buildAllPaths(QVector<QPainterPath> &outerPaths,
										QVector<QPainterPath> &xDivPaths,
										QVector<QPainterPath> &yDivPaths) const {
	const double W = trayWidthSpin_->value();
	const double D = trayDepthSpin_->value();
	const double H = wallHeightSpin_->value();
	const double T = thicknessSpin_->value();
	const int cols = columnsSpin_->value();
	const int rows = rowsSpin_->value();
	const double kerf = kerfSpin_->value();
	const double halfK = kerf * 0.5;

	const double innerW = W - 2.0 * T;
	const double innerD = D - 2.0 * T;

	if (innerW <= 0.0 || innerD <= 0.0 || H <= T) return;

	const double cellW = innerW / cols;
	const double cellD = innerD / rows;
	const double slotHalfH = H * 0.5;
	const double spacing = 5.0;

	// Tab dimensions for bottom-panel insertion
	const double tabHalfW = qMin(T, cellW * 0.2);
	const double tabHalfD = qMin(T, cellD * 0.2);

	// Finger joint helpers for wall edges
	auto calcFingerCount = [&](double length) -> int {
		int n = qMax(1, static_cast<int>(std::round(length / (3.0 * T))));
		if (n % 2 == 0) ++n;
		return n;
	};

	// Trace a horizontal finger joint edge (left to right).
	// startsWithTab: true = first segment protrudes in tabDir.
	auto traceHFingers = [&](QPainterPath &p,
							  double x0, double x1, double baseY,
							  double tabDepth, double tabDir,
							  int count, bool startsWithTab) {
		const double fw = (x1 - x0) / count;
		for (int i = 0; i < count; ++i) {
			bool isTab = (i % 2 == 0) ? startsWithTab : !startsWithTab;
			double sx = x0 + i * fw;
			double ex = x0 + (i + 1) * fw;
			if (isTab) {
				p.lineTo(sx + halfK, baseY);
				p.lineTo(sx + halfK, baseY + tabDir * tabDepth);
				p.lineTo(ex - halfK, baseY + tabDir * tabDepth);
				p.lineTo(ex - halfK, baseY);
			} else {
				p.lineTo(ex, baseY);
			}
		}
	};

	// Trace a vertical finger joint edge (top to bottom).
	auto traceVFingers = [&](QPainterPath &p,
							  double baseX, double y0, double y1,
							  double tabDepth, double tabDir,
							  int count, bool startsWithTab) {
		const double fw = (y1 - y0) / count;
		for (int i = 0; i < count; ++i) {
			bool isTab = (i % 2 == 0) ? startsWithTab : !startsWithTab;
			double sy = y0 + i * fw;
			double ey = y0 + (i + 1) * fw;
			if (isTab) {
				p.lineTo(baseX, sy + halfK);
				p.lineTo(baseX + tabDir * tabDepth, sy + halfK);
				p.lineTo(baseX + tabDir * tabDepth, ey - halfK);
				p.lineTo(baseX, ey - halfK);
			} else {
				p.lineTo(baseX, ey);
			}
		}
	};

	double layoutY = 0.0;

	// ── 1. Bottom panel (innerW x innerD) with tab slots ──

	{
		QPainterPath bp;
		bp.addRect(0.0, layoutY, innerW, innerD);

		// Slots for X divider bottom tabs
		for (int i = 1; i < rows; ++i) {
			const double slotCY = layoutY + cellD * i;
			for (int j = 0; j < cols; ++j) {
				const double tabCX = (j + 0.5) * cellW;
				const double thw = qMin(T, cellW * 0.2);
				bp.addRect(tabCX - thw - halfK, slotCY - T * 0.5 - halfK,
							2.0 * thw + 2.0 * halfK, T + 2.0 * halfK);
			}
		}

		// Slots for Y divider bottom tabs
		for (int j = 1; j < cols; ++j) {
			const double slotCX = cellW * j;
			for (int i = 0; i < rows; ++i) {
				const double tabCY = layoutY + (i + 0.5) * cellD;
				const double thd = qMin(T, cellD * 0.2);
				bp.addRect(slotCX - T * 0.5 - halfK, tabCY - thd - halfK,
							T + 2.0 * halfK, 2.0 * thd + 2.0 * halfK);
			}
		}

		outerPaths.append(bp);
		layoutY += innerD + spacing;
	}

	// ── 2. Front wall (W x H) with finger-joint slots on side edges ──

	const int cornerFingers = calcFingerCount(H);

	{
		QPainterPath fw;
		fw.moveTo(0.0, layoutY);
		fw.lineTo(W, layoutY);                       // top edge
		traceVFingers(fw, W, layoutY, layoutY + H,   // right edge: slots
					   T, -1.0, cornerFingers, false);
		fw.lineTo(0.0, layoutY + H);                 // bottom edge
		traceVFingers(fw, 0.0, layoutY + H, layoutY, // left edge: slots (bottom to top)
					   T, 1.0, cornerFingers, false);
		fw.closeSubpath();
		outerPaths.append(fw);
		layoutY += H + spacing;
	}

	// ── 3. Back wall (W x H) — same profile as front ──

	{
		QPainterPath bw;
		bw.moveTo(0.0, layoutY);
		bw.lineTo(W, layoutY);
		traceVFingers(bw, W, layoutY, layoutY + H,
					   T, -1.0, cornerFingers, false);
		bw.lineTo(0.0, layoutY + H);
		traceVFingers(bw, 0.0, layoutY + H, layoutY,
					   T, 1.0, cornerFingers, false);
		bw.closeSubpath();
		outerPaths.append(bw);
		layoutY += H + spacing;
	}

	// ── 4. Left wall ((D - 2T) x H) with finger-joint tabs on side edges ──

	{
		QPainterPath lw;
		lw.moveTo(0.0, layoutY);
		lw.lineTo(innerD, layoutY);                      // top
		traceVFingers(lw, innerD, layoutY, layoutY + H,  // right: tabs
					   T, 1.0, cornerFingers, true);
		lw.lineTo(0.0, layoutY + H);                     // bottom
		traceVFingers(lw, 0.0, layoutY + H, layoutY,     // left: tabs
					   T, -1.0, cornerFingers, true);
		lw.closeSubpath();
		outerPaths.append(lw);
		layoutY += H + spacing;
	}

	// ── 5. Right wall — same profile as left ──

	{
		QPainterPath rw;
		rw.moveTo(0.0, layoutY);
		rw.lineTo(innerD, layoutY);
		traceVFingers(rw, innerD, layoutY, layoutY + H,
					   T, 1.0, cornerFingers, true);
		rw.lineTo(0.0, layoutY + H);
		traceVFingers(rw, 0.0, layoutY + H, layoutY,
					   T, -1.0, cornerFingers, true);
		rw.closeSubpath();
		outerPaths.append(rw);
		layoutY += H + spacing;
	}

	// ── 6. X dividers — run left-right, cross-lap slots from top ──
	//    Count: rows - 1, each innerW wide x H tall

	for (int di = 1; di < rows; ++di) {
		QPainterPath xd;
		const double y0 = layoutY;

		xd.moveTo(0.0, y0);

		// Top edge (left to right) with cross-lap slots from top
		for (int j = 1; j < cols; ++j) {
			const double slotCX = j * cellW;
			const double slotL = slotCX - T * 0.5 - halfK;
			const double slotR = slotCX + T * 0.5 + halfK;

			xd.lineTo(slotL, y0);
			xd.lineTo(slotL, y0 + slotHalfH);
			xd.lineTo(slotR, y0 + slotHalfH);
			xd.lineTo(slotR, y0);
		}
		xd.lineTo(innerW, y0);

		// Right edge
		xd.lineTo(innerW, y0 + H);

		// Bottom edge (right to left) with tabs for bottom panel
		for (int j = cols - 1; j >= 0; --j) {
			const double tabCX = (j + 0.5) * cellW;
			const double tR = tabCX + tabHalfW + halfK;
			const double tL = tabCX - tabHalfW - halfK;

			xd.lineTo(tR, y0 + H);
			xd.lineTo(tR, y0 + H + T);
			xd.lineTo(tL, y0 + H + T);
			xd.lineTo(tL, y0 + H);
		}
		xd.lineTo(0.0, y0 + H);

		// Left edge
		xd.closeSubpath();

		xDivPaths.append(xd);
		layoutY += H + T + spacing;
	}

	// ── 7. Y dividers — run front-back, cross-lap slots from bottom ──
	//    Count: cols - 1, each innerD wide x H tall

	for (int dj = 1; dj < cols; ++dj) {
		QPainterPath yd;
		const double y0 = layoutY;

		yd.moveTo(0.0, y0);

		// Top edge: straight
		yd.lineTo(innerD, y0);

		// Right edge
		yd.lineTo(innerD, y0 + H);

		// Bottom edge (right to left) with cross-lap slots from bottom AND tabs
		for (int i = rows - 1; i >= 0; --i) {
			// Tab at centre of row i
			const double tabCX = (i + 0.5) * cellD;
			const double tR = tabCX + tabHalfD + halfK;
			const double tL = tabCX - tabHalfD - halfK;

			yd.lineTo(tR, y0 + H);
			yd.lineTo(tR, y0 + H + T);
			yd.lineTo(tL, y0 + H + T);
			yd.lineTo(tL, y0 + H);

			// Cross-lap slot at left boundary of row i (if i > 0)
			if (i > 0) {
				const double slotCX = i * cellD;
				const double slotR = slotCX + T * 0.5 + halfK;
				const double slotL = slotCX - T * 0.5 - halfK;

				yd.lineTo(slotR, y0 + H);
				yd.lineTo(slotR, y0 + H - slotHalfH);
				yd.lineTo(slotL, y0 + H - slotHalfH);
				yd.lineTo(slotL, y0 + H);
			}
		}
		yd.lineTo(0.0, y0 + H);

		// Left edge
		yd.closeSubpath();

		yDivPaths.append(yd);
		layoutY += H + T + spacing;
	}
}

// ─── Preview ────────────────────────────────────────────────────────────────

QVector<QPainterPath> DividerTrayOverlay::generatePreviewPaths() {
	QVector<QPainterPath> outer, xDivs, yDivs;
	buildAllPaths(outer, xDivs, yDivs);

	QPainterPath outerCombined, xCombined, yCombined;
	for (const auto &p : outer) outerCombined.addPath(p);
	for (const auto &p : xDivs) xCombined.addPath(p);
	for (const auto &p : yDivs) yCombined.addPath(p);

	QPainterPath allPaths;
	allPaths.addPath(outerCombined);
	allPaths.addPath(xCombined);
	allPaths.addPath(yCombined);
	if (allPaths.isEmpty()) return {};

	// Compute a single translation so all groups keep their relative positions
	const QRectF cb = allPaths.boundingRect();
	const QRectF wa = host()->hostWorkAreaRect();
	const QPointF delta(wa.center().x() - cb.center().x(),
						wa.center().y() - cb.center().y());

	outerCombined.translate(delta);
	xCombined.translate(delta);
	yCombined.translate(delta);

	return {outerCombined, xCombined, yCombined};
}

// ─── Commit ─────────────────────────────────────────────────────────────────

void DividerTrayOverlay::commitToCanvas() {
	auto *h = host();
	if (!h->hasStructuredDoc()) return;

	QVector<QPainterPath> outer, xDivs, yDivs;
	buildAllPaths(outer, xDivs, yDivs);

	QPainterPath allPaths;
	for (const auto &p : outer) allPaths.addPath(p);
	for (const auto &p : xDivs) allPaths.addPath(p);
	for (const auto &p : yDivs) allPaths.addPath(p);
	if (allPaths.isEmpty()) return;

	laserapp::SvgDocument before = h->currentDocument();
	laserapp::SvgDocument after = h->makeGeneratorBaseDoc();
	const QVector<int> layers = h->ensureGenLayers(after, 3, QStringLiteral("DividerTray"));
	const int outerLayer = layers.size() > 0 ? layers[0] : 0;
	const int xDivLayer  = layers.size() > 1 ? layers[1] : 0;
	const int yDivLayer  = layers.size() > 2 ? layers[2] : 0;

	const QRectF wa = h->hostWorkAreaRect();
	const QRectF cb = allPaths.boundingRect();
	const QPointF delta(wa.center().x() - cb.center().x(),
						wa.center().y() - cb.center().y());

	QVector<int> newIndices;

	// Outer wall / bottom panel shapes
	for (const auto &p : outer) {
		laserapp::SvgShape shape;
		shape.type = laserapp::SvgShapeType::Path;
		shape.path = p;
		shape.translate = delta;
		shape.layerIndex = outerLayer;
		shape.style.stroke = after.layers[outerLayer].color;
		shape.style.strokeWidth = 1.0;
		shape.style.fillNone = true;
		shape.outputEnabled = true;
		newIndices.push_back(after.shapes.size());
		after.shapes.push_back(std::move(shape));
	}

	// X divider shapes
	for (const auto &p : xDivs) {
		laserapp::SvgShape shape;
		shape.type = laserapp::SvgShapeType::Path;
		shape.path = p;
		shape.translate = delta;
		shape.layerIndex = xDivLayer;
		shape.style.stroke = after.layers[xDivLayer].color;
		shape.style.strokeWidth = 1.0;
		shape.style.fillNone = true;
		shape.outputEnabled = true;
		newIndices.push_back(after.shapes.size());
		after.shapes.push_back(std::move(shape));
	}

	// Y divider shapes
	for (const auto &p : yDivs) {
		laserapp::SvgShape shape;
		shape.type = laserapp::SvgShapeType::Path;
		shape.path = p;
		shape.translate = delta;
		shape.layerIndex = yDivLayer;
		shape.style.stroke = after.layers[yDivLayer].color;
		shape.style.strokeWidth = 1.0;
		shape.style.fillNone = true;
		shape.outputEnabled = true;
		newIndices.push_back(after.shapes.size());
		after.shapes.push_back(std::move(shape));
	}

	h->pushGeneratorCommand(QStringLiteral("Generate Divider Tray"), before, after, newIndices);
	h->showStatusMessage(QStringLiteral("Divider tray created: %1 x %2 mm, %3 cols x %4 rows")
		.arg(trayWidthSpin_->value(), 0, 'f', 1)
		.arg(trayDepthSpin_->value(), 0, 'f', 1)
		.arg(columnsSpin_->value())
		.arg(rowsSpin_->value()), 3000);
}
