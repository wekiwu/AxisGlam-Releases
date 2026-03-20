// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once
#include "generator_overlay.h"
class QDoubleSpinBox;
class QSpinBox;
class QComboBox;

class FidgetSpinnerOverlay : public GeneratorOverlay {
	Q_OBJECT
public:
	explicit FidgetSpinnerOverlay(GeneratorOverlayHost *host, QWidget *canvasContainer, QWidget *parent = nullptr);
	QString generatorTitle() const override { return QStringLiteral("Fidget Spinner"); }
	QString settingsKeyBase() const override { return QStringLiteral("gen/fidget/"); }
protected:
	void buildForm(QFormLayout *form) override;
	void loadSettings(QSettings &s) override;
	void saveSettings(QSettings &s) override;
	QVector<QPainterPath> generatePreviewPaths() override;
	void commitToCanvas() override;
	QColor accentColor() const override { return QColor(150, 100, 200); }
	QString previewId() const override { return QStringLiteral("fidget"); }
private:
	QDoubleSpinBox *outerDiaSpin_ = nullptr;
	QSpinBox *armsSpin_ = nullptr;
	QDoubleSpinBox *bearingDiaSpin_ = nullptr;
	QComboBox *styleCombo_ = nullptr;
};
