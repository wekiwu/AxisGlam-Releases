// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include "generator_overlay.h"

class QDoubleSpinBox;
class QSpinBox;

/**
 * @brief Canvas overlay for the dice tower generator.
 *
 * Generates a dice tower from flat laser-cut pieces: 4 walls
 * plus internal baffles that tumble dice, with finger joints
 * at corners and kerf compensation.
 */
class DiceTowerOverlay : public GeneratorOverlay {
	Q_OBJECT
public:
	explicit DiceTowerOverlay(GeneratorOverlayHost *host,
							   QWidget *canvasContainer,
							   QWidget *parent = nullptr);

protected:
	QString generatorTitle() const override { return QStringLiteral("DICE TOWER"); }
	QString settingsKeyBase() const override { return QStringLiteral("Generators/DiceTower/"); }
	QColor accentColor() const override { return QColor(200, 100, 80); }

	void buildForm(QFormLayout *form) override;
	void loadSettings(QSettings &s) override;
	void saveSettings(QSettings &s) override;
	QVector<QPainterPath> generatePreviewPaths() override;
	void commitToCanvas() override;

private:
	QPainterPath buildAllPieces() const;

	QDoubleSpinBox *towerWidthSpin_ = nullptr;
	QDoubleSpinBox *towerDepthSpin_ = nullptr;
	QDoubleSpinBox *towerHeightSpin_ = nullptr;
	QDoubleSpinBox *thicknessSpin_ = nullptr;
	QSpinBox *baffleCountSpin_ = nullptr;
	QDoubleSpinBox *exitRampAngleSpin_ = nullptr;
	QDoubleSpinBox *kerfSpin_ = nullptr;
};
