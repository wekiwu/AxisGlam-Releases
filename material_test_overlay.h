// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include "generator_overlay.h"

class QDoubleSpinBox;
class QSpinBox;
class QComboBox;
class QCheckBox;

class MaterialTestOverlay : public GeneratorOverlay {
	Q_OBJECT
public:
	explicit MaterialTestOverlay(GeneratorOverlayHost *host,
								  QWidget *canvasContainer,
								  QWidget *parent = nullptr);

protected:
	QString generatorTitle() const override { return QStringLiteral("MATERIAL TEST GRID"); }
	QString settingsKeyBase() const override { return QStringLiteral("Generators/MaterialTest/"); }
	int overlayWidth() const override { return 300; }
	QColor accentColor() const override { return QColor(255, 140, 60); }

	void buildForm(QFormLayout *form) override;
	void loadSettings(QSettings &s) override;
	void saveSettings(QSettings &s) override;
	QVector<QPainterPath> generatePreviewPaths() override;
	void commitToCanvas() override;

private:
	QDoubleSpinBox *powerMinSpin_ = nullptr;
	QDoubleSpinBox *powerMaxSpin_ = nullptr;
	QDoubleSpinBox *speedMinSpin_ = nullptr;
	QDoubleSpinBox *speedMaxSpin_ = nullptr;
	QSpinBox *colsSpin_ = nullptr;
	QSpinBox *rowsSpin_ = nullptr;
	QDoubleSpinBox *cellSizeSpin_ = nullptr;
	QComboBox *shapeCombo_ = nullptr;
	QCheckBox *labelCheck_ = nullptr;
};
