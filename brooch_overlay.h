// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once
#include "generator_overlay.h"
class QDoubleSpinBox;
class QComboBox;
class QSpinBox;

class BroochOverlay : public GeneratorOverlay {
	Q_OBJECT
public:
	explicit BroochOverlay(GeneratorOverlayHost *host, QWidget *canvasContainer, QWidget *parent = nullptr);
protected:
	QString generatorTitle() const override { return QStringLiteral("BROOCH"); }
	QString settingsKeyBase() const override { return QStringLiteral("Generators/Brooch/"); }
	int overlayWidth() const override { return 300; }
	QColor accentColor() const override { return QColor(200, 100, 160); }
	void buildForm(QFormLayout *form) override;
	void loadSettings(QSettings &s) override;
	void saveSettings(QSettings &s) override;
	QVector<QPainterPath> generatePreviewPaths() override;
	void commitToCanvas() override;
private:
	QComboBox *shapeCombo_ = nullptr;
	QDoubleSpinBox *sizeSpin_ = nullptr;
	QDoubleSpinBox *borderSpin_ = nullptr;
	QComboBox *filigreeCombo_ = nullptr;
	QSpinBox *layersSpin_ = nullptr;
};
