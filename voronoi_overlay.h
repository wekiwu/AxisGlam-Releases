// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include "generator_overlay.h"

class QDoubleSpinBox;
class QSpinBox;
class QComboBox;

/**
 * @brief Canvas overlay for the Voronoi diagram generator.
 *
 * Generates a Voronoi tessellation from random seed points using
 * half-plane intersection, with optional Lloyd relaxation and
 * configurable rectangular or circular border clipping.
 */
class VoronoiOverlay : public GeneratorOverlay {
	Q_OBJECT
public:
	explicit VoronoiOverlay(GeneratorOverlayHost *host,
							 QWidget *canvasContainer,
							 QWidget *parent = nullptr);

protected:
	QString generatorTitle() const override { return QStringLiteral("VORONOI GENERATOR"); }
	QString settingsKeyBase() const override { return QStringLiteral("Generators/Voronoi/"); }
	int overlayWidth() const override { return 280; }
	QColor accentColor() const override { return QColor(60, 200, 160); }

	void buildForm(QFormLayout *form) override;
	void loadSettings(QSettings &s) override;
	void saveSettings(QSettings &s) override;
	QVector<QPainterPath> generatePreviewPaths() override;
	void commitToCanvas() override;

private:
	QVector<QPolygonF> generateVoronoiCells() const;

	QDoubleSpinBox *widthSpin_ = nullptr;
	QDoubleSpinBox *heightSpin_ = nullptr;
	QSpinBox *pointCountSpin_ = nullptr;
	QSpinBox *seedSpin_ = nullptr;
	QComboBox *borderShapeCombo_ = nullptr;
	QSpinBox *relaxationSpin_ = nullptr;
};
