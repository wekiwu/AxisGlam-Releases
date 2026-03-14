// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include "generator_overlay.h"

class QDoubleSpinBox;
class QComboBox;
class QCheckBox;

/**
 * @brief Canvas overlay for the clock face generator.
 *
 * Generates a laser-cuttable clock face with configurable diameter,
 * center bore, hour markers (lines/dots/roman/arabic), minute ticks,
 * optional outer border, and optional mounting hole.
 */
class ClockFaceOverlay : public GeneratorOverlay {
	Q_OBJECT
public:
	explicit ClockFaceOverlay(GeneratorOverlayHost *host,
							   QWidget *canvasContainer,
							   QWidget *parent = nullptr);

protected:
	QString generatorTitle() const override { return QStringLiteral("CLOCK FACE"); }
	QString settingsKeyBase() const override { return QStringLiteral("Generators/ClockFace/"); }
	QColor accentColor() const override { return QColor(180, 160, 100); }

	void buildForm(QFormLayout *form) override;
	void loadSettings(QSettings &s) override;
	void saveSettings(QSettings &s) override;
	QVector<QPainterPath> generatePreviewPaths() override;
	void commitToCanvas() override;

private:
	QDoubleSpinBox *diameterSpin_ = nullptr;
	QDoubleSpinBox *centerBoreSpin_ = nullptr;
	QComboBox *hourMarkerCombo_ = nullptr;
	QCheckBox *minuteTickCheck_ = nullptr;
	QCheckBox *outerBorderCheck_ = nullptr;
	QCheckBox *mountingHoleCheck_ = nullptr;
	QDoubleSpinBox *mountingHoleDiaSpin_ = nullptr;
};
