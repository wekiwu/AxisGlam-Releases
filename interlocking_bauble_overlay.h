// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include "generator_overlay.h"

class QDoubleSpinBox;
class QComboBox;
class QCheckBox;
class QSpinBox;

/**
 * @brief Canvas overlay for the interlocking bauble ornament generator.
 *
 * Generates 3-6 identical disc profiles with crossing slots that
 * assemble into a 3D sphere ornament. Supports decorative fill
 * patterns and an optional hanging loop tab.
 */
class InterlockingBaubleOverlay : public GeneratorOverlay {
	Q_OBJECT
public:
	explicit InterlockingBaubleOverlay(GeneratorOverlayHost *host,
									   QWidget *canvasContainer,
									   QWidget *parent = nullptr);

protected:
	QString generatorTitle() const override { return QStringLiteral("INTERLOCKING BAUBLE"); }
	QString settingsKeyBase() const override { return QStringLiteral("Generators/InterlockingBauble/"); }
	QColor accentColor() const override { return QColor(180, 60, 60); }

	void buildForm(QFormLayout *form) override;
	void loadSettings(QSettings &s) override;
	void saveSettings(QSettings &s) override;
	QVector<QPainterPath> generatePreviewPaths() override;
	void commitToCanvas() override;

private:
	QDoubleSpinBox *diameterSpin_ = nullptr;
	QComboBox *slicesCombo_ = nullptr;
	QDoubleSpinBox *thicknessSpin_ = nullptr;
	QComboBox *fillCombo_ = nullptr;
	QSpinBox *fillDensitySpin_ = nullptr;
	QCheckBox *hangingLoopCheck_ = nullptr;
	QDoubleSpinBox *loopHoleSpin_ = nullptr;
};
