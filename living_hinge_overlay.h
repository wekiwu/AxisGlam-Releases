// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include "generator_overlay.h"

class QDoubleSpinBox;
class QComboBox;

class LivingHingeOverlay : public GeneratorOverlay {
	Q_OBJECT
public:
	explicit LivingHingeOverlay(GeneratorOverlayHost *host,
								QWidget *canvasContainer,
								QWidget *parent = nullptr);

protected:
	QString generatorTitle() const override { return QStringLiteral("LIVING HINGE"); }
	QString settingsKeyBase() const override { return QStringLiteral("Generators/LivingHinge/"); }
	int overlayWidth() const override { return 280; }
	QColor accentColor() const override { return QColor(120, 200, 100); }

	void buildForm(QFormLayout *form) override;
	void loadSettings(QSettings &s) override;
	void saveSettings(QSettings &s) override;
	QVector<QPainterPath> generatePreviewPaths() override;
	void commitToCanvas() override;

private:
	QComboBox *patternCombo_ = nullptr;
	QDoubleSpinBox *widthSpin_ = nullptr;
	QDoubleSpinBox *heightSpin_ = nullptr;
	QDoubleSpinBox *cellWSpin_ = nullptr;
	QDoubleSpinBox *cellHSpin_ = nullptr;
	QDoubleSpinBox *cutLenSpin_ = nullptr;
	QDoubleSpinBox *cutGapSpin_ = nullptr;
};
