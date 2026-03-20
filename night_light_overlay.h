// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once
#include "generator_overlay.h"
class QDoubleSpinBox;
class QComboBox;
class QCheckBox;

class NightLightOverlay : public GeneratorOverlay {
	Q_OBJECT
public:
	explicit NightLightOverlay(GeneratorOverlayHost *host, QWidget *canvasContainer, QWidget *parent = nullptr);
	QString generatorTitle() const override { return QStringLiteral("Night Light"); }
	QString settingsKeyBase() const override { return QStringLiteral("gen/nightlight/"); }
protected:
	void buildForm(QFormLayout *form) override;
	void loadSettings(QSettings &s) override;
	void saveSettings(QSettings &s) override;
	QVector<QPainterPath> generatePreviewPaths() override;
	void commitToCanvas() override;
	QColor accentColor() const override { return QColor(120, 140, 220); }
	QString previewId() const override { return QStringLiteral("nightlight"); }
private:
	QDoubleSpinBox *widthSpin_ = nullptr;
	QDoubleSpinBox *heightSpin_ = nullptr;
	QComboBox *shapeCombo_ = nullptr;
	QComboBox *cutoutCombo_ = nullptr;
	QCheckBox *baseCheck_ = nullptr;
};
