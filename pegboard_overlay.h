// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include "generator_overlay.h"

class QDoubleSpinBox;
class QCheckBox;

/**
 * @brief Canvas overlay for the pegboard generator.
 *
 * Generates a rectangular pegboard panel with a regular grid of peg holes,
 * optional rounded corners, and optional mounting holes near the corners.
 */
class PegboardOverlay : public GeneratorOverlay {
	Q_OBJECT
public:
	explicit PegboardOverlay(GeneratorOverlayHost *host,
							  QWidget *canvasContainer,
							  QWidget *parent = nullptr);

protected:
	QString generatorTitle() const override { return QStringLiteral("PEGBOARD"); }
	QString settingsKeyBase() const override { return QStringLiteral("Generators/Pegboard/"); }
	QColor accentColor() const override { return QColor(120, 160, 100); }

	void buildForm(QFormLayout *form) override;
	void loadSettings(QSettings &s) override;
	void saveSettings(QSettings &s) override;
	QVector<QPainterPath> generatePreviewPaths() override;
	void commitToCanvas() override;

private:
	QPainterPath buildPegboardPath() const;

	QDoubleSpinBox *widthSpin_ = nullptr;
	QDoubleSpinBox *heightSpin_ = nullptr;
	QDoubleSpinBox *holeSpacingSpin_ = nullptr;
	QDoubleSpinBox *holeDiaSpin_ = nullptr;
	QDoubleSpinBox *borderMarginSpin_ = nullptr;
	QCheckBox *roundedCornersCheck_ = nullptr;
	QDoubleSpinBox *cornerRadiusSpin_ = nullptr;
	QCheckBox *mountingHolesCheck_ = nullptr;
	QDoubleSpinBox *mountingHoleDiaSpin_ = nullptr;
};
