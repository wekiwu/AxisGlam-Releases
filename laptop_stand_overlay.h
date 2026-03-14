// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include "generator_overlay.h"

class QDoubleSpinBox;
class QSpinBox;
class QCheckBox;

/**
 * @brief Canvas overlay for the laptop stand generator.
 *
 * Generates flat interlocking pieces for a raised laptop stand:
 * two side panels (bridge/arch shape), three cross braces with
 * cross-lap joints, and optional ventilation slots.
 * All pieces laid out flat for laser cutting on a single layer.
 */
class LaptopStandOverlay : public GeneratorOverlay {
	Q_OBJECT
public:
	explicit LaptopStandOverlay(GeneratorOverlayHost *host,
								 QWidget *canvasContainer,
								 QWidget *parent = nullptr);

protected:
	QString generatorTitle() const override { return QStringLiteral("LAPTOP STAND"); }
	QString settingsKeyBase() const override { return QStringLiteral("Generators/LaptopStand/"); }
	int overlayWidth() const override { return 300; }
	QColor accentColor() const override { return QColor(100, 130, 180); }

	void buildForm(QFormLayout *form) override;
	void loadSettings(QSettings &s) override;
	void saveSettings(QSettings &s) override;
	QVector<QPainterPath> generatePreviewPaths() override;
	void commitToCanvas() override;

private:
	QDoubleSpinBox *deviceWidthSpin_ = nullptr;
	QDoubleSpinBox *riserHeightSpin_ = nullptr;
	QDoubleSpinBox *depthSpin_ = nullptr;
	QDoubleSpinBox *thicknessSpin_ = nullptr;
	QCheckBox *ventSlotsCheck_ = nullptr;
	QSpinBox *ventCountSpin_ = nullptr;
	QDoubleSpinBox *kerfSpin_ = nullptr;
};
