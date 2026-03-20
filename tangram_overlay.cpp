// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "tangram_overlay.h"
#include "mainwindow.h"
#include <QCheckBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QtMath>

TangramOverlay::TangramOverlay(GeneratorOverlayHost *host, QWidget *canvasContainer, QWidget *parent)
	: GeneratorOverlay(host, canvasContainer, parent) {}

void TangramOverlay::buildForm(QFormLayout *form) {
	sizeSpin_ = new QDoubleSpinBox(this);
	sizeSpin_->setRange(50.0, 300.0);
	sizeSpin_->setDecimals(1);
	sizeSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Size:"), sizeSpin_);

	frameCheck_ = new QCheckBox(QStringLiteral("Include frame"), this);
	form->addRow(frameCheck_);

	connect(sizeSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged), this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(frameCheck_, &QCheckBox::toggled, this, &GeneratorOverlay::schedulePreviewUpdate);
}

void TangramOverlay::loadSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	sizeSpin_->setValue(s.value(kb + "sizeMm", 120.0).toDouble());
	frameCheck_->setChecked(s.value(kb + "frame", true).toBool());
}

void TangramOverlay::saveSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	s.setValue(kb + "sizeMm", sizeSpin_->value());
	s.setValue(kb + "frame", frameCheck_->isChecked());
}

QVector<QPainterPath> TangramOverlay::generatePreviewPaths() {
	const double sz = sizeSpin_->value();
	const bool wantFrame = frameCheck_->isChecked();
	const double half = sz / 2.0;

	// Classic tangram: 7 pieces arranged in a square
	// Coordinates in unit square [0,1] × [0,1], scaled to sz
	// Using traditional dissection of the square
	QPainterPath combined;

	auto pt = [&](double x, double y) -> QPointF {
		return QPointF((x - 0.5) * sz, (y - 0.5) * sz);
	};

	// Piece 1: Large triangle (top-left half)
	QPainterPath p1;
	p1.moveTo(pt(0, 0));
	p1.lineTo(pt(1, 0));
	p1.lineTo(pt(0, 1));
	p1.closeSubpath();
	combined.addPath(p1);

	// Piece 2: Large triangle (bottom-right half)
	QPainterPath p2;
	p2.moveTo(pt(1, 0));
	p2.lineTo(pt(1, 1));
	p2.lineTo(pt(0, 1));
	p2.closeSubpath();
	combined.addPath(p2);

	// Piece 3: Medium triangle
	QPainterPath p3;
	p3.moveTo(pt(0, 0));
	p3.lineTo(pt(0.5, 0.5));
	p3.lineTo(pt(0, 1));
	p3.closeSubpath();
	combined.addPath(p3);

	// Piece 4: Small triangle (top)
	QPainterPath p4;
	p4.moveTo(pt(0.5, 0));
	p4.lineTo(pt(0.75, 0.25));
	p4.lineTo(pt(0.5, 0.5));
	p4.closeSubpath();
	combined.addPath(p4);

	// Piece 5: Small triangle (right)
	QPainterPath p5;
	p5.moveTo(pt(0.75, 0.75));
	p5.lineTo(pt(1, 0.5));
	p5.lineTo(pt(1, 1));
	p5.closeSubpath();
	combined.addPath(p5);

	// Piece 6: Square (center)
	QPainterPath p6;
	p6.moveTo(pt(0.5, 0.5));
	p6.lineTo(pt(0.75, 0.25));
	p6.lineTo(pt(1, 0.5));
	p6.lineTo(pt(0.75, 0.75));
	p6.closeSubpath();
	combined.addPath(p6);

	// Piece 7: Parallelogram
	QPainterPath p7;
	p7.moveTo(pt(0.5, 0));
	p7.lineTo(pt(0.75, 0.25));
	p7.lineTo(pt(0.5, 0.5));
	p7.lineTo(pt(0.25, 0.25));
	p7.closeSubpath();
	combined.addPath(p7);

	if (wantFrame) {
		double margin = 5.0;
		double frameW = sz + margin * 2;
		QPainterPath frame;
		frame.addRect(-frameW / 2.0, -frameW / 2.0, frameW, frameW);
		// Inner cutout exactly the puzzle size
		QPainterPath inner;
		inner.addRect(-half, -half, sz, sz);
		frame = frame.subtracted(inner);
		combined.addPath(frame);
	}

	if (combined.isEmpty()) return {};
	return {centerInWorkArea(combined)};
}

void TangramOverlay::commitToCanvas() {
	auto *h = host();
	if (!h->hasStructuredDoc()) return;

	laserapp::SvgDocument before = h->currentDocument();
	laserapp::SvgDocument after = h->makeGeneratorBaseDoc();
	auto layers = h->ensureGenLayers(after, 1, QStringLiteral("Tangram"));
	QVector<int> newIndices;

	auto paths = generatePreviewPaths();
	if (paths.isEmpty()) return;

	laserapp::SvgShape s;
	s.type = laserapp::SvgShapeType::Path;
	s.layerIndex = layers[0];
	s.path = paths[0];
	s.style.stroke = after.layers[layers[0]].color;
	s.style.fillNone = true;
	newIndices.push_back(after.shapes.size());
	after.shapes.push_back(std::move(s));

	h->pushGeneratorCommand(QStringLiteral("Generate Tangram"), before, after, newIndices);
	h->showStatusMessage(QStringLiteral("Tangram: %1mm, 7 pieces")
		.arg(sizeSpin_->value(), 0, 'f', 1), 3000);
}
