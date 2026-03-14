// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include "generator_overlay.h"

class QDoubleSpinBox;
class QComboBox;

/**
 * @brief Canvas overlay for the nameplate / desk sign generator.
 *
 * Generates a flat sign face with decorative border and two support legs
 * that insert into slots along the bottom edge of the sign.
 */
class NameplateOverlay : public GeneratorOverlay {
	Q_OBJECT
public:
	explicit NameplateOverlay(GeneratorOverlayHost *host,
							  QWidget *canvasContainer,
							  QWidget *parent = nullptr);

protected:
	QString generatorTitle() const override { return QStringLiteral("NAMEPLATE GENERATOR"); }
	QString settingsKeyBase() const override { return QStringLiteral("Generators/Nameplate/"); }
	QColor accentColor() const override { return QColor(200, 170, 80); }
	QVector<QColor> previewColors() const override;

	void buildForm(QFormLayout *form) override;
	void loadSettings(QSettings &s) override;
	void saveSettings(QSettings &s) override;
	QVector<QPainterPath> generatePreviewPaths() override;
	void commitToCanvas() override;

private:
	QDoubleSpinBox *widthSpin_ = nullptr;
	QDoubleSpinBox *heightSpin_ = nullptr;
	QDoubleSpinBox *thicknessSpin_ = nullptr;
	QComboBox *borderStyleCombo_ = nullptr;
	QDoubleSpinBox *borderMarginSpin_ = nullptr;
	QComboBox *legStyleCombo_ = nullptr;
	QDoubleSpinBox *legAngleSpin_ = nullptr;
	QDoubleSpinBox *kerfSpin_ = nullptr;
};
