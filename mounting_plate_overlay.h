// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include "generator_overlay.h"

class QDoubleSpinBox;
class QSpinBox;
class QComboBox;
class QCheckBox;

class MountingPlateOverlay : public GeneratorOverlay {
	Q_OBJECT
public:
	explicit MountingPlateOverlay(GeneratorOverlayHost *host,
								  QWidget *canvasContainer,
								  QWidget *parent = nullptr);

protected:
	QString generatorTitle() const override { return QStringLiteral("MOUNTING PLATE"); }
	QString settingsKeyBase() const override { return QStringLiteral("Generators/MountingPlate/"); }
	int overlayWidth() const override { return 300; }
	QColor accentColor() const override { return QColor(220, 170, 100); }

	void buildForm(QFormLayout *form) override;
	void loadSettings(QSettings &s) override;
	void saveSettings(QSettings &s) override;
	QVector<QPainterPath> generatePreviewPaths() override;
	void commitToCanvas() override;

private:
	QComboBox *shapeCombo_ = nullptr;
	QDoubleSpinBox *widthSpin_ = nullptr;
	QDoubleSpinBox *heightSpin_ = nullptr;
	QDoubleSpinBox *boreSpin_ = nullptr;
	QDoubleSpinBox *boltDSpin_ = nullptr;
	QSpinBox *boltCountSpin_ = nullptr;
	QDoubleSpinBox *pcdSpin_ = nullptr;
	QDoubleSpinBox *cornerSpin_ = nullptr;
	QCheckBox *slotCheck_ = nullptr;
};
