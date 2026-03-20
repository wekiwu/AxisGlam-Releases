// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once
#include "generator_overlay.h"
class QDoubleSpinBox;
class QSpinBox;
class QComboBox;

class CollarNecklaceOverlay : public GeneratorOverlay {
	Q_OBJECT
public:
	explicit CollarNecklaceOverlay(GeneratorOverlayHost *host, QWidget *canvasContainer, QWidget *parent = nullptr);
protected:
	QString generatorTitle() const override { return QStringLiteral("COLLAR NECKLACE"); }
	QString settingsKeyBase() const override { return QStringLiteral("Generators/CollarNecklace/"); }
	int overlayWidth() const override { return 300; }
	QColor accentColor() const override { return QColor(210, 170, 130); }
	void buildForm(QFormLayout *form) override;
	void loadSettings(QSettings &s) override;
	void saveSettings(QSettings &s) override;
	QVector<QPainterPath> generatePreviewPaths() override;
	void commitToCanvas() override;
private:
	QDoubleSpinBox *arcWidthSpin_ = nullptr;
	QDoubleSpinBox *dropSpin_ = nullptr;
	QSpinBox *panelCountSpin_ = nullptr;
	QComboBox *styleCombo_ = nullptr;
	QDoubleSpinBox *linkDiaSpin_ = nullptr;
};
