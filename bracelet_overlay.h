// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include "generator_overlay.h"

class QDoubleSpinBox;
class QComboBox;
class QCheckBox;

class BraceletOverlay : public GeneratorOverlay {
	Q_OBJECT
public:
	explicit BraceletOverlay(GeneratorOverlayHost *host, QWidget *canvasContainer, QWidget *parent = nullptr);

protected:
	QString generatorTitle() const override { return QStringLiteral("BRACELET"); }
	QString settingsKeyBase() const override { return QStringLiteral("Generators/Bracelet/"); }
	int overlayWidth() const override { return 300; }
	QColor accentColor() const override { return QColor(190, 140, 70); }

	void buildForm(QFormLayout *form) override;
	void loadSettings(QSettings &s) override;
	void saveSettings(QSettings &s) override;
	QVector<QPainterPath> generatePreviewPaths() override;
	void commitToCanvas() override;

private:
	QDoubleSpinBox *lengthSpin_ = nullptr;
	QDoubleSpinBox *widthSpin_ = nullptr;
	QComboBox *styleCombo_ = nullptr;       // Cuff, Linked, Living Hinge
	QComboBox *patternCombo_ = nullptr;     // None, Geometric, Floral, Wave
	QCheckBox *claspHolesCheck_ = nullptr;
};
