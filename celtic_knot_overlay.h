// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include "generator_overlay.h"

class QDoubleSpinBox;
class QSpinBox;
class QComboBox;

/**
 * @brief Canvas overlay for the Celtic knot generator.
 *
 * Creates interlaced knot patterns on an NxN grid with
 * over/under Bezier weave rendering.
 */
class CelticKnotOverlay : public GeneratorOverlay {
	Q_OBJECT
public:
	explicit CelticKnotOverlay(GeneratorOverlayHost *host,
								QWidget *canvasContainer,
								QWidget *parent = nullptr);

protected:
	QString generatorTitle() const override { return QStringLiteral("CELTIC KNOT GENERATOR"); }
	QString settingsKeyBase() const override { return QStringLiteral("Generators/CelticKnot/"); }
	int overlayWidth() const override { return 280; }
	QColor accentColor() const override { return QColor(50, 160, 80); }

	void buildForm(QFormLayout *form) override;
	void loadSettings(QSettings &s) override;
	void saveSettings(QSettings &s) override;
	QVector<QPainterPath> generatePreviewPaths() override;
	void commitToCanvas() override;

private:
	QPainterPath buildKnotPath() const;

	QSpinBox *gridSizeSpin_ = nullptr;
	QComboBox *knotTypeCombo_ = nullptr;
	QDoubleSpinBox *strandWidthSpin_ = nullptr;
	QDoubleSpinBox *overallSizeSpin_ = nullptr;
	QDoubleSpinBox *cornerRoundingSpin_ = nullptr;
};
