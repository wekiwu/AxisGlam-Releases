// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "chess_set_overlay.h"
#include "mainwindow.h"
#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QtMath>

ChessSetOverlay::ChessSetOverlay(GeneratorOverlayHost *host, QWidget *canvasContainer, QWidget *parent)
	: GeneratorOverlay(host, canvasContainer, parent) {}

void ChessSetOverlay::buildForm(QFormLayout *form) {
	squareSizeSpin_ = new QDoubleSpinBox(this);
	squareSizeSpin_->setRange(20.0, 60.0);
	squareSizeSpin_->setDecimals(1);
	squareSizeSpin_->setSuffix(QStringLiteral(" mm"));
	squareSizeSpin_->setToolTip(QStringLiteral("Size of each board square"));
	form->addRow(QStringLiteral("Square size:"), squareSizeSpin_);

	pieceStyleCombo_ = new QComboBox(this);
	pieceStyleCombo_->addItems({QStringLiteral("Classic"), QStringLiteral("Minimal"),
								QStringLiteral("Ornate")});
	pieceStyleCombo_->setToolTip(QStringLiteral("Visual style for piece silhouettes"));
	form->addRow(QStringLiteral("Piece style:"), pieceStyleCombo_);

	boardCheck_ = new QCheckBox(QStringLiteral("Include board"), this);
	boardCheck_->setToolTip(QStringLiteral("Generate an 8\u00d78 checkerboard"));
	form->addRow(boardCheck_);

	connect(squareSizeSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged), this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(pieceStyleCombo_, qOverload<int>(&QComboBox::currentIndexChanged), this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(boardCheck_, &QCheckBox::toggled, this, &GeneratorOverlay::schedulePreviewUpdate);
}

void ChessSetOverlay::loadSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	squareSizeSpin_->setValue(s.value(kb + "squareMm", 35.0).toDouble());
	pieceStyleCombo_->setCurrentIndex(std::clamp(s.value(kb + "style", 0).toInt(), 0, 2));
	boardCheck_->setChecked(s.value(kb + "board", true).toBool());
}

void ChessSetOverlay::saveSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	s.setValue(kb + "squareMm", squareSizeSpin_->value());
	s.setValue(kb + "style", pieceStyleCombo_->currentIndex());
	s.setValue(kb + "board", boardCheck_->isChecked());
}

