// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include "generator_overlay.h"

class QDoubleSpinBox;

/**
 * @brief Canvas overlay for the phone/tablet stand generator.
 *
 * Generates 3 interlocking flat pieces for a simple angled phone stand.
 */
class PhoneStandOverlay : public GeneratorOverlay {
	Q_OBJECT
public:
	explicit PhoneStandOverlay(GeneratorOverlayHost *host,
							   QWidget *canvasContainer,
							   QWidget *parent = nullptr);

protected:
	QString generatorTitle() const override { return QStringLiteral("PHONE / TABLET STAND"); }
	QString settingsKeyBase() const override { return QStringLiteral("Generators/PhoneStand/"); }
	int overlayWidth() const override { return 300; }
	QColor accentColor() const override { return QColor(100, 140, 220); }

	void buildForm(QFormLayout *form) override;
	void loadSettings(QSettings &s) override;
	void saveSettings(QSettings &s) override;
	QVector<QPainterPath> generatePreviewPaths() override;
	void commitToCanvas() override;

private:
	QDoubleSpinBox *deviceWidthSpin_ = nullptr;
	QDoubleSpinBox *angleSpin_ = nullptr;
	QDoubleSpinBox *thicknessSpin_ = nullptr;
	QDoubleSpinBox *baseDepthSpin_ = nullptr;
	QDoubleSpinBox *lipHeightSpin_ = nullptr;
	QDoubleSpinBox *kerfSpin_ = nullptr;
};
