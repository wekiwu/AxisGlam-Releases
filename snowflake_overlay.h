// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include "generator_overlay.h"

class QComboBox;
class QDoubleSpinBox;
class QSpinBox;

/**
 * @brief Canvas overlay for the snowflake generator.
 *
 * Generates unique 6-fold symmetric snowflake designs with algorithmically-
 * created crystal branches.  Supports four arm styles (Needle, Dendrite,
 * Plate, Fern), recursive branch levels, and a deterministic seed for
 * reproducible sub-branch variation.
 */
class SnowflakeOverlay : public GeneratorOverlay {
	Q_OBJECT
public:
	explicit SnowflakeOverlay(GeneratorOverlayHost *host,
							  QWidget *canvasContainer,
							  QWidget *parent = nullptr);

protected:
	QString generatorTitle() const override { return QStringLiteral("SNOWFLAKE"); }
	QString settingsKeyBase() const override { return QStringLiteral("Generators/Snowflake/"); }
	QColor accentColor() const override { return QColor(100, 180, 220); }

	void buildForm(QFormLayout *form) override;
	void loadSettings(QSettings &s) override;
	void saveSettings(QSettings &s) override;
	QVector<QPainterPath> generatePreviewPaths() override;
	void commitToCanvas() override;

private:
	QPainterPath buildSnowflakePath() const;

	QDoubleSpinBox *diameterSpin_ = nullptr;
	QSpinBox *levelsSpin_ = nullptr;
	QComboBox *armStyleCombo_ = nullptr;
	QDoubleSpinBox *branchAngleSpin_ = nullptr;
	QDoubleSpinBox *thicknessSpin_ = nullptr;
	QDoubleSpinBox *holeDiaSpin_ = nullptr;
	QDoubleSpinBox *holeInsetSpin_ = nullptr;
	QSpinBox *seedSpin_ = nullptr;
};