// Standing piece silhouette profiles (flat, meant to stand in a base slot)
static QPainterPath makePieceSilhouette(double w, double h, int pieceType, int style) {
	QPainterPath p;
	double hw = w / 2.0;

	// 0=King, 1=Queen, 2=Bishop, 3=Knight, 4=Rook, 5=Pawn
	switch (pieceType) {
	case 0: { // King
		p.moveTo(-hw, h);
		p.lineTo(-hw, h * 0.7);
		p.lineTo(-hw * 0.6, h * 0.65);
		p.lineTo(-hw * 0.5, h * 0.3);
		p.lineTo(-hw * 0.3, h * 0.25);
		// Cross on top
		p.lineTo(-hw * 0.3, h * 0.15);
		p.lineTo(-hw * 0.6, h * 0.15);
		p.lineTo(-hw * 0.6, h * 0.08);
		p.lineTo(-hw * 0.15, h * 0.08);
		p.lineTo(-hw * 0.15, 0);
		p.lineTo(hw * 0.15, 0);
		p.lineTo(hw * 0.15, h * 0.08);
		p.lineTo(hw * 0.6, h * 0.08);
		p.lineTo(hw * 0.6, h * 0.15);
		p.lineTo(hw * 0.3, h * 0.15);
		p.lineTo(hw * 0.3, h * 0.25);
		p.lineTo(hw * 0.5, h * 0.3);
		p.lineTo(hw * 0.6, h * 0.65);
		p.lineTo(hw, h * 0.7);
		p.lineTo(hw, h);
		p.closeSubpath();
		break;
	}
	case 1: { // Queen
		p.moveTo(-hw, h);
		p.lineTo(-hw, h * 0.7);
		p.lineTo(-hw * 0.55, h * 0.6);
		p.lineTo(-hw * 0.5, h * 0.25);
		// Crown points
		p.lineTo(-hw * 0.7, h * 0.08);
		p.lineTo(-hw * 0.35, h * 0.18);
		p.lineTo(0, 0);
		p.lineTo(hw * 0.35, h * 0.18);
		p.lineTo(hw * 0.7, h * 0.08);
		p.lineTo(hw * 0.5, h * 0.25);
		p.lineTo(hw * 0.55, h * 0.6);
		p.lineTo(hw, h * 0.7);
		p.lineTo(hw, h);
		p.closeSubpath();
		break;
	}
	case 2: { // Bishop
		p.moveTo(-hw, h);
		p.lineTo(-hw, h * 0.7);
		p.lineTo(-hw * 0.5, h * 0.6);
		p.lineTo(-hw * 0.4, h * 0.25);
		p.lineTo(-hw * 0.15, h * 0.15);
		p.cubicTo(-hw * 0.15, h * 0.05, 0, 0, 0, 0);
		p.cubicTo(0, 0, hw * 0.15, h * 0.05, hw * 0.15, h * 0.15);
		p.lineTo(hw * 0.4, h * 0.25);
		p.lineTo(hw * 0.5, h * 0.6);
		p.lineTo(hw, h * 0.7);
		p.lineTo(hw, h);
		p.closeSubpath();
		// Diagonal slit
		if (style != 1) {
			p.moveTo(-hw * 0.1, h * 0.2);
			p.lineTo(hw * 0.25, h * 0.35);
		}
		break;
	}
	case 3: { // Knight
		p.moveTo(-hw, h);
		p.lineTo(-hw, h * 0.7);
		p.lineTo(-hw * 0.5, h * 0.6);
		p.lineTo(-hw * 0.5, h * 0.35);
		// Horse head profile
		p.lineTo(-hw * 0.4, h * 0.25);
		p.lineTo(-hw * 0.6, h * 0.1);
		p.lineTo(-hw * 0.3, h * 0.05);
		p.lineTo(0, 0);
		p.lineTo(hw * 0.4, h * 0.05);
		p.lineTo(hw * 0.5, h * 0.15);
		p.lineTo(hw * 0.3, h * 0.3);
		p.lineTo(hw * 0.5, h * 0.6);
		p.lineTo(hw, h * 0.7);
		p.lineTo(hw, h);
		p.closeSubpath();
		break;
	}
	case 4: { // Rook
		p.moveTo(-hw, h);
		p.lineTo(-hw, h * 0.7);
		p.lineTo(-hw * 0.6, h * 0.65);
		p.lineTo(-hw * 0.6, h * 0.2);
		// Battlements
		p.lineTo(-hw * 0.7, h * 0.2);
		p.lineTo(-hw * 0.7, 0);
		p.lineTo(-hw * 0.35, 0);
		p.lineTo(-hw * 0.35, h * 0.1);
		p.lineTo(hw * 0.35, h * 0.1);
		p.lineTo(hw * 0.35, 0);
		p.lineTo(hw * 0.7, 0);
		p.lineTo(hw * 0.7, h * 0.2);
		p.lineTo(hw * 0.6, h * 0.2);
		p.lineTo(hw * 0.6, h * 0.65);
		p.lineTo(hw, h * 0.7);
		p.lineTo(hw, h);
		p.closeSubpath();
		break;
	}
	case 5: { // Pawn
		p.moveTo(-hw, h);
		p.lineTo(-hw, h * 0.75);
		p.lineTo(-hw * 0.5, h * 0.65);
		p.lineTo(-hw * 0.35, h * 0.4);
		// Round head
		p.cubicTo(-hw * 0.5, h * 0.2, -hw * 0.4, h * 0.05, 0, h * 0.05);
		p.cubicTo(hw * 0.4, h * 0.05, hw * 0.5, h * 0.2, hw * 0.35, h * 0.4);
		p.lineTo(hw * 0.5, h * 0.65);
		p.lineTo(hw, h * 0.75);
		p.lineTo(hw, h);
		p.closeSubpath();
		break;
	}
	}

	// Base slot for standing
	double slotW = 3.0;
	p.addRect(-slotW / 2.0, h - 1.0, slotW, 5.0);

	return p;
}

