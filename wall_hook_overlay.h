// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include "generator_overlay.h"

class QDoubleSpinBox;
class QSpinBox;
class QComboBox;
class QCheckBox;

/**
 * @brief Canvas overlay for the wall hook / key rack generator.
 *
 * Generates a flat back plate with evenly spaced hooks (J-Hook, Peg, or Slot
 * style) and optional mounting holes.  All pieces are laid out flat for laser
 * cutting with interlocking slot/tab joinery.
 */
class WallHookOverlay : public GeneratorOverlay {
	Q_OBJECT
public:
	explicit WallHookOverlay(GeneratorOverlayHost *host,
							  QWidget *canvasContainer,
							  QWidget *parent = nullptr);

protected:
	QString generatorTitle() const override { return QStringLiteral("WALL HOOK RACK"); }
	QString settingsKeyBase() const override { return QStringLiteral("Generators/WallHook/"); }
	QColor accentColor() const override { return QColor(180, 130, 90); }

	void buildForm(QFormLayout *form) override;
	void loadSettings(QSettings &s) override;
	void saveSettings(QSettings &s) override;
	QVector<QPainterPath> generatePreviewPaths() override;
	void commitToCanvas() override;

private:
	QPainterPath buildAllPieces() const;

	QDoubleSpinBox *widthSpin_ = nullptr;
	QDoubleSpinBox *heightSpin_ = nullptr;
	QDoubleSpinBox *thicknessSpin_ = nullptr;
	QSpinBox *hookCountSpin_ = nullptr;
	QComboBox *hookStyleCombo_ = nullptr;
	QDoubleSpinBox *hookLengthSpin_ = nullptr;
	QCheckBox *mountingHolesCheck_ = nullptr;
	QDoubleSpinBox *mountingHoleDiaSpin_ = nullptr;
	QCheckBox *roundedEndsCheck_ = nullptr;
};
