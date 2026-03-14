// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include "generator_overlay.h"

class QDoubleSpinBox;
class QSpinBox;
class QComboBox;

/**
 * @brief Canvas overlay for the lamp / light box generator.
 *
 * Generates a flat-pack lamp box with finger-jointed side panels,
 * top panel (with bulb hole) and bottom panel.
 * Layer 1: structure (top and bottom panels).
 * Layer 2: decorative side panels with pattern cutouts.
 */
class LampBoxOverlay : public GeneratorOverlay {
	Q_OBJECT
public:
	explicit LampBoxOverlay(GeneratorOverlayHost *host,
							 QWidget *canvasContainer,
							 QWidget *parent = nullptr);

protected:
	QString generatorTitle() const override { return QStringLiteral("LAMP BOX"); }
	QString settingsKeyBase() const override { return QStringLiteral("Generators/LampBox/"); }
	int overlayWidth() const override { return 300; }
	QColor accentColor() const override { return QColor(220, 180, 60); }
	QVector<QColor> previewColors() const override;

	void buildForm(QFormLayout *form) override;
	void loadSettings(QSettings &s) override;
	void saveSettings(QSettings &s) override;
	QVector<QPainterPath> generatePreviewPaths() override;
	void commitToCanvas() override;

private:
	QDoubleSpinBox *widthSpin_ = nullptr;
	QDoubleSpinBox *heightSpin_ = nullptr;
	QDoubleSpinBox *thicknessSpin_ = nullptr;
	QComboBox *shapeCombo_ = nullptr;
	QComboBox *patternCombo_ = nullptr;
	QSpinBox *densitySpin_ = nullptr;
	QDoubleSpinBox *bulbHoleSpin_ = nullptr;
	QDoubleSpinBox *fingerWidthSpin_ = nullptr;
};
