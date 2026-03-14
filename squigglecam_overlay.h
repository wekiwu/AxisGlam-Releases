// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include "generator_overlay.h"

class QDoubleSpinBox;
class QSpinBox;
class QComboBox;
class QCheckBox;
class QLabel;
class QPushButton;

/**
 * @brief Canvas overlay for the SquiggleCam image-to-squiggle generator.
 *
 * Converts a raster image into a continuous zigzag/sine path where the
 * amplitude at each point is modulated by pixel brightness — darker pixels
 * produce wider oscillations, lighter pixels produce flatter lines. The
 * result is a single-stroke vector representation of the photo suitable
 * for laser engraving or pen plotting.
 */
class SquiggleCamOverlay : public GeneratorOverlay {
	Q_OBJECT
public:
	explicit SquiggleCamOverlay(GeneratorOverlayHost *host,
								QWidget *canvasContainer,
								QWidget *parent = nullptr);

protected:
	QString generatorTitle() const override { return QStringLiteral("SQUIGGLECAM"); }
	QString settingsKeyBase() const override { return QStringLiteral("Generators/SquiggleCam/"); }
	QColor accentColor() const override { return QColor(200, 80, 120); }

	void buildForm(QFormLayout *form) override;
	void loadSettings(QSettings &s) override;
	void saveSettings(QSettings &s) override;
	QVector<QPainterPath> generatePreviewPaths() override;
	void commitToCanvas() override;

private:
	void pickImage();
	QPainterPath buildSquigglePath() const;

	QImage sourceImage_;
	QString imagePath_;

	QPushButton *pickImageBtn_ = nullptr;
	QLabel *imageInfoLabel_ = nullptr;
	QDoubleSpinBox *outputWidthSpin_ = nullptr;
	QDoubleSpinBox *outputHeightSpin_ = nullptr;
	QDoubleSpinBox *lineSpacingSpin_ = nullptr;
	QDoubleSpinBox *amplitudeSpin_ = nullptr;
	QDoubleSpinBox *frequencySpin_ = nullptr;
	QComboBox *directionCombo_ = nullptr;
	QCheckBox *invertCheck_ = nullptr;
	QDoubleSpinBox *minAmplitudeSpin_ = nullptr;
	QDoubleSpinBox *brightnessSpin_ = nullptr;
	QDoubleSpinBox *contrastSpin_ = nullptr;
};
