// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include "generator_overlay.h"

class QDoubleSpinBox;
class QSpinBox;

/**
 * @brief Canvas overlay for the dovetail joint generator.
 *
 * Generates interlocking pin and tail board profiles for
 * laser-cut dovetail joints with kerf compensation.
 */
class DovetailJointOverlay : public GeneratorOverlay {
	Q_OBJECT
public:
	explicit DovetailJointOverlay(GeneratorOverlayHost *host,
								   QWidget *canvasContainer,
								   QWidget *parent = nullptr);

protected:
	QString generatorTitle() const override { return QStringLiteral("DOVETAIL JOINT"); }
	QString settingsKeyBase() const override { return QStringLiteral("Generators/DovetailJoint/"); }
	int overlayWidth() const override { return 280; }
	QColor accentColor() const override { return QColor(180, 120, 60); }
	QVector<QColor> previewColors() const override;

	void buildForm(QFormLayout *form) override;
	void loadSettings(QSettings &s) override;
	void saveSettings(QSettings &s) override;
	QVector<QPainterPath> generatePreviewPaths() override;
	void commitToCanvas() override;

private:
	void buildJointPaths(QPainterPath &pinBoard, QPainterPath &tailBoard) const;

	QDoubleSpinBox *boardWidthSpin_ = nullptr;
	QDoubleSpinBox *thicknessSpin_ = nullptr;
	QSpinBox *pinCountSpin_ = nullptr;
	QDoubleSpinBox *pinAngleSpin_ = nullptr;
	QDoubleSpinBox *tailRatioSpin_ = nullptr;
	QDoubleSpinBox *kerfSpin_ = nullptr;
};
