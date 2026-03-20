// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once
#include "generator_overlay.h"
class QDoubleSpinBox;
class QSpinBox;
class QComboBox;
class QCheckBox;

class LanternOverlay : public GeneratorOverlay {
	Q_OBJECT
public:
	explicit LanternOverlay(GeneratorOverlayHost *host, QWidget *canvasContainer, QWidget *parent = nullptr);
	QString generatorTitle() const override { return QStringLiteral("Lantern"); }
	QString settingsKeyBase() const override { return QStringLiteral("gen/lantern/"); }
protected:
	void buildForm(QFormLayout *form) override;
	void loadSettings(QSettings &s) override;
	void saveSettings(QSettings &s) override;
	QVector<QPainterPath> generatePreviewPaths() override;
	void commitToCanvas() override;
	QColor accentColor() const override { return QColor(240, 170, 50); }
	QString previewId() const override { return QStringLiteral("lantern"); }
private:
	QDoubleSpinBox *widthSpin_ = nullptr;
	QDoubleSpinBox *heightSpin_ = nullptr;
	QSpinBox *sidesSpin_ = nullptr;
	QComboBox *panelCombo_ = nullptr;
	QCheckBox *handleCheck_ = nullptr;
};
