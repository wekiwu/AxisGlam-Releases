// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include "generator_overlay.h"

class QDoubleSpinBox;
class QSpinBox;
class QCheckBox;

/**
 * @brief Canvas overlay for the electronics enclosure generator.
 *
 * Generates a finger-jointed laser-cut electronics enclosure with
 * optional screw holes, ventilation slots, and USB cutout.
 * Layer 1: box panels (walls + bottom + lid).
 * Layer 2: lid (separate for easy identification).
 */
class ElectronicsEnclosureOverlay : public GeneratorOverlay {
	Q_OBJECT
public:
	explicit ElectronicsEnclosureOverlay(GeneratorOverlayHost *host,
										 QWidget *canvasContainer,
										 QWidget *parent = nullptr);

protected:
	QString generatorTitle() const override { return QStringLiteral("ELECTRONICS ENCLOSURE"); }
	QString settingsKeyBase() const override { return QStringLiteral("Generators/ElectronicsEnclosure/"); }
	int overlayWidth() const override { return 300; }
	QColor accentColor() const override { return QColor(80, 140, 200); }
	QVector<QColor> previewColors() const override;

	void buildForm(QFormLayout *form) override;
	void loadSettings(QSettings &s) override;
	void saveSettings(QSettings &s) override;
	QVector<QPainterPath> generatePreviewPaths() override;
	void commitToCanvas() override;

private:
	QDoubleSpinBox *innerWidthSpin_ = nullptr;
	QDoubleSpinBox *innerDepthSpin_ = nullptr;
	QDoubleSpinBox *innerHeightSpin_ = nullptr;
	QDoubleSpinBox *thicknessSpin_ = nullptr;
	QDoubleSpinBox *fingerWidthSpin_ = nullptr;
	QCheckBox *screwHolesCheck_ = nullptr;
	QDoubleSpinBox *screwDiameterSpin_ = nullptr;
	QCheckBox *ventSlotsCheck_ = nullptr;
	QSpinBox *ventSlotCountSpin_ = nullptr;
	QCheckBox *usbCutoutCheck_ = nullptr;
	QDoubleSpinBox *kerfSpin_ = nullptr;
};
