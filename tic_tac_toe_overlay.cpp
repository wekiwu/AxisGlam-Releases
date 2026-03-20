// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "tic_tac_toe_overlay.h"
#include "mainwindow.h"
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QtMath>

TicTacToeOverlay::TicTacToeOverlay(GeneratorOverlayHost *host, QWidget *canvasContainer, QWidget *parent)
	: GeneratorOverlay(host, canvasContainer, parent) {}

void TicTacToeOverlay::buildForm(QFormLayout *form) {
	sizeSpin_ = new QDoubleSpinBox(this);
	sizeSpin_->setRange(60.0, 300.0);
	sizeSpin_->setDecimals(1);
	sizeSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Board size:"), sizeSpin_);

	styleCombo_ = new QComboBox(this);
	styleCombo_->addItems({QStringLiteral("Classic"), QStringLiteral("Rounded"),
						   QStringLiteral("Raised Grid")});
	form->addRow(QStringLiteral("Style:"), styleCombo_);

	connect(sizeSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged), this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(styleCombo_, qOverload<int>(&QComboBox::currentIndexChanged), this, &GeneratorOverlay::schedulePreviewUpdate);
}

void TicTacToeOverlay::loadSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	sizeSpin_->setValue(s.value(kb + "sizeMm", 120.0).toDouble());
	styleCombo_->setCurrentIndex(std::clamp(s.value(kb + "style", 0).toInt(), 0, 2));
}

void TicTacToeOverlay::saveSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	s.setValue(kb + "sizeMm", sizeSpin_->value());
	s.setValue(kb + "style", styleCombo_->currentIndex());
}

QVector<QPainterPath> TicTacToeOverlay::generatePreviewPaths() {
	const double sz = sizeSpin_->value();
	const int style = styleCombo_->currentIndex();
	const double cell = sz / 3.0;
	const double half = sz / 2.0;
	const double spacing = 6.0;

	QPainterPath combined;

	// Board
	if (style == 0) {
		// Classic: outer rect + grid lines
		combined.addRect(-half, -half, sz, sz);
		for (int i = 1; i < 3; ++i) {
			combined.moveTo(-half + i * cell, -half);
			combined.lineTo(-half + i * cell, half);
			combined.moveTo(-half, -half + i * cell);
			combined.lineTo(half, -half + i * cell);
		}
	} else if (style == 1) {
		// Rounded
		combined.addRoundedRect(-half, -half, sz, sz, cell * 0.15, cell * 0.15);
		for (int i = 1; i < 3; ++i) {
			combined.moveTo(-half + i * cell, -half + 3);
			combined.lineTo(-half + i * cell, half - 3);
			combined.moveTo(-half + 3, -half + i * cell);
			combined.lineTo(half - 3, -half + i * cell);
		}
	} else {
		// Raised grid: individual cell cut-outs (9 squares slightly smaller)
		double gap = 2.0;
		double cSz = cell - gap;
		for (int ix = 0; ix < 3; ++ix) {
			for (int iy = 0; iy < 3; ++iy) {
				double cx = -half + ix * cell + gap / 2.0;
				double cy = -half + iy * cell + gap / 2.0;
				combined.addRoundedRect(cx, cy, cSz, cSz, 2.0, 2.0);
			}
		}
	}

	// Pieces - 5 X's and 5 O's
	double pieceR = cell * 0.3;
	double pieceY = half + spacing;

	// O pieces in a row
	for (int i = 0; i < 5; ++i) {
		double px = -half + (i + 0.5) * (cell * 0.8);
		combined.addEllipse(QPointF(px, pieceY + pieceR), pieceR, pieceR);
		combined.addEllipse(QPointF(px, pieceY + pieceR), pieceR * 0.5, pieceR * 0.5);
	}

	// X pieces in a row below
	double xY = pieceY + pieceR * 2.5 + spacing;
	for (int i = 0; i < 5; ++i) {
		double px = -half + (i + 0.5) * (cell * 0.8);
		double armLen = pieceR * 0.8;
		double armW = pieceR * 0.2;
		// Two crossed rectangles
		QPainterPath xPiece;
		QTransform t1, t2;
		QPainterPath bar;
		bar.addRect(-armLen, -armW, armLen * 2, armW * 2);
		t1.translate(px, xY);
		t1.rotate(45);
		xPiece.addPath(t1.map(bar));
		t2.translate(px, xY);
		t2.rotate(-45);
		xPiece.addPath(t2.map(bar));
		combined.addPath(xPiece.simplified());
	}

	if (combined.isEmpty()) return {};
	return {centerInWorkArea(combined)};
}

void TicTacToeOverlay::commitToCanvas() {
	auto *h = host();
	if (!h->hasStructuredDoc()) return;

	laserapp::SvgDocument before = h->currentDocument();
	laserapp::SvgDocument after = h->makeGeneratorBaseDoc();
	auto layers = h->ensureGenLayers(after, 1, QStringLiteral("TicTacToe"));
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

	h->pushGeneratorCommand(QStringLiteral("Generate Tic-Tac-Toe"), before, after, newIndices);
	h->showStatusMessage(QStringLiteral("Tic-Tac-Toe: %1mm, %2")
		.arg(sizeSpin_->value(), 0, 'f', 1)
		.arg(styleCombo_->currentText()), 3000);
}
