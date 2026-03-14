// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include "generator_overlay.h"

class QDoubleSpinBox;
class QSpinBox;
class QComboBox;

/**
 * @brief Canvas overlay for the fractal pattern generator.
 *
 * Generates Koch Snowflake, Sierpinski Triangle, Sierpinski Carpet,
 * and Dragon Curve fractal patterns with configurable iterations and size.
 */
class FractalOverlay : public GeneratorOverlay {
	Q_OBJECT
public:
	explicit FractalOverlay(GeneratorOverlayHost *host,
							 QWidget *canvasContainer,
							 QWidget *parent = nullptr);

protected:
	QString generatorTitle() const override { return QStringLiteral("FRACTAL PATTERN"); }
	QString settingsKeyBase() const override { return QStringLiteral("Generators/Fractal/"); }
	int overlayWidth() const override { return 280; }
	QColor accentColor() const override { return QColor(60, 60, 200); }

	void buildForm(QFormLayout *form) override;
	void loadSettings(QSettings &s) override;
	void saveSettings(QSettings &s) override;
	QVector<QPainterPath> generatePreviewPaths() override;
	void commitToCanvas() override;

private:
	QVector<QPointF> kochSubdivide(const QPointF &p1, const QPointF &p2, int depth);
	void sierpinskiTriangle(const QPointF &a, const QPointF &b, const QPointF &c,
							 int depth, QPainterPath &path);
	void sierpinskiCarpet(const QRectF &rect, int depth, QPainterPath &path);
	QPainterPath generateFractal();

	QComboBox *fractalTypeCombo_ = nullptr;
	QSpinBox *iterationsSpin_ = nullptr;
	QDoubleSpinBox *sizeSpin_ = nullptr;
	QDoubleSpinBox *lineWidthSpin_ = nullptr;
};
