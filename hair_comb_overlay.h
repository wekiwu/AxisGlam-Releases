// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once
#include "generator_overlay.h"
class QDoubleSpinBox;
class QSpinBox;
class QComboBox;

class HairCombOverlay : public GeneratorOverlay {
	Q_OBJECT
public:
	explicit HairCombOverlay(GeneratorOverlayHost *host, QWidget *canvasContainer, QWidget *parent = nullptr);
protected:
	QString generatorTitle() const override { return QStringLiteral("HAIR COMB"); }
	QString settingsKeyBase() const override { return QStringLiteral("Generators/HairComb/"); }
	int overlayWidth() const override { return 300; }
	QColor accentColor() const override { return QColor(180, 120, 200); }
	void buildForm(QFormLayout *form) override;
	void loadSettings(QSettings &s) override;
	void saveSettings(QSettings &s) override;
	QVector<QPainterPath> generatePreviewPaths() override;
	void commitToCanvas() override;
private:
	QDoubleSpinBox *totalWidthSpin_ = nullptr;
	QDoubleSpinBox *decoHeightSpin_ = nullptr;
	QSpinBox *teethCountSpin_ = nullptr;
	QDoubleSpinBox *teethLengthSpin_ = nullptr;
	QComboBox *decoStyleCombo_ = nullptr;
};
