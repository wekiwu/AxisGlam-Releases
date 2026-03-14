// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include "generator_overlay.h"

class QDoubleSpinBox;
class QSpinBox;
class QComboBox;

/**
 * @brief Canvas overlay for the pulley/wheel generator.
 *
 * Generates a flat pulley wheel with a V-groove or flat profile,
 * built from stacked laser-cut discs with configurable bore shape,
 * spoke cutouts, and alignment notches.
 */
class PulleyOverlay : public GeneratorOverlay {
	Q_OBJECT
public:
	explicit PulleyOverlay(GeneratorOverlayHost *host,
						   QWidget *canvasContainer,
						   QWidget *parent = nullptr);

protected:
	QString generatorTitle() const override { return QStringLiteral("PULLEY"); }
	QString settingsKeyBase() const override { return QStringLiteral("Generators/Pulley/"); }
	QColor accentColor() const override { return QColor(140, 140, 180); }

	void buildForm(QFormLayout *form) override;
	void loadSettings(QSettings &s) override;
	void saveSettings(QSettings &s) override;
	QVector<QPainterPath> generatePreviewPaths() override;
	void commitToCanvas() override;

private:
	QPainterPath buildAllPieces() const;

	QDoubleSpinBox *outerDiaSpin_ = nullptr;
	QDoubleSpinBox *grooveDiaSpin_ = nullptr;
	QDoubleSpinBox *boreDiaSpin_ = nullptr;
	QDoubleSpinBox *thicknessSpin_ = nullptr;
	QSpinBox *flangeLayersSpin_ = nullptr;
	QSpinBox *grooveLayersSpin_ = nullptr;
	QComboBox *boreShapeCombo_ = nullptr;
	QSpinBox *spokeCountSpin_ = nullptr;
};
