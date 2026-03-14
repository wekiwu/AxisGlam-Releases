// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include "generator_overlay.h"

#include <vector>

class QDoubleSpinBox;
class QSpinBox;
class QComboBox;

/**
 * @brief Canvas overlay for the maze generator.
 *
 * Generates a perfect maze using recursive backtracker (stack-based DFS)
 * with configurable grid size, cell dimensions, wall thickness, and
 * optional entry/exit openings.
 */
class MazeOverlay : public GeneratorOverlay {
	Q_OBJECT
public:
	explicit MazeOverlay(GeneratorOverlayHost *host,
						  QWidget *canvasContainer,
						  QWidget *parent = nullptr);

protected:
	QString generatorTitle() const override { return QStringLiteral("MAZE GENERATOR"); }
	QString settingsKeyBase() const override { return QStringLiteral("Generators/Maze/"); }
	int overlayWidth() const override { return 300; }
	QColor accentColor() const override { return QColor(80, 200, 80); }

	void buildForm(QFormLayout *form) override;
	void loadSettings(QSettings &s) override;
	void saveSettings(QSettings &s) override;
	QVector<QPainterPath> generatePreviewPaths() override;
	void commitToCanvas() override;

private:
	QPainterPath generateMazePath() const;

	QSpinBox *colsSpin_ = nullptr;
	QSpinBox *rowsSpin_ = nullptr;
	QDoubleSpinBox *cellSizeSpin_ = nullptr;
	QDoubleSpinBox *wallThickSpin_ = nullptr;
	QSpinBox *seedSpin_ = nullptr;
	QComboBox *entryCombo_ = nullptr;
	QComboBox *exitCombo_ = nullptr;
};
