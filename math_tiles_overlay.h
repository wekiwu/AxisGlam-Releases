// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once
#include "generator_overlay.h"
class QDoubleSpinBox;
class QSpinBox;
class QComboBox;

class MathTilesOverlay : public GeneratorOverlay {
	Q_OBJECT
public:
	explicit MathTilesOverlay(GeneratorOverlayHost *host, QWidget *canvasContainer, QWidget *parent = nullptr);
	QString generatorTitle() const override { return QStringLiteral("Math Tiles"); }
	QString settingsKeyBase() const override { return QStringLiteral("gen/mathtiles/"); }
protected:
	void buildForm(QFormLayout *form) override;
	void loadSettings(QSettings &s) override;
	void saveSettings(QSettings &s) override;
	QVector<QPainterPath> generatePreviewPaths() override;
	void commitToCanvas() override;
	QColor accentColor() const override { return QColor(80, 160, 200); }
	QString previewId() const override { return QStringLiteral("mathtiles"); }
private:
	QDoubleSpinBox *tileSizeSpin_ = nullptr;
	QComboBox *typeCombo_ = nullptr;
	QSpinBox *countSpin_ = nullptr;
};
