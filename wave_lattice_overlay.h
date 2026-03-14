// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include "generator_overlay.h"

class QDoubleSpinBox;
class QSpinBox;
class QComboBox;
class QCheckBox;

/**
 * @brief Canvas overlay for the wave / lattice generator.
 *
 * Generates horizontal (and optionally cross-hatched) wave patterns
 * using sine, triangle, sawtooth, or square waveforms.
 */
class WaveLatticeOverlay : public GeneratorOverlay {
	Q_OBJECT
public:
	explicit WaveLatticeOverlay(GeneratorOverlayHost *host,
								QWidget *canvasContainer,
								QWidget *parent = nullptr);

protected:
	QString generatorTitle() const override { return QStringLiteral("WAVE / LATTICE"); }
	QString settingsKeyBase() const override { return QStringLiteral("Generators/WaveLattice/"); }
	int overlayWidth() const override { return 300; }
	QColor accentColor() const override { return QColor(80, 180, 220); }

	void buildForm(QFormLayout *form) override;
	void loadSettings(QSettings &s) override;
	void saveSettings(QSettings &s) override;
	QVector<QPainterPath> generatePreviewPaths() override;
	void commitToCanvas() override;

private:
	QDoubleSpinBox *widthSpin_ = nullptr;
	QDoubleSpinBox *heightSpin_ = nullptr;
	QDoubleSpinBox *amplitudeSpin_ = nullptr;
	QDoubleSpinBox *frequencySpin_ = nullptr;
	QComboBox *waveTypeCombo_ = nullptr;
	QSpinBox *rowCountSpin_ = nullptr;
	QCheckBox *crossHatchCheck_ = nullptr;
};
