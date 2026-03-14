// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include "generator_overlay.h"

class QDoubleSpinBox;
class QSpinBox;
class QComboBox;

/**
 * @brief Canvas overlay for the geometric star ornament generator.
 *
 * Generates multi-pointed star ornaments in flat or 3D interlocking
 * mode, with optional decorative center cutouts and hanging hole.
 */
class GeometricStarOverlay : public GeneratorOverlay {
	Q_OBJECT
public:
	explicit GeometricStarOverlay(GeneratorOverlayHost *host,
								   QWidget *canvasContainer,
								   QWidget *parent = nullptr);

protected:
	QString generatorTitle() const override { return QStringLiteral("GEOMETRIC STAR"); }
	QString settingsKeyBase() const override { return QStringLiteral("Generators/GeometricStar/"); }
	QColor accentColor() const override { return QColor(220, 180, 40); }
	QVector<QColor> previewColors() const override;

	void buildForm(QFormLayout *form) override;
	void loadSettings(QSettings &s) override;
	void saveSettings(QSettings &s) override;
	QVector<QPainterPath> generatePreviewPaths() override;
	void commitToCanvas() override;

private:
	QPainterPath buildStarPolygon(double outerR, double innerR, int points) const;
	QPainterPath buildCenterDecoration(double radius) const;
	void buildPieces(QVector<QPainterPath> &pieces) const;

	QSpinBox *pointsSpin_ = nullptr;
	QDoubleSpinBox *outerRadiusSpin_ = nullptr;
	QDoubleSpinBox *innerRatioSpin_ = nullptr;
	QComboBox *modeCombo_ = nullptr;
	QComboBox *centerDecoCombo_ = nullptr;
	QDoubleSpinBox *centerSizeSpin_ = nullptr;
	QDoubleSpinBox *thicknessSpin_ = nullptr;
	QDoubleSpinBox *hangingHoleSpin_ = nullptr;
};
