// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include "generator_overlay.h"

class QDoubleSpinBox;
class QComboBox;

/**
 * @brief Canvas overlay for the easel/display stand generator.
 *
 * Generates an A-frame easel/display stand from 3 flat pieces
 * that interlock: front panel with ledge, back support leg,
 * and optional cross brace (Decorative style).
 */
class EaselOverlay : public GeneratorOverlay {
	Q_OBJECT
public:
	explicit EaselOverlay(GeneratorOverlayHost *host,
						   QWidget *canvasContainer,
						   QWidget *parent = nullptr);

protected:
	QString generatorTitle() const override { return QStringLiteral("EASEL STAND"); }
	QString settingsKeyBase() const override { return QStringLiteral("Generators/Easel/"); }
	QColor accentColor() const override { return QColor(160, 130, 90); }

	void buildForm(QFormLayout *form) override;
	void loadSettings(QSettings &s) override;
	void saveSettings(QSettings &s) override;
	QVector<QPainterPath> generatePreviewPaths() override;
	void commitToCanvas() override;

private:
	QPainterPath buildAllPieces() const;

	QDoubleSpinBox *heightSpin_ = nullptr;
	QDoubleSpinBox *widthSpin_ = nullptr;
	QDoubleSpinBox *thicknessSpin_ = nullptr;
	QDoubleSpinBox *angleSpin_ = nullptr;
	QDoubleSpinBox *ledgeDepthSpin_ = nullptr;
	QComboBox *styleCombo_ = nullptr;
};
