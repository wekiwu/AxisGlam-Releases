// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include "generator_overlay.h"

class QDoubleSpinBox;
class QSpinBox;
class QLabel;

/**
 * @brief Canvas overlay for the jigsaw puzzle generator.
 *
 * Replaces the former modal QDialog in MainWindow::generatePuzzle().
 */
class PuzzleOverlay : public GeneratorOverlay {
	Q_OBJECT
public:
	explicit PuzzleOverlay(GeneratorOverlayHost *host,
						   QWidget *canvasContainer,
						   QWidget *parent = nullptr);

protected:
	QString generatorTitle() const override { return QStringLiteral("PUZZLE GENERATOR"); }
	QString settingsKeyBase() const override { return QStringLiteral("Generators/Puzzle/"); }
	int overlayWidth() const override { return 280; }
	QColor accentColor() const override { return QColor(100, 180, 255); }

	void buildForm(QFormLayout *form) override;
	void loadSettings(QSettings &s) override;
	void saveSettings(QSettings &s) override;
	QVector<QPainterPath> generatePreviewPaths() override;
	void commitToCanvas() override;

private:
	void updatePiecesLabel();

	QDoubleSpinBox *widthSpin_ = nullptr;
	QDoubleSpinBox *heightSpin_ = nullptr;
	QSpinBox *colsSpin_ = nullptr;
	QSpinBox *rowsSpin_ = nullptr;
	QDoubleSpinBox *tabSizeSpin_ = nullptr;
	QDoubleSpinBox *tabNeckSpin_ = nullptr;
	QSpinBox *seedSpin_ = nullptr;
	QLabel *piecesLabel_ = nullptr;
};
