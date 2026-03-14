// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include "generator_overlay.h"

class QDoubleSpinBox;
class QSpinBox;
class QCheckBox;

/**
 * @brief Canvas overlay for the 3D Christmas tree ornament generator.
 *
 * Generates a 3D standing Christmas tree from two interlocking flat
 * cross-pieces with a tiered profile, trunk, optional star topper,
 * and optional ornament holes.  The two pieces slot together at 90
 * degrees to form the standing 3D tree.
 */
class ChristmasTree3dOverlay : public GeneratorOverlay {
	Q_OBJECT
public:
	explicit ChristmasTree3dOverlay(GeneratorOverlayHost *host,
									QWidget *canvasContainer,
									QWidget *parent = nullptr);

protected:
	QString generatorTitle() const override { return QStringLiteral("3D CHRISTMAS TREE"); }
	QString settingsKeyBase() const override { return QStringLiteral("Generators/ChristmasTree3d/"); }
	QColor accentColor() const override { return QColor(40, 160, 60); }

	void buildForm(QFormLayout *form) override;
	void loadSettings(QSettings &s) override;
	void saveSettings(QSettings &s) override;
	QVector<QPainterPath> generatePreviewPaths() override;
	void commitToCanvas() override;

private:
	QDoubleSpinBox *heightSpin_ = nullptr;
	QDoubleSpinBox *baseWidthSpin_ = nullptr;
	QSpinBox *tiersSpin_ = nullptr;
	QDoubleSpinBox *trunkWidthSpin_ = nullptr;
	QDoubleSpinBox *trunkHeightSpin_ = nullptr;
	QDoubleSpinBox *materialThickSpin_ = nullptr;
	QCheckBox *starCheck_ = nullptr;
	QDoubleSpinBox *starSizeSpin_ = nullptr;
	QCheckBox *ornamentCheck_ = nullptr;
	QDoubleSpinBox *ornamentDiaSpin_ = nullptr;
};
