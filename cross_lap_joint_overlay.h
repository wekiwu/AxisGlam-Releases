// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include "generator_overlay.h"

class QDoubleSpinBox;
class QComboBox;

/**
 * @brief Canvas overlay for the cross-lap joint generator.
 *
 * Generates two flat boards that interlock at 90 degrees
 * via matching half-depth slots with kerf compensation.
 */
class CrossLapJointOverlay : public GeneratorOverlay {
	Q_OBJECT
public:
	explicit CrossLapJointOverlay(GeneratorOverlayHost *host,
								  QWidget *canvasContainer,
								  QWidget *parent = nullptr);

protected:
	QString generatorTitle() const override { return QStringLiteral("CROSS-LAP JOINT"); }
	QString settingsKeyBase() const override { return QStringLiteral("Generators/CrossLapJoint/"); }
	QColor accentColor() const override { return QColor(170, 130, 70); }
	QVector<QColor> previewColors() const override;

	void buildForm(QFormLayout *form) override;
	void loadSettings(QSettings &s) override;
	void saveSettings(QSettings &s) override;
	QVector<QPainterPath> generatePreviewPaths() override;
	void commitToCanvas() override;

private:
	void buildJointPaths(QPainterPath &pieceA, QPainterPath &pieceB) const;

	QDoubleSpinBox *lengthASpin_ = nullptr;
	QDoubleSpinBox *lengthBSpin_ = nullptr;
	QDoubleSpinBox *heightSpin_ = nullptr;
	QDoubleSpinBox *thicknessSpin_ = nullptr;
	QDoubleSpinBox *kerfSpin_ = nullptr;
	QComboBox *positionCombo_ = nullptr;
};
