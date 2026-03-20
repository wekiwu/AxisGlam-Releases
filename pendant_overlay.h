// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include "generator_overlay.h"

class QDoubleSpinBox;
class QComboBox;
class QCheckBox;

class PendantOverlay : public GeneratorOverlay {
	Q_OBJECT
public:
	explicit PendantOverlay(GeneratorOverlayHost *host,
							 QWidget *canvasContainer,
							 QWidget *parent = nullptr);

protected:
	QString generatorTitle() const override { return QStringLiteral("PENDANT"); }
	QString settingsKeyBase() const override { return QStringLiteral("Generators/Pendant/"); }
	int overlayWidth() const override { return 300; }
	QColor accentColor() const override { return QColor(200, 160, 80); }

	void buildForm(QFormLayout *form) override;
	void loadSettings(QSettings &s) override;
	void saveSettings(QSettings &s) override;
	QVector<QPainterPath> generatePreviewPaths() override;
	void commitToCanvas() override;

private:
	QPainterPath buildPendantPath() const;

	QComboBox *shapeCombo_ = nullptr;       // Circle, Heart, Oval, Diamond, Hexagon
	QDoubleSpinBox *sizeSpin_ = nullptr;
	QDoubleSpinBox *bailHoleSpin_ = nullptr;
	QDoubleSpinBox *borderSpin_ = nullptr;
	QComboBox *patternCombo_ = nullptr;     // None, Radial, Concentric, Cross
	QCheckBox *engraveAreaCheck_ = nullptr;
};
