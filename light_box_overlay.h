// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once
#include "generator_overlay.h"
class QDoubleSpinBox;
class QSpinBox;
class QComboBox;

class LightBoxOverlay : public GeneratorOverlay {
	Q_OBJECT
public:
	explicit LightBoxOverlay(GeneratorOverlayHost *host, QWidget *canvasContainer, QWidget *parent = nullptr);
	QString generatorTitle() const override { return QStringLiteral("Light Box"); }
	QString settingsKeyBase() const override { return QStringLiteral("gen/lightbox/"); }
protected:
	void buildForm(QFormLayout *form) override;
	void loadSettings(QSettings &s) override;
	void saveSettings(QSettings &s) override;
	QVector<QPainterPath> generatePreviewPaths() override;
	void commitToCanvas() override;
	QColor accentColor() const override { return QColor(200, 220, 255); }
	QString previewId() const override { return QStringLiteral("lightbox"); }
private:
	QDoubleSpinBox *widthSpin_ = nullptr;
	QDoubleSpinBox *heightSpin_ = nullptr;
	QDoubleSpinBox *depthSpin_ = nullptr;
	QSpinBox *layerCountSpin_ = nullptr;
	QComboBox *sceneCombo_ = nullptr;
};
