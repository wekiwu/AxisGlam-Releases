// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include "generator_overlay.h"

class QDoubleSpinBox;
class QSpinBox;
class QComboBox;

/**
 * @brief Canvas overlay for the Gridfinity modular bin generator.
 *
 * Generates a modular grid baseplate and stackable bins inspired
 * by the Gridfinity system, adapted for laser-cut flat stock.
 */
class GridfinityOverlay : public GeneratorOverlay {
	Q_OBJECT
public:
	explicit GridfinityOverlay(GeneratorOverlayHost *host,
								QWidget *canvasContainer,
								QWidget *parent = nullptr);

protected:
	QString generatorTitle() const override { return QStringLiteral("GRIDFINITY BIN"); }
	QString settingsKeyBase() const override { return QStringLiteral("Generators/Gridfinity/"); }
	QColor accentColor() const override { return QColor(80, 160, 200); }
	QVector<QColor> previewColors() const override;

	void buildForm(QFormLayout *form) override;
	void loadSettings(QSettings &s) override;
	void saveSettings(QSettings &s) override;
	QVector<QPainterPath> generatePreviewPaths() override;
	void commitToCanvas() override;

private:
	void buildAllPieces(QVector<QPainterPath> &pieces) const;

	QSpinBox *gridXSpin_ = nullptr;
	QSpinBox *gridYSpin_ = nullptr;
	QDoubleSpinBox *cellSizeSpin_ = nullptr;
	QDoubleSpinBox *heightSpin_ = nullptr;
	QDoubleSpinBox *thicknessSpin_ = nullptr;
	QComboBox *outputCombo_ = nullptr;
	QDoubleSpinBox *kerfSpin_ = nullptr;
};
