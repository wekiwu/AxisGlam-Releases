// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include "generator_overlay.h"

class QDoubleSpinBox;
class QSpinBox;

/**
 * @brief Canvas overlay for the kerf test generator.
 *
 * Replaces the former modal QDialog in MainWindow::generateKerfTest().
 * Generates a grid of squares with inner cutouts and plugs for measuring kerf.
 */
class KerfTestOverlay : public GeneratorOverlay {
	Q_OBJECT
public:
	explicit KerfTestOverlay(GeneratorOverlayHost *host,
							  QWidget *canvasContainer,
							  QWidget *parent = nullptr);

protected:
	QString generatorTitle() const override { return QStringLiteral("KERF TEST"); }
	QString settingsKeyBase() const override { return QStringLiteral("Generators/KerfTest/"); }
	int overlayWidth() const override { return 260; }
	QColor accentColor() const override { return QColor(255, 220, 0); }

	void buildForm(QFormLayout *form) override;
	void loadSettings(QSettings &s) override;
	void saveSettings(QSettings &s) override;
	QVector<QPainterPath> generatePreviewPaths() override;
	void commitToCanvas() override;

private:
	struct Cell {
		QRectF frameOuter;
		QRectF frameInner;
		QRectF plug;
		QPointF labelPos;
		QString label;
		double fontSize = 6.0;
	};

	QVector<Cell> makeCells() const;
	QPointF computeCenterDelta() const;

	QDoubleSpinBox *sizeSpin_ = nullptr;
	QSpinBox *colsSpin_ = nullptr;
	QSpinBox *rowsSpin_ = nullptr;
	QDoubleSpinBox *gapSpin_ = nullptr;
	QSpinBox *layersSpin_ = nullptr;
};
