// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include "generator_overlay.h"

class QDoubleSpinBox;
class QSpinBox;
class QComboBox;

/**
 * @brief Canvas overlay for the cam profile generator.
 *
 * Generates disc, eccentric, heart, and pear cam profiles with
 * configurable motion profiles (linear, harmonic, cycloidal),
 * base radius, lift, bore, dwell angle, and resolution.
 */
class CamProfileOverlay : public GeneratorOverlay {
	Q_OBJECT
public:
	explicit CamProfileOverlay(GeneratorOverlayHost *host,
							   QWidget *canvasContainer,
							   QWidget *parent = nullptr);

protected:
	QString generatorTitle() const override { return QStringLiteral("CAM PROFILE"); }
	QString settingsKeyBase() const override { return QStringLiteral("Generators/CamProfile/"); }
	QColor accentColor() const override { return QColor(160, 100, 100); }

	void buildForm(QFormLayout *form) override;
	void loadSettings(QSettings &s) override;
	void saveSettings(QSettings &s) override;
	QVector<QPainterPath> generatePreviewPaths() override;
	void commitToCanvas() override;

private:
	QPainterPath buildCamPath() const;

	QDoubleSpinBox *baseRadiusSpin_ = nullptr;
	QDoubleSpinBox *maxLiftSpin_ = nullptr;
	QComboBox *camTypeCombo_ = nullptr;
	QComboBox *motionProfileCombo_ = nullptr;
	QDoubleSpinBox *boreDiameterSpin_ = nullptr;
	QDoubleSpinBox *dwellAngleSpin_ = nullptr;
	QSpinBox *resolutionSpin_ = nullptr;
};
