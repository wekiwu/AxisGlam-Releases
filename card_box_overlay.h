// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once
#include "generator_overlay.h"
class QDoubleSpinBox;
class QComboBox;

class CardBoxOverlay : public GeneratorOverlay {
	Q_OBJECT
public:
	explicit CardBoxOverlay(GeneratorOverlayHost *host, QWidget *canvasContainer, QWidget *parent = nullptr);
	QString generatorTitle() const override { return QStringLiteral("Card Box"); }
	QString settingsKeyBase() const override { return QStringLiteral("gen/cardbox/"); }
protected:
	void buildForm(QFormLayout *form) override;
	void loadSettings(QSettings &s) override;
	void saveSettings(QSettings &s) override;
	QVector<QPainterPath> generatePreviewPaths() override;
	void commitToCanvas() override;
	QColor accentColor() const override { return QColor(60, 130, 180); }
	QString previewId() const override { return QStringLiteral("cardbox"); }
private:
	QComboBox *cardSizeCombo_ = nullptr;
	QDoubleSpinBox *wallHeightSpin_ = nullptr;
	QDoubleSpinBox *thicknessSpin_ = nullptr;
	QComboBox *lidCombo_ = nullptr;
};
