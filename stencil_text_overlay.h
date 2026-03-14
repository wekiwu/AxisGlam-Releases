// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include "generator_overlay.h"

class QDoubleSpinBox;
class QSpinBox;
class QComboBox;
class QLineEdit;
class QCheckBox;

/**
 * @brief Canvas overlay for the stencil text generator.
 *
 * Converts text to outline paths with stencil bridges so enclosed
 * counter-spaces (e.g. the holes in O, A, B) remain connected to
 * the surrounding material when laser-cut.
 */
class StencilTextOverlay : public GeneratorOverlay {
	Q_OBJECT
public:
	explicit StencilTextOverlay(GeneratorOverlayHost *host,
								QWidget *canvasContainer,
								QWidget *parent = nullptr);

protected:
	QString generatorTitle() const override { return QStringLiteral("STENCIL TEXT"); }
	QString settingsKeyBase() const override { return QStringLiteral("Generators/StencilText/"); }
	int overlayWidth() const override { return 320; }
	QColor accentColor() const override { return QColor(240, 200, 60); }

	void buildForm(QFormLayout *form) override;
	void loadSettings(QSettings &s) override;
	void saveSettings(QSettings &s) override;
	QVector<QPainterPath> generatePreviewPaths() override;
	void commitToCanvas() override;

private:
	QLineEdit *textEdit_ = nullptr;
	QDoubleSpinBox *fontSizeSpin_ = nullptr;
	QComboBox *fontFamilyCombo_ = nullptr;
	QDoubleSpinBox *bridgeWidthSpin_ = nullptr;
	QComboBox *bridgeCountCombo_ = nullptr;
	QCheckBox *boldCheck_ = nullptr;
};
