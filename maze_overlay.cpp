// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "maze_overlay.h"
#include "mainwindow.h"

#include <QDoubleSpinBox>
#include <QSpinBox>
#include <QComboBox>
#include <QFormLayout>

#include <random>
#include <stack>
#include <vector>

MazeOverlay::MazeOverlay(GeneratorOverlayHost *host,
						  QWidget *canvasContainer,
						  QWidget *parent)
	: GeneratorOverlay(host, canvasContainer, parent) {}

void MazeOverlay::buildForm(QFormLayout *form) {
	colsSpin_ = new QSpinBox(this);
	colsSpin_->setRange(3, 100);
	form->addRow(QStringLiteral("Columns:"), colsSpin_);

	rowsSpin_ = new QSpinBox(this);
	rowsSpin_->setRange(3, 100);
	form->addRow(QStringLiteral("Rows:"), rowsSpin_);

	cellSizeSpin_ = new QDoubleSpinBox(this);
	cellSizeSpin_->setRange(2.0, 50.0);
	cellSizeSpin_->setDecimals(1);
	cellSizeSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Cell size:"), cellSizeSpin_);

	wallThickSpin_ = new QDoubleSpinBox(this);
	wallThickSpin_->setRange(0.1, 5.0);
	wallThickSpin_->setDecimals(2);
	wallThickSpin_->setSuffix(QStringLiteral(" mm"));
	form->addRow(QStringLiteral("Wall thickness:"), wallThickSpin_);

	seedSpin_ = new QSpinBox(this);
	seedSpin_->setRange(0, 99999);
	seedSpin_->setToolTip(QStringLiteral("Random seed for maze generation"));
	form->addRow(QStringLiteral("Seed:"), seedSpin_);

	entryCombo_ = new QComboBox(this);
	entryCombo_->addItem(QStringLiteral("Top"));
	entryCombo_->addItem(QStringLiteral("Left"));
	entryCombo_->addItem(QStringLiteral("None"));
	form->addRow(QStringLiteral("Entry:"), entryCombo_);

	exitCombo_ = new QComboBox(this);
	exitCombo_->addItem(QStringLiteral("Bottom"));
	exitCombo_->addItem(QStringLiteral("Right"));
	exitCombo_->addItem(QStringLiteral("None"));
	form->addRow(QStringLiteral("Exit:"), exitCombo_);

	connect(colsSpin_, qOverload<int>(&QSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(rowsSpin_, qOverload<int>(&QSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(cellSizeSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(wallThickSpin_, qOverload<double>(&QDoubleSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(seedSpin_, qOverload<int>(&QSpinBox::valueChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(entryCombo_, qOverload<int>(&QComboBox::currentIndexChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
	connect(exitCombo_, qOverload<int>(&QComboBox::currentIndexChanged),
			this, &GeneratorOverlay::schedulePreviewUpdate);
}

void MazeOverlay::loadSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	colsSpin_->setValue(std::clamp(s.value(kb + QStringLiteral("cols"), 15).toInt(), 3, 100));
	rowsSpin_->setValue(std::clamp(s.value(kb + QStringLiteral("rows"), 15).toInt(), 3, 100));
	cellSizeSpin_->setValue(s.value(kb + QStringLiteral("cellSizeMm"), 5.0).toDouble());
	wallThickSpin_->setValue(s.value(kb + QStringLiteral("wallThickMm"), 0.5).toDouble());
	seedSpin_->setValue(std::clamp(s.value(kb + QStringLiteral("seed"), 42).toInt(), 0, 99999));
	entryCombo_->setCurrentIndex(
		std::clamp(s.value(kb + QStringLiteral("entry"), 0).toInt(), 0, 2));
	exitCombo_->setCurrentIndex(
		std::clamp(s.value(kb + QStringLiteral("exit"), 0).toInt(), 0, 2));
}

void MazeOverlay::saveSettings(QSettings &s) {
	const QString kb = settingsKeyBase();
	s.setValue(kb + QStringLiteral("cols"), colsSpin_->value());
	s.setValue(kb + QStringLiteral("rows"), rowsSpin_->value());
	s.setValue(kb + QStringLiteral("cellSizeMm"), cellSizeSpin_->value());
	s.setValue(kb + QStringLiteral("wallThickMm"), wallThickSpin_->value());
	s.setValue(kb + QStringLiteral("seed"), seedSpin_->value());
	s.setValue(kb + QStringLiteral("entry"), entryCombo_->currentIndex());
	s.setValue(kb + QStringLiteral("exit"), exitCombo_->currentIndex());
}

QPainterPath MazeOverlay::generateMazePath() const {
	const int cols = colsSpin_->value();
	const int rows = rowsSpin_->value();
	const double cellSize = cellSizeSpin_->value();
	const int seed = seedSpin_->value();
	const int entryMode = entryCombo_->currentIndex();   // 0=Top, 1=Left, 2=None
	const int exitMode = exitCombo_->currentIndex();     // 0=Bottom, 1=Right, 2=None

	// Wall bitmask: bit 0=North, 1=East, 2=South, 3=West
	constexpr uint8_t kNorth = 0x1;
	constexpr uint8_t kEast  = 0x2;
	constexpr uint8_t kSouth = 0x4;
	constexpr uint8_t kWest  = 0x8;

	// 1. Initialize grid with all walls present
	std::vector<std::vector<uint8_t>> walls(rows, std::vector<uint8_t>(cols, 0xF));
	std::vector<std::vector<bool>> visited(rows, std::vector<bool>(cols, false));

	// 2. Recursive backtracker using explicit stack (avoids stack overflow)
	struct Cell { int r, c; };
	std::stack<Cell> stack;
	std::mt19937 rng(static_cast<uint32_t>(seed));

	visited[0][0] = true;
	stack.push({0, 0});

	while (!stack.empty()) {
		Cell cur = stack.top();

		// Collect unvisited neighbors
		struct Neighbor { int r, c; uint8_t wallCur, wallNbr; };
		Neighbor neighbors[4];
		int nCount = 0;

		// North
		if (cur.r > 0 && !visited[cur.r - 1][cur.c])
			neighbors[nCount++] = {cur.r - 1, cur.c, kNorth, kSouth};
		// East
		if (cur.c < cols - 1 && !visited[cur.r][cur.c + 1])
			neighbors[nCount++] = {cur.r, cur.c + 1, kEast, kWest};
		// South
		if (cur.r < rows - 1 && !visited[cur.r + 1][cur.c])
			neighbors[nCount++] = {cur.r + 1, cur.c, kSouth, kNorth};
		// West
		if (cur.c > 0 && !visited[cur.r][cur.c - 1])
			neighbors[nCount++] = {cur.r, cur.c - 1, kWest, kEast};

		if (nCount == 0) {
			stack.pop();
			continue;
		}

		// Pick a random unvisited neighbor
		const int pick = static_cast<int>(rng() % static_cast<uint32_t>(nCount));
		const Neighbor &chosen = neighbors[pick];

		// Remove walls between current and chosen
		walls[cur.r][cur.c] &= ~chosen.wallCur;
		walls[chosen.r][chosen.c] &= ~chosen.wallNbr;

		visited[chosen.r][chosen.c] = true;
		stack.push({chosen.r, chosen.c});
	}

	// 3. Remove entry/exit walls
	if (entryMode == 0) // Top: remove north wall of cell (0,0)
		walls[0][0] &= ~kNorth;
	else if (entryMode == 1) // Left: remove west wall of cell (0,0)
		walls[0][0] &= ~kWest;

	if (exitMode == 0) // Bottom: remove south wall of cell (rows-1, cols-1)
		walls[rows - 1][cols - 1] &= ~kSouth;
	else if (exitMode == 1) // Right: remove east wall of cell (rows-1, cols-1)
		walls[rows - 1][cols - 1] &= ~kEast;

	// 4. Convert wall grid to QPainterPath
	QPainterPath mazePath;

	for (int r = 0; r < rows; ++r) {
		for (int c = 0; c < cols; ++c) {
			const double x = c * cellSize;
			const double y = r * cellSize;

			// North wall: top edge of cell
			if (walls[r][c] & kNorth) {
				mazePath.moveTo(x, y);
				mazePath.lineTo(x + cellSize, y);
			}
			// West wall: left edge of cell
			if (walls[r][c] & kWest) {
				mazePath.moveTo(x, y);
				mazePath.lineTo(x, y + cellSize);
			}
			// East wall for rightmost column
			if (c == cols - 1 && (walls[r][c] & kEast)) {
				mazePath.moveTo(x + cellSize, y);
				mazePath.lineTo(x + cellSize, y + cellSize);
			}
			// South wall for bottom row
			if (r == rows - 1 && (walls[r][c] & kSouth)) {
				mazePath.moveTo(x, y + cellSize);
				mazePath.lineTo(x + cellSize, y + cellSize);
			}
		}
	}

	return mazePath;
}

QVector<QPainterPath> MazeOverlay::generatePreviewPaths() {
	QPainterPath pp = generateMazePath();
	if (pp.isEmpty()) return {};
	return {centerInWorkArea(pp)};
}

void MazeOverlay::commitToCanvas() {
	auto *h = host();
	if (!h->hasStructuredDoc()) return;

	laserapp::SvgDocument before = h->currentDocument();
	laserapp::SvgDocument after = h->makeGeneratorBaseDoc();
	const QVector<int> layers = h->ensureGenLayers(after, 1, QStringLiteral("Maze"));
	const int layerIdx = layers.isEmpty() ? 0 : layers[0];
	const QColor c = after.layers[layerIdx].color;

	QPainterPath pp = generateMazePath();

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

	h->pushGeneratorCommand(QStringLiteral("Generate Maze"), before, after, newIndices);
	h->showStatusMessage(QStringLiteral("Maze created: %1x%2 cells, cell size %3 mm")
		.arg(colsSpin_->value())
		.arg(rowsSpin_->value())
		.arg(cellSizeSpin_->value(), 0, 'f', 1), 3000);
}
