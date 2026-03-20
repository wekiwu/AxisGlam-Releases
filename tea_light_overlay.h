// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once
#include "generator_overlay.h"
class QDoubleSpinBox;
class QSpinBox;
class QComboBox;

class TeaLightOverlay : public GeneratorOverlay {
	Q_OBJECT
public:
	explicit TeaLightOverlay(GeneratorOverlayHost *host, QWidget *canvasContainer, QWidget *parent = nullptr);
	QString generatorTitle() const override { return QStringLiteral("Tea Light Holder"); }
	QString settingsKeyBase() const override { return QStringLiteral("gen/tealight/"); }
protected:
	void buildForm(QFormLayout *form) override;
	void loadSettings(QSettings &s) override;
	void saveSettings(QSettings &s) override;
	QVector<QPainterPath> generatePreviewPaths() override;
	void commitToCanvas() override;
	QColor accentColor() const override { return QColor(255, 180, 50); }
	QString previewId() const override { return QStringLiteral("tealight"); }
private:
	QDoubleSpinBox *diaSpin_ = nullptr;
	QDoubleSpinBox *heightSpin_ = nullptr;
	QSpinBox *sidesSpin_ = nullptr;
	QComboBox *wallPatternCombo_ = nullptr;
	QComboBox *baseCombo_ = nullptr;
};
