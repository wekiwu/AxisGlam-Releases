// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include "generator_overlay.h"

class QDoubleSpinBox;
class QComboBox;

class RingOverlay : public GeneratorOverlay {
	Q_OBJECT
public:
	explicit RingOverlay(GeneratorOverlayHost *host,
						  QWidget *canvasContainer,
						  QWidget *parent = nullptr);

protected:
	QString generatorTitle() const override { return QStringLiteral("RING"); }
	QString settingsKeyBase() const override { return QStringLiteral("Generators/Ring/"); }
	int overlayWidth() const override { return 300; }
	QColor accentColor() const override { return QColor(180, 150, 100); }

	void buildForm(QFormLayout *form) override;
	void loadSettings(QSettings &s) override;
	void saveSettings(QSettings &s) override;
	QVector<QPainterPath> generatePreviewPaths() override;
	void commitToCanvas() override;

private:
	QDoubleSpinBox *innerDiaSpin_ = nullptr;
	QDoubleSpinBox *widthSpin_ = nullptr;
	QComboBox *patternCombo_ = nullptr;     // Plain, Celtic, Wave, Diamond, Dots
};
