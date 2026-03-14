// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include "generator_overlay.h"

class QDoubleSpinBox;
class QComboBox;
class QCheckBox;

/**
 * @brief Canvas overlay for the ruler / scale generator.
 *
 * Creates a laser-cuttable ruler with configurable length, width,
 * tick marks (mm / inches / both), optional mounting holes, and
 * optional number labels.
 */
class RulerScaleOverlay : public GeneratorOverlay {
	Q_OBJECT
public:
	explicit RulerScaleOverlay(GeneratorOverlayHost *host,
							   QWidget *canvasContainer,
							   QWidget *parent = nullptr);

protected:
	QString generatorTitle() const override { return QStringLiteral("RULER / SCALE"); }
	QString settingsKeyBase() const override { return QStringLiteral("Generators/RulerScale/"); }
	int overlayWidth() const override { return 300; }
	QColor accentColor() const override { return QColor(60, 120, 200); }

	void buildForm(QFormLayout *form) override;
	void loadSettings(QSettings &s) override;
	void saveSettings(QSettings &s) override;
	QVector<QPainterPath> generatePreviewPaths() override;
	void commitToCanvas() override;

private:
	QDoubleSpinBox *lengthSpin_ = nullptr;
	QDoubleSpinBox *widthSpin_ = nullptr;
	QDoubleSpinBox *holeDiaSpin_ = nullptr;
	QComboBox *unitsCombo_ = nullptr;
	QComboBox *tickStyleCombo_ = nullptr;
	QCheckBox *mountingHoleCheck_ = nullptr;
	QCheckBox *showNumbersCheck_ = nullptr;
};
