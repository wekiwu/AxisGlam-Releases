// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include "generator_overlay.h"

class QDoubleSpinBox;
class QSpinBox;
class QCheckBox;

class SpoolOverlay : public GeneratorOverlay {
	Q_OBJECT
public:
	explicit SpoolOverlay(GeneratorOverlayHost *host,
						   QWidget *canvasContainer,
						   QWidget *parent = nullptr);

protected:
	QString generatorTitle() const override { return QStringLiteral("SPOOL GENERATOR"); }
	QString settingsKeyBase() const override { return QStringLiteral("Generators/Spool/"); }
	QColor accentColor() const override { return QColor(160, 140, 100); }

	void buildForm(QFormLayout *form) override;
	void loadSettings(QSettings &s) override;
	void saveSettings(QSettings &s) override;
	QVector<QPainterPath> generatePreviewPaths() override;
	void commitToCanvas() override;

private:
	QPainterPath buildAllPieces() const;

	QDoubleSpinBox *discDiaSpin_ = nullptr;
	QDoubleSpinBox *hubDiaSpin_ = nullptr;
	QDoubleSpinBox *hubWidthSpin_ = nullptr;
	QDoubleSpinBox *boreDiaSpin_ = nullptr;
	QDoubleSpinBox *thicknessSpin_ = nullptr;
	QCheckBox *spokeCutoutsCheck_ = nullptr;
	QSpinBox *spokeCountSpin_ = nullptr;
	QDoubleSpinBox *kerfSpin_ = nullptr;
};
