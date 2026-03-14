// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include "generator_overlay.h"

class QDoubleSpinBox;
class QSpinBox;
class QComboBox;

/**
 * @brief Canvas overlay for the spirograph generator.
 *
 * Generates hypotrochoid and epitrochoid curves based on
 * parametric equations with configurable radii and pen distance.
 */
class SpirographOverlay : public GeneratorOverlay {
	Q_OBJECT
public:
	explicit SpirographOverlay(GeneratorOverlayHost *host,
							   QWidget *canvasContainer,
							   QWidget *parent = nullptr);

protected:
	QString generatorTitle() const override { return QStringLiteral("SPIROGRAPH"); }
	QString settingsKeyBase() const override { return QStringLiteral("Generators/Spirograph/"); }
	int overlayWidth() const override { return 300; }
	QColor accentColor() const override { return QColor(180, 80, 220); }

	void buildForm(QFormLayout *form) override;
	void loadSettings(QSettings &s) override;
	void saveSettings(QSettings &s) override;
	QVector<QPainterPath> generatePreviewPaths() override;
	void commitToCanvas() override;

private:
	QDoubleSpinBox *outerRadiusSpin_ = nullptr;
	QDoubleSpinBox *innerRadiusSpin_ = nullptr;
	QDoubleSpinBox *penDistSpin_ = nullptr;
	QComboBox *curveTypeCombo_ = nullptr;
	QSpinBox *resolutionSpin_ = nullptr;
	QSpinBox *lineCountSpin_ = nullptr;
	QDoubleSpinBox *lineOffsetSpin_ = nullptr;
};
