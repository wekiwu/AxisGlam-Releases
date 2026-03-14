// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include "generator_overlay.h"

class QDoubleSpinBox;
class QComboBox;
class QCheckBox;

/**
 * @brief Canvas overlay for the coaster generator.
 *
 * Generates coaster outlines with optional border patterns and cork holes.
 */
class CoasterOverlay : public GeneratorOverlay {
	Q_OBJECT
public:
	explicit CoasterOverlay(GeneratorOverlayHost *host,
							 QWidget *canvasContainer,
							 QWidget *parent = nullptr);

protected:
	QString generatorTitle() const override { return QStringLiteral("COASTER"); }
	QString settingsKeyBase() const override { return QStringLiteral("Generators/Coaster/"); }
	int overlayWidth() const override { return 300; }
	QColor accentColor() const override { return QColor(220, 100, 120); }

	void buildForm(QFormLayout *form) override;
	void loadSettings(QSettings &s) override;
	void saveSettings(QSettings &s) override;
	QVector<QPainterPath> generatePreviewPaths() override;
	void commitToCanvas() override;

private:
	QDoubleSpinBox *diameterSpin_ = nullptr;
	QDoubleSpinBox *borderWidthSpin_ = nullptr;
	QDoubleSpinBox *corkHoleDiaSpin_ = nullptr;
	QComboBox *shapeCombo_ = nullptr;
	QComboBox *patternCombo_ = nullptr;
	QCheckBox *corkHoleCheck_ = nullptr;
};
