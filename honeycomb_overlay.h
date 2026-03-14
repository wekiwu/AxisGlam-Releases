// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include "generator_overlay.h"

class QDoubleSpinBox;
class QComboBox;

/**
 * @brief Canvas overlay for the honeycomb grid generator.
 *
 * Generates a pointy-top hexagonal grid with configurable cell size,
 * wall thickness, and optional rectangular or circular border clipping.
 */
class HoneycombOverlay : public GeneratorOverlay {
	Q_OBJECT
public:
	explicit HoneycombOverlay(GeneratorOverlayHost *host,
							   QWidget *canvasContainer,
							   QWidget *parent = nullptr);

protected:
	QString generatorTitle() const override { return QStringLiteral("HONEYCOMB GRID"); }
	QString settingsKeyBase() const override { return QStringLiteral("Generators/Honeycomb/"); }
	int overlayWidth() const override { return 280; }
	QColor accentColor() const override { return QColor(255, 180, 40); }

	void buildForm(QFormLayout *form) override;
	void loadSettings(QSettings &s) override;
	void saveSettings(QSettings &s) override;
	QVector<QPainterPath> generatePreviewPaths() override;
	void commitToCanvas() override;

private:
	QDoubleSpinBox *widthSpin_ = nullptr;
	QDoubleSpinBox *heightSpin_ = nullptr;
	QDoubleSpinBox *cellSizeSpin_ = nullptr;
	QDoubleSpinBox *wallThickSpin_ = nullptr;
	QComboBox *borderShapeCombo_ = nullptr;
};
