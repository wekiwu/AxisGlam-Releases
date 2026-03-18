// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "gridfinity_overlay.h"
#include "mainwindow.h"
#include "main_helpers.h"

#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QSpinBox>

GridfinityOverlay::GridfinityOverlay(GeneratorOverlayHost *host,
									  QWidget *canvasContainer,
									  QWidget *parent)
	: GeneratorOverlay(host, canvasContainer, parent) {}

QVector<QColor> GridfinityOverlay::previewColors() const {
	return {QColor(80, 160, 200, 220), QColor(60, 130, 170, 220)};
}

void GridfinityOverlay::buildForm(QFormLayout *form) {
	gridXSpin_ = new QSpinBox(this);
	gridXSpin_->setRange(1, 8);
	form->addRow(QStringLiteral("Grid X:"), gridXSpin_);

	gridYSpin_ = new QSpinBox(this);
	gridYSpin_->setRange(1, 8);
	form->addRow(QStringLiteral("Grid Y:"), gridYSpin_);

	cellSizeSpin_ = new QDoubleSpinBox(this);
	cellSizeSpin_->setRange(30.0, 60.0);
	cellSizeSpin_->setDecimals(1);
	cellSizeSpin_->setSuffix(QStringLiteral(" mm"));
	cellSizeSpin_->setToolTip(QStringLiteral("Standard Gridfinity cell is 42 mm"));
	form->addRow(QStringLiteral("Cell size:"), cellSizeSpin_);

	heightSpin_ = new QDoubleSpinBox(this);
	heightSpin_->setRange(15.0, 150.0);
	heightSpin_->setDecimals(1);
	heightSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Bin height:"), heightSpin_);

	thicknessSpin_ = new QDoubleSpinBox(this);
	thicknessSpin_->setRange(1.0, 10.0);
	thicknessSpin_->setDecimals(1);
	thicknessSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Thickness:"), thicknessSpin_);

	outputCombo_ = new QComboBox(this);
	outputCombo_->addItems({QStringLiteral("Baseplate"),
							QStringLiteral("Bin"),
							QStringLiteral("Both")});
	form->addRow(QStringLiteral("Output:"), outputCombo_);

	kerfSpin_ = new QDoubleSpinBox(this);
	kerfSpin_->setRange(0.0, 1.0);
	kerfSpin_->setDecimals(2);
	kerfSpin_->setSingleStep(0.05);
	kerfSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Kerf comp:"), kerfSpin_);

	connect(gridXSpin_, qOverload<int>(&QSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(gridYSpin_, qOverload<int>(&QSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(cellSizeSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(heightSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(thicknessSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(outputCombo_, qOverload<int>(&QComboBox::currentIndexChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(kerfSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
}

void GridfinityOverlay::loadSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	gridXSpin_->setValue(std::clamp(s.value(kb + QStringLiteral("gridX"), 2).toInt(), 1, 8));
	gridYSpin_->setValue(std::clamp(s.value(kb + QStringLiteral("gridY"), 2).toInt(), 1, 8));
	cellSizeSpin_->setValue(s.value(kb + QStringLiteral("cellSize"), 42.0).toDouble());
	heightSpin_->setValue(s.value(kb + QStringLiteral("height"), 42.0).toDouble());
	thicknessSpin_->setValue(s.value(kb + QStringLiteral("thickness"), 3.0).toDouble());
	outputCombo_->setCurrentIndex(std::clamp(s.value(kb + QStringLiteral("output"), 2).toInt(), 0, 2));
	kerfSpin_->setValue(s.value(kb + QStringLiteral("kerf"), 0.1).toDouble());
}

void GridfinityOverlay::saveSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	s.setValue(kb + QStringLiteral("gridX"), gridXSpin_->value());
	s.setValue(kb + QStringLiteral("gridY"), gridYSpin_->value());
	s.setValue(kb + QStringLiteral("cellSize"), cellSizeSpin_->value());
	s.setValue(kb + QStringLiteral("height"), heightSpin_->value());
	s.setValue(kb + QStringLiteral("thickness"), thicknessSpin_->value());
	s.setValue(kb + QStringLiteral("output"), outputCombo_->currentIndex());
	s.setValue(kb + QStringLiteral("kerf"), kerfSpin_->value());
}

void GridfinityOverlay::buildAllPieces(QVector<QPainterPath> &pieces) const {
	const int gx = gridXSpin_->value();
	const int gy = gridYSpin_->value();
	const double cell = cellSizeSpin_->value();
	const double h = heightSpin_->value();
	const double t = thicknessSpin_->value();
	const double kerf = kerfSpin_->value();
	const double hk = kerf * 0.5;
	const int output = outputCombo_->currentIndex(); // 0=Baseplate, 1=Bin, 2=Both

	const double plateW = gx * cell;
	const double plateD = gy * cell;
	const double pegR = std::clamp(cell * 0.06, 1.5, 3.0);

	// Bin outer dimensions (clearance to fit inside grid)
	const double clearance = 0.4;
	const double binW = plateW - clearance;
	const double binD = plateD - clearance;

	// Bottom panel sits inside four walls
	const double botW = binW - 2.0 * t;
	const double botD = binD - 2.0 * t;

	// Finger count along each bottom edge (odd, clamped to 3-13)
	auto oddCount = [](double len, double thick) -> int {
		int n = std::clamp(static_cast<int>(std::round(len / thick)), 3, 13);
		if (n % 2 == 0) ++n;
		return n;
	};

	const int nfW = oddCount(botW, t);
	const int nfD = oddCount(botD, t);
	const double fW = botW / nfW;
	const double fD = botD / nfD;

	QPainterPath basePath;
	QPainterPath binPath;

	// ================================================================
	//  Baseplate: rectangular grid with registration holes per cell
	// ================================================================
	if (output == 0 || output == 2) {
		basePath.addRect(-hk, -hk, plateW + kerf, plateD + kerf);

		for (int cx = 0; cx < gx; ++cx) {
			for (int cy = 0; cy < gy; ++cy) {
				QPainterPath hole;
				hole.addEllipse(QPointF((cx + 0.5) * cell,
										(cy + 0.5) * cell),
								pegR + hk, pegR + hk);
				basePath = main_helpers::safeDiff(basePath, hole);
			}
		}
	}

	// ================================================================
	//  Bin: bottom panel + 2 front/back walls + 2 side walls
	//       all with finger-jointed bottom edges
	// ================================================================
	if (output == 1 || output == 2) {
		// Guard: material too thick for the cell size
		if (botW < t || botD < t) {
			pieces = {basePath, QPainterPath()};
			return;
		}

		const double gap = 10.0;
		double ly = (output == 2) ? (plateD + gap) : 0.0;

		// ---------- Bottom panel with edge slots + registration ----------
		{
			QPainterPath bot;
			bot.addRect(0, ly, botW, botD);

			// Top-edge slots (receive front-wall tabs)
			for (int i = 0; i < nfW; ++i) {
				if (i % 2 == 1) {
					QPainterPath s;
					s.addRect(i * fW - hk, ly - hk,
							  fW + kerf, t + kerf);
					bot = main_helpers::safeDiff(bot, s);
				}
			}

			// Bottom-edge slots (receive back-wall tabs)
			for (int i = 0; i < nfW; ++i) {
				if (i % 2 == 1) {
					QPainterPath s;
					s.addRect(i * fW - hk, ly + botD - t,
							  fW + kerf, t + kerf);
					bot = main_helpers::safeDiff(bot, s);
				}
			}

			// Left-edge slots (receive left-wall tabs)
			for (int i = 0; i < nfD; ++i) {
				if (i % 2 == 1) {
					QPainterPath s;
					s.addRect(-hk, ly + i * fD - hk,
							  t + kerf, fD + kerf);
					bot = main_helpers::safeDiff(bot, s);
				}
			}

			// Right-edge slots (receive right-wall tabs)
			for (int i = 0; i < nfD; ++i) {
				if (i % 2 == 1) {
					QPainterPath s;
					s.addRect(botW - t, ly + i * fD - hk,
							  t + kerf, fD + kerf);
					bot = main_helpers::safeDiff(bot, s);
				}
			}

			// Registration peg holes matching baseplate pegs
			const double halfCl = clearance * 0.5;
			for (int cx = 0; cx < gx; ++cx) {
				for (int cy = 0; cy < gy; ++cy) {
					const double mx = (cx + 0.5) * cell - t - halfCl;
					const double my = (cy + 0.5) * cell - t - halfCl;
					if (mx > pegR && mx < botW - pegR &&
						my > pegR && my < botD - pegR) {
						QPainterPath p;
						p.addEllipse(QPointF(mx, my + ly),
									 pegR - hk, pegR - hk);
						bot = main_helpers::safeDiff(bot, p);
					}
				}
			}

			binPath.addPath(bot);
			ly += botD + gap;
		}

		// ---------- Front / back walls (full bin width, finger tabs on bottom) ----------
		for (int w = 0; w < 2; ++w) {
			QPainterPath wall;
			wall.moveTo(0, ly);
			wall.lineTo(binW, ly);
			wall.lineTo(binW, ly + h);

			// Bottom edge right-to-left with finger tabs at odd positions
			for (int i = nfW - 1; i >= 0; --i) {
				const double fx = t + i * fW;
				if (i % 2 == 1) {
					wall.lineTo(fx + fW + hk, ly + h);
					wall.lineTo(fx + fW + hk, ly + h + t);
					wall.lineTo(fx - hk,      ly + h + t);
					wall.lineTo(fx - hk,      ly + h);
				}
			}

			wall.lineTo(0, ly + h);
			wall.closeSubpath();

			binPath.addPath(wall);
			ly += h + t + gap;
		}

		// ---------- Left / right walls (reduced width, finger tabs on bottom) ----------
		const double sideW = botD;
		for (int w = 0; w < 2; ++w) {
			QPainterPath wall;
			wall.moveTo(0, ly);
			wall.lineTo(sideW, ly);
			wall.lineTo(sideW, ly + h);

			// Bottom edge right-to-left with finger tabs at odd positions
			for (int i = nfD - 1; i >= 0; --i) {
				const double fx = i * fD;
				if (i % 2 == 1) {
					wall.lineTo(fx + fD + hk, ly + h);
					wall.lineTo(fx + fD + hk, ly + h + t);
					wall.lineTo(fx - hk,      ly + h + t);
					wall.lineTo(fx - hk,      ly + h);
				}
			}

			wall.lineTo(0, ly + h);
			wall.closeSubpath();

			binPath.addPath(wall);
			ly += h + t + gap;
		}
	}

	pieces = {basePath, binPath};
}

QVector<QPainterPath> GridfinityOverlay::generatePreviewPaths() {
	QVector<QPainterPath> pcs;
	buildAllPieces(pcs);
	if (pcs.size() < 2) return {};
	if (pcs[0].isEmpty() && pcs[1].isEmpty()) return {};

	return {pcs[0].isEmpty() ? QPainterPath() : centerInWorkArea(pcs[0]),
			pcs[1].isEmpty() ? QPainterPath() : centerInWorkArea(pcs[1])};
}

void GridfinityOverlay::commitToCanvas() {
	auto *h = host();
	if (!h->hasStructuredDoc()) return;

	QVector<QPainterPath> pcs;
	buildAllPieces(pcs);
	if (pcs.size() < 2) return;
	if (pcs[0].isEmpty() && pcs[1].isEmpty()) return;

	laserapp::SvgDocument before = h->currentDocument();
	laserapp::SvgDocument after = h->makeGeneratorBaseDoc();
	const QVector<int> layers = h->ensureGenLayers(after, 2, QStringLiteral("Gridfinity"));
	const int baseLayer = layers.size() > 0 ? layers[0] : 0;
	const int binLayer = layers.size() > 1 ? layers[1] : 0;

	const QRectF wa = h->hostWorkAreaRect();
	QVector<int> newIndices;

	// Baseplate piece
	if (!pcs[0].isEmpty()) {
		const QRectF b = pcs[0].boundingRect();
		const QPointF delta(wa.center().x() - b.center().x(),
							wa.center().y() - b.height() - 5 - b.top());
		laserapp::SvgShape shape;
		shape.type = laserapp::SvgShapeType::Path;
		shape.path = pcs[0];
		shape.translate = delta;
		shape.layerIndex = baseLayer;
		shape.style.stroke = after.layers[baseLayer].color;
		shape.style.strokeWidth = 1.0;
		shape.style.fillNone = true;
		shape.outputEnabled = true;
		newIndices.push_back(after.shapes.size());
		after.shapes.push_back(std::move(shape));
	}

	// Bin pieces
	if (!pcs[1].isEmpty()) {
		const QRectF b = pcs[1].boundingRect();
		const QPointF delta(wa.center().x() - b.center().x(),
							wa.center().y() + 5 - b.top());
		laserapp::SvgShape shape;
		shape.type = laserapp::SvgShapeType::Path;
		shape.path = pcs[1];
		shape.translate = delta;
		shape.layerIndex = binLayer;
		shape.style.stroke = after.layers[binLayer].color;
		shape.style.strokeWidth = 1.0;
		shape.style.fillNone = true;
		shape.outputEnabled = true;
		newIndices.push_back(after.shapes.size());
		after.shapes.push_back(std::move(shape));
	}

	h->pushGeneratorCommand(QStringLiteral("Generate Gridfinity Bin"), before, after, newIndices);
	h->showStatusMessage(QStringLiteral("Gridfinity %1 created: %2x%3 grid, %4 mm cells")
		.arg(outputCombo_->currentText())
		.arg(gridXSpin_->value())
		.arg(gridYSpin_->value())
		.arg(cellSizeSpin_->value(), 0, 'f', 1), 3000);
}
