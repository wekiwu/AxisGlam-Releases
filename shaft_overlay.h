// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include "generator_overlay.h"

class QDoubleSpinBox;
class QSpinBox;
class QComboBox;

class ShaftOverlay : public GeneratorOverlay {
	Q_OBJECT
public:
	explicit ShaftOverlay(GeneratorOverlayHost *host,
						  QWidget *canvasContainer,
						  QWidget *parent = nullptr);

protected:
	QString generatorTitle() const override { return QStringLiteral("SHAFT GENERATOR"); }
	QString settingsKeyBase() const override { return QStringLiteral("Generators/Shaft/"); }
	int overlayWidth() const override { return 280; }
	QColor accentColor() const override { return QColor(200, 200, 200); }

	void buildForm(QFormLayout *form) override;
	void loadSettings(QSettings &s) override;
	void saveSettings(QSettings &s) override;
	QVector<QPainterPath> generatePreviewPaths() override;
	void commitToCanvas() override;

private:
	QDoubleSpinBox *diamSpin_ = nullptr;
	QComboBox *featureCombo_ = nullptr;
	QDoubleSpinBox *keywayWSpin_ = nullptr;
	QDoubleSpinBox *keywayDSpin_ = nullptr;
	QSpinBox *splineCountSpin_ = nullptr;
	QComboBox *viewCombo_ = nullptr;
	QDoubleSpinBox *lengthSpin_ = nullptr;
};
