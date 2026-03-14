// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include "generator_overlay.h"

class QDoubleSpinBox;
class QSpinBox;
class QComboBox;
class QCheckBox;
class QLineEdit;

/**
 * @brief Canvas overlay for the wreath ornament generator.
 *
 * Generates a laser-cuttable circular wreath ornament with configurable
 * diameter, ring width, decorative elements (holly leaves, pine branches,
 * bells, candy canes), optional bow, center text, and hanging hole.
 */
class WreathOverlay : public GeneratorOverlay {
	Q_OBJECT
public:
	explicit WreathOverlay(GeneratorOverlayHost *host,
						   QWidget *canvasContainer,
						   QWidget *parent = nullptr);

protected:
	QString generatorTitle() const override { return QStringLiteral("WREATH ORNAMENT"); }
	QString settingsKeyBase() const override { return QStringLiteral("Generators/Wreath/"); }
	QColor accentColor() const override { return QColor(60, 140, 60); }

	void buildForm(QFormLayout *form) override;
	void loadSettings(QSettings &s) override;
	void saveSettings(QSettings &s) override;
	QVector<QPainterPath> generatePreviewPaths() override;
	void commitToCanvas() override;

private:
	QDoubleSpinBox *outerDiameterSpin_ = nullptr;
	QDoubleSpinBox *ringWidthSpin_ = nullptr;
	QComboBox *decorationCombo_ = nullptr;
	QSpinBox *decorationCountSpin_ = nullptr;
	QCheckBox *bowCheck_ = nullptr;
	QLineEdit *centerTextEdit_ = nullptr;
	QDoubleSpinBox *hangingHoleDiaSpin_ = nullptr;
};
