// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include "generator_overlay.h"

class QDoubleSpinBox;
class QSpinBox;
class QComboBox;
class QCheckBox;

/**
 * @brief Canvas overlay for the finger-joint box generator.
 *
 * Replaces the former modal QDialog in MainWindow::generateBox().
 */
class BoxGeneratorOverlay : public GeneratorOverlay {
	Q_OBJECT
public:
	explicit BoxGeneratorOverlay(GeneratorOverlayHost *host,
								 QWidget *canvasContainer,
								 QWidget *parent = nullptr);

protected:
	QString generatorTitle() const override { return QStringLiteral("BOX GENERATOR"); }
	QString settingsKeyBase() const override { return QStringLiteral("Generators/Box/"); }
	int overlayWidth() const override { return 280; }
	QColor accentColor() const override { return QColor(255, 220, 0); }

	void buildForm(QFormLayout *form) override;
	void loadSettings(QSettings &s) override;
	void saveSettings(QSettings &s) override;
	QVector<QPainterPath> generatePreviewPaths() override;
	void commitToCanvas() override;

private:
	QDoubleSpinBox *widthSpin_ = nullptr;
	QDoubleSpinBox *heightSpin_ = nullptr;
	QDoubleSpinBox *depthSpin_ = nullptr;
	QDoubleSpinBox *thicknessSpin_ = nullptr;
	QDoubleSpinBox *fingerSizeSpin_ = nullptr;
	QDoubleSpinBox *kerfSpin_ = nullptr;
	QComboBox *jointModeCombo_ = nullptr;
	QCheckBox *includeTopBottomCheck_ = nullptr;
	QSpinBox *layersSpin_ = nullptr;
};
