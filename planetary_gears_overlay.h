// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include "generator_overlay.h"

class QDoubleSpinBox;
class QSpinBox;
class QLabel;

/**
 * @brief Canvas overlay for the planetary gear set generator.
 *
 * Generates sun gear, planet gears (positioned in circular array),
 * and an internal ring gear with involute tooth profiles.
 * Shows live preview with computed ring teeth, orbit radius, and
 * warnings for planet overlap or phase mismatch.
 */
class PlanetaryGearsOverlay : public GeneratorOverlay {
	Q_OBJECT
public:
	explicit PlanetaryGearsOverlay(GeneratorOverlayHost *host,
								   QWidget *canvasContainer,
								   QWidget *parent = nullptr);

protected:
	QString generatorTitle() const override { return QStringLiteral("PLANETARY GEARS"); }
	QString settingsKeyBase() const override { return QStringLiteral("Generators/PlanetaryGears/"); }
	int overlayWidth() const override { return 310; }
	QColor accentColor() const override { return QColor(255, 220, 0); }

	void buildForm(QFormLayout *form) override;
	void loadSettings(QSettings &s) override;
	void saveSettings(QSettings &s) override;
	QVector<QPainterPath> generatePreviewPaths() override;
	void commitToCanvas() override;

private:
	double computeModuleMm() const;
	void updateInfoLabel();

	QSpinBox *sunTeethSpin_ = nullptr;
	QSpinBox *planetTeethSpin_ = nullptr;
	QSpinBox *planetCountSpin_ = nullptr;
	QDoubleSpinBox *moduleOrDpSpin_ = nullptr;
	QDoubleSpinBox *pressureSpin_ = nullptr;
	QDoubleSpinBox *sunBoreSpin_ = nullptr;
	QDoubleSpinBox *planetBoreSpin_ = nullptr;
	QDoubleSpinBox *rimSpin_ = nullptr;
	QDoubleSpinBox *backlashSpin_ = nullptr;
	QDoubleSpinBox *clearanceSpin_ = nullptr;
	QDoubleSpinBox *kerfSpin_ = nullptr;
	QSpinBox *layersSpin_ = nullptr;
	QLabel *infoLabel_ = nullptr;
};
