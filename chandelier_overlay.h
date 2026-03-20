// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once
#include "generator_overlay.h"
class QDoubleSpinBox;
class QSpinBox;
class QComboBox;

class ChandelierOverlay : public GeneratorOverlay {
	Q_OBJECT
public:
	explicit ChandelierOverlay(GeneratorOverlayHost *host, QWidget *canvasContainer, QWidget *parent = nullptr);
	QString generatorTitle() const override { return QStringLiteral("Chandelier"); }
	QString settingsKeyBase() const override { return QStringLiteral("gen/chandelier/"); }
protected:
	void buildForm(QFormLayout *form) override;
	void loadSettings(QSettings &s) override;
	void saveSettings(QSettings &s) override;
	QVector<QPainterPath> generatePreviewPaths() override;
	void commitToCanvas() override;
	QColor accentColor() const override { return QColor(220, 200, 120); }
	QString previewId() const override { return QStringLiteral("chandelier"); }
private:
	QDoubleSpinBox *diaSpin_ = nullptr;
	QSpinBox *armsSpin_ = nullptr;
	QSpinBox *tiersSpin_ = nullptr;
	QComboBox *styleCombo_ = nullptr;
};
