// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once
#include "generator_overlay.h"
class QDoubleSpinBox;
class QSpinBox;
class QComboBox;

class LampshadeOverlay : public GeneratorOverlay {
	Q_OBJECT
public:
	explicit LampshadeOverlay(GeneratorOverlayHost *host, QWidget *canvasContainer, QWidget *parent = nullptr);
	QString generatorTitle() const override { return QStringLiteral("Lampshade"); }
	QString settingsKeyBase() const override { return QStringLiteral("gen/lampshade/"); }
protected:
	void buildForm(QFormLayout *form) override;
	void loadSettings(QSettings &s) override;
	void saveSettings(QSettings &s) override;
	QVector<QPainterPath> generatePreviewPaths() override;
	void commitToCanvas() override;
	QColor accentColor() const override { return QColor(255, 200, 60); }
	QString previewId() const override { return QStringLiteral("lampshade"); }
private:
	QDoubleSpinBox *topDiaSpin_ = nullptr;
	QDoubleSpinBox *botDiaSpin_ = nullptr;
	QDoubleSpinBox *heightSpin_ = nullptr;
	QSpinBox *panelCountSpin_ = nullptr;
	QComboBox *patternCombo_ = nullptr;
};
