// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once
#include "generator_overlay.h"
class QDoubleSpinBox;
class QSpinBox;
class QComboBox;

class CharmSetOverlay : public GeneratorOverlay {
	Q_OBJECT
public:
	explicit CharmSetOverlay(GeneratorOverlayHost *host, QWidget *canvasContainer, QWidget *parent = nullptr);
protected:
	QString generatorTitle() const override { return QStringLiteral("CHARM SET"); }
	QString settingsKeyBase() const override { return QStringLiteral("Generators/CharmSet/"); }
	int overlayWidth() const override { return 300; }
	QColor accentColor() const override { return QColor(230, 180, 100); }
	void buildForm(QFormLayout *form) override;
	void loadSettings(QSettings &s) override;
	void saveSettings(QSettings &s) override;
	QVector<QPainterPath> generatePreviewPaths() override;
	void commitToCanvas() override;
private:
	QComboBox *themeCombo_ = nullptr;
	QDoubleSpinBox *charmSizeSpin_ = nullptr;
	QSpinBox *countSpin_ = nullptr;
	QDoubleSpinBox *jumpRingSpin_ = nullptr;
};
