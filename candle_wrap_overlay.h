// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once
#include "generator_overlay.h"
class QDoubleSpinBox;
class QComboBox;

class CandleWrapOverlay : public GeneratorOverlay {
	Q_OBJECT
public:
	explicit CandleWrapOverlay(GeneratorOverlayHost *host, QWidget *canvasContainer, QWidget *parent = nullptr);
	QString generatorTitle() const override { return QStringLiteral("Candle Wrap"); }
	QString settingsKeyBase() const override { return QStringLiteral("gen/candlewrap/"); }
protected:
	void buildForm(QFormLayout *form) override;
	void loadSettings(QSettings &s) override;
	void saveSettings(QSettings &s) override;
	QVector<QPainterPath> generatePreviewPaths() override;
	void commitToCanvas() override;
	QColor accentColor() const override { return QColor(255, 220, 100); }
	QString previewId() const override { return QStringLiteral("candlewrap"); }
private:
	QDoubleSpinBox *diaSpin_ = nullptr;
	QDoubleSpinBox *heightSpin_ = nullptr;
	QComboBox *patternCombo_ = nullptr;
};
