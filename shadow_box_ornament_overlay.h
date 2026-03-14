// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include "generator_overlay.h"

class QDoubleSpinBox;
class QComboBox;

/**
 * @brief Canvas overlay for the shadow box ornament generator.
 *
 * Generates a multi-layer ornament where 2-4 layers create a depth
 * scene inside a circular frame.  Each layer is a disc with a scene
 * silhouette cut from the bottom portion.  Supported themes: Forest,
 * Winter Village, Nativity, and Snowscape.  Spacer rings and alignment
 * notch tabs are also generated.
 */
class ShadowBoxOrnamentOverlay : public GeneratorOverlay {
	Q_OBJECT
public:
	explicit ShadowBoxOrnamentOverlay(GeneratorOverlayHost *host,
									  QWidget *canvasContainer,
									  QWidget *parent = nullptr);

protected:
	QString generatorTitle() const override { return QStringLiteral("SHADOW BOX ORNAMENT"); }
	QString settingsKeyBase() const override { return QStringLiteral("Generators/ShadowBoxOrnament/"); }
	QColor accentColor() const override { return QColor(120, 80, 160); }
	QVector<QColor> previewColors() const override;

	void buildForm(QFormLayout *form) override;
	void loadSettings(QSettings &s) override;
	void saveSettings(QSettings &s) override;
	QVector<QPainterPath> generatePreviewPaths() override;
	void commitToCanvas() override;

private:
	QDoubleSpinBox *diameterSpin_ = nullptr;
	QDoubleSpinBox *borderWidthSpin_ = nullptr;
	QComboBox *layerCountCombo_ = nullptr;
	QComboBox *themeCombo_ = nullptr;
	QDoubleSpinBox *hangingHoleSpin_ = nullptr;
	QDoubleSpinBox *spacerThickSpin_ = nullptr;
};
