// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include "generator_overlay.h"

class QDoubleSpinBox;
class QSpinBox;
class QComboBox;

/**
 * @brief Canvas overlay for the flexure/living spring generator.
 *
 * Generates serpentine, zigzag, or spiral flexure spring patterns
 * cut into a rectangle for laser-cut compliant mechanisms.
 */
class FlexureSpringOverlay : public GeneratorOverlay {
	Q_OBJECT
public:
	explicit FlexureSpringOverlay(GeneratorOverlayHost *host,
								   QWidget *canvasContainer,
								   QWidget *parent = nullptr);

protected:
	QString generatorTitle() const override { return QStringLiteral("FLEXURE SPRING"); }
	QString settingsKeyBase() const override { return QStringLiteral("Generators/FlexureSpring/"); }
	QColor accentColor() const override { return QColor(100, 180, 160); }

	void buildForm(QFormLayout *form) override;
	void loadSettings(QSettings &s) override;
	void saveSettings(QSettings &s) override;
	QVector<QPainterPath> generatePreviewPaths() override;
	void commitToCanvas() override;

private:
	QPainterPath buildSpring() const;

	QDoubleSpinBox *widthSpin_ = nullptr;
	QDoubleSpinBox *heightSpin_ = nullptr;
	QSpinBox *turnCountSpin_ = nullptr;
	QDoubleSpinBox *slotWidthSpin_ = nullptr;
	QComboBox *patternCombo_ = nullptr;
	QDoubleSpinBox *endTabWidthSpin_ = nullptr;
};
