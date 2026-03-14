// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include "generator_overlay.h"

class QDoubleSpinBox;
class QCheckBox;

/**
 * @brief Canvas overlay for the picture frame generator.
 *
 * Generates a flat-pack laser-cut picture frame with a front frame piece
 * (outer rectangle with photo opening cutout), a backing panel with a
 * stand slot, and an optional trapezoidal easel stand with insertion tab.
 */
class PictureFrameOverlay : public GeneratorOverlay {
	Q_OBJECT
public:
	explicit PictureFrameOverlay(GeneratorOverlayHost *host,
								  QWidget *canvasContainer,
								  QWidget *parent = nullptr);

protected:
	QString generatorTitle() const override { return QStringLiteral("PICTURE FRAME"); }
	QString settingsKeyBase() const override { return QStringLiteral("Generators/PictureFrame/"); }
	QColor accentColor() const override { return QColor(170, 120, 80); }
	QVector<QColor> previewColors() const override;

	void buildForm(QFormLayout *form) override;
	void loadSettings(QSettings &s) override;
	void saveSettings(QSettings &s) override;
	QVector<QPainterPath> generatePreviewPaths() override;
	void commitToCanvas() override;

private:
	QDoubleSpinBox *photoWidthSpin_ = nullptr;
	QDoubleSpinBox *photoHeightSpin_ = nullptr;
	QDoubleSpinBox *frameWidthSpin_ = nullptr;
	QDoubleSpinBox *thicknessSpin_ = nullptr;
	QCheckBox *standCheck_ = nullptr;
	QDoubleSpinBox *standAngleSpin_ = nullptr;
	QDoubleSpinBox *kerfSpin_ = nullptr;
};
