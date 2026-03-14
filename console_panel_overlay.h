// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include "generator_overlay.h"

class QDoubleSpinBox;

/**
 * @brief Canvas overlay for the console/angled panel enclosure generator.
 *
 * Generates 6 flat laser-cut pieces (2 trapezoidal sides, back wall,
 * front wall, bottom panel, sloped top panel) with interlocking finger
 * joints for a console-style enclosure that is taller at the back than
 * the front.
 */
class ConsolePanelOverlay : public GeneratorOverlay {
	Q_OBJECT
public:
	explicit ConsolePanelOverlay(GeneratorOverlayHost *host,
								 QWidget *canvasContainer,
								 QWidget *parent = nullptr);

protected:
	QString generatorTitle() const override { return QStringLiteral("CONSOLE PANEL"); }
	QString settingsKeyBase() const override { return QStringLiteral("Generators/ConsolePanel/"); }
	QColor accentColor() const override { return QColor(140, 100, 160); }

	void buildForm(QFormLayout *form) override;
	void loadSettings(QSettings &s) override;
	void saveSettings(QSettings &s) override;
	QVector<QPainterPath> generatePreviewPaths() override;
	void commitToCanvas() override;

private:
	QPainterPath buildAllPieces() const;

	QDoubleSpinBox *widthSpin_ = nullptr;
	QDoubleSpinBox *depthSpin_ = nullptr;
	QDoubleSpinBox *backHeightSpin_ = nullptr;
	QDoubleSpinBox *frontHeightSpin_ = nullptr;
	QDoubleSpinBox *thicknessSpin_ = nullptr;
	QDoubleSpinBox *fingerWidthSpin_ = nullptr;
	QDoubleSpinBox *kerfSpin_ = nullptr;
};
