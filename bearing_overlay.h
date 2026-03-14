// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include "generator_overlay.h"

class QDoubleSpinBox;
class QSpinBox;
class QComboBox;
class QCheckBox;

class BearingOverlay : public GeneratorOverlay {
	Q_OBJECT
public:
	explicit BearingOverlay(GeneratorOverlayHost *host,
							QWidget *canvasContainer,
							QWidget *parent = nullptr);

protected:
	QString generatorTitle() const override { return QStringLiteral("BEARING GENERATOR"); }
	QString settingsKeyBase() const override { return QStringLiteral("Generators/Bearing/"); }
	int overlayWidth() const override { return 280; }
	QColor accentColor() const override { return QColor(180, 180, 220); }

	void buildForm(QFormLayout *form) override;
	void loadSettings(QSettings &s) override;
	void saveSettings(QSettings &s) override;
	QVector<QPainterPath> generatePreviewPaths() override;
	void commitToCanvas() override;

private:
	QComboBox *typeCombo_ = nullptr;
	QDoubleSpinBox *boreSpin_ = nullptr;
	QDoubleSpinBox *outerSpin_ = nullptr;
	QSpinBox *ballsSpin_ = nullptr;
	QCheckBox *centerCheck_ = nullptr;
};
