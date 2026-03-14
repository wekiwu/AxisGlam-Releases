// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include "generator_overlay.h"

class QDoubleSpinBox;
class QSpinBox;
class QComboBox;

/**
 * @brief Canvas overlay for the nesting ornament set generator.
 *
 * Generates concentric ornament shapes (star, tree, snowflake, circle,
 * heart) that nest/stack together or can be used individually.  Supports
 * connected (bridged) and free (separate pieces) layout modes with
 * configurable nesting levels, size decrement, and hanging holes.
 */
class NestingOrnamentOverlay : public GeneratorOverlay {
	Q_OBJECT
public:
	explicit NestingOrnamentOverlay(GeneratorOverlayHost *host,
									QWidget *canvasContainer,
									QWidget *parent = nullptr);

protected:
	QString generatorTitle() const override { return QStringLiteral("NESTING ORNAMENT SET"); }
	QString settingsKeyBase() const override { return QStringLiteral("Generators/NestingOrnament/"); }
	QColor accentColor() const override { return QColor(160, 100, 180); }

	void buildForm(QFormLayout *form) override;
	void loadSettings(QSettings &s) override;
	void saveSettings(QSettings &s) override;
	QVector<QPainterPath> generatePreviewPaths() override;
	void commitToCanvas() override;

private:
	QComboBox *shapeCombo_ = nullptr;
	QDoubleSpinBox *outerSizeSpin_ = nullptr;
	QSpinBox *levelsSpin_ = nullptr;
	QDoubleSpinBox *decrementSpin_ = nullptr;
	QComboBox *bridgeStyleCombo_ = nullptr;
	QDoubleSpinBox *hangingHoleSpin_ = nullptr;
};