QVector<QPainterPath> ChessSetOverlay::generatePreviewPaths() {
	const double sq = squareSizeSpin_->value();
	const int style = pieceStyleCombo_->currentIndex();
	const bool wantBoard = boardCheck_->isChecked();

	QPainterPath combined;

	// Piece dimensions
	double pieceW = sq * 0.7;
	double pieceH = sq * 1.2;
	double spacing = 4.0;

	// Layout: row of each piece type x 2 (one per color), plus extras
	// Pieces: King, Queen, Bishop x2, Knight x2, Rook x2, Pawn x8 = 16 per side = 32 total
	struct PieceDef { int type; int count; };
	PieceDef pieces[] = {{0,1},{1,1},{2,2},{3,2},{4,2},{5,8}};

	double ox = 0;
	double oy = 0;
	int col = 0;
	int maxCols = 8;

	for (int side = 0; side < 2; ++side) {
		for (const auto &pd : pieces) {
			for (int j = 0; j < pd.count; ++j) {
				QPainterPath piece = makePieceSilhouette(pieceW, pieceH, pd.type, style);
				QTransform t;
				t.translate(col * (pieceW + spacing), oy);
				combined.addPath(t.map(piece));
				col++;
				if (col >= maxCols) {
					col = 0;
					oy += pieceH + spacing + 5.0;
				}
			}
		}
		if (col > 0) {
			oy += pieceH + spacing + 5.0;
			col = 0;
		}
	}

	// Base strips with slots for each piece
	double baseStripW = maxCols * (pieceW + spacing);
	double baseStripH = 8.0;
	double slotW = 3.0;
	for (int row = 0; row < 4; ++row) {
		double by = oy + row * (baseStripH + spacing);
		QPainterPath strip;
		strip.addRect(0, by, baseStripW, baseStripH);
		for (int s = 0; s < 8; ++s) {
			double sx = s * (pieceW + spacing) + pieceW / 2.0 - slotW / 2.0;
			strip.addRect(sx, by + baseStripH / 2.0 - slotW / 2.0, slotW, slotW);
		}
		combined.addPath(strip);
	}
	oy += 4 * (baseStripH + spacing) + 5.0;

	// Board
	if (wantBoard) {
		double boardSize = sq * 8;
		double bx = -boardSize / 2.0 + baseStripW / 2.0;
		combined.addRect(bx, oy, boardSize, boardSize);
		// Grid lines
		for (int i = 1; i < 8; ++i) {
			combined.moveTo(bx + i * sq, oy);
			combined.lineTo(bx + i * sq, oy + boardSize);
			combined.moveTo(bx, oy + i * sq);
			combined.lineTo(bx + boardSize, oy + i * sq);
		}
	}

	if (combined.isEmpty()) return {};
	return {centerInWorkArea(combined)};
}

void ChessSetOverlay::commitToCanvas() {
	auto *h = host();
	if (!h->hasStructuredDoc()) return;

	laserapp::SvgDocument before = h->currentDocument();
	laserapp::SvgDocument after = h->makeGeneratorBaseDoc();
	auto layers = h->ensureGenLayers(after, 1, QStringLiteral("Chess"));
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

	h->pushGeneratorCommand(QStringLiteral("Generate Chess Set"), before, after, newIndices);
	h->showStatusMessage(QStringLiteral("Chess set: %1mm squares, %2")
		.arg(squareSizeSpin_->value(), 0, 'f', 1)
		.arg(pieceStyleCombo_->currentText()), 3000);
}
