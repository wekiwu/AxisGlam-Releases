// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once
#include "generator_overlay.h"
class QDoubleSpinBox;
class QSpinBox;
class QComboBox;

class TiaraOverlay : public GeneratorOverlay {
	Q_OBJECT
public:
	explicit TiaraOverlay(GeneratorOverlayHost *host, QWidget *canvasContainer, QWidget *parent = nullptr);
protected:
	QString generatorTitle() const override { return QStringLiteral("TIARA / CROWN"); }
	QString settingsKeyBase() const override { return QStringLiteral("Generators/Tiara/"); }
	int overlayWidth() const override { return 300; }
	QColor accentColor() const override { return QColor(255, 200, 50); }
	void buildForm(QFormLayout *form) override;
	void loadSettings(QSettings &s) override;
	void saveSettings(QSettings &s) override;
	QVector<QPainterPath> generatePreviewPaths() override;
	void commitToCanvas() override;
private:
	QDoubleSpinBox *widthSpin_ = nullptr;
	QDoubleSpinBox *heightSpin_ = nullptr;
	QSpinBox *peaksSpin_ = nullptr;
	QComboBox *peakStyleCombo_ = nullptr;
	QDoubleSpinBox *bandHeightSpin_ = nullptr;
};
