// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include "generator_overlay.h"

class QDoubleSpinBox;
class QComboBox;
class QCheckBox;

/**
 * @brief Canvas overlay for the geodesic polyhedron ornament generator.
 *
 * Generates flat polygon faces with tabs/slots or glue tabs that
 * assemble into a 3D polyhedron ornament.  Supports icosahedron,
 * dodecahedron, octahedron, and cube with optional face decorations
 * and a hanging-string tab.
 */
class GeodesicOrnamentOverlay : public GeneratorOverlay {
	Q_OBJECT
public:
	explicit GeodesicOrnamentOverlay(GeneratorOverlayHost *host,
									  QWidget *canvasContainer,
									  QWidget *parent = nullptr);

protected:
	QString generatorTitle() const override { return QStringLiteral("GEODESIC ORNAMENT"); }
	QString settingsKeyBase() const override { return QStringLiteral("Generators/GeodesicOrnament/"); }
	QColor accentColor() const override { return QColor(200, 140, 80); }

	void buildForm(QFormLayout *form) override;
	void loadSettings(QSettings &s) override;
	void saveSettings(QSettings &s) override;
	QVector<QPainterPath> generatePreviewPaths() override;
	void commitToCanvas() override;

private:
	QComboBox *polyhedronCombo_ = nullptr;
	QDoubleSpinBox *edgeLengthSpin_ = nullptr;
	QDoubleSpinBox *materialThickSpin_ = nullptr;
	QComboBox *jointTypeCombo_ = nullptr;
	QComboBox *decorationCombo_ = nullptr;
	QDoubleSpinBox *decorationSizeSpin_ = nullptr;
	QCheckBox *hangingVertexCheck_ = nullptr;
};
