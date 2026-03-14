// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include "generator_overlay.h"

class QDoubleSpinBox;
class QSpinBox;
class QComboBox;

/**
 * @brief Canvas overlay for the shelf generator.
 *
 * Generates a simple wall-mounted or standing shelf with
 * side panels, shelves, and optional back panel for laser cutting.
 */
class ShelfOverlay : public GeneratorOverlay {
	Q_OBJECT
public:
	explicit ShelfOverlay(GeneratorOverlayHost *host,
						   QWidget *canvasContainer,
						   QWidget *parent = nullptr);

protected:
	QString generatorTitle() const override { return QStringLiteral("SHELF"); }
	QString settingsKeyBase() const override { return QStringLiteral("Generators/Shelf/"); }
	QColor accentColor() const override { return QColor(140, 100, 60); }
	QVector<QColor> previewColors() const override;

	void buildForm(QFormLayout *form) override;
	void loadSettings(QSettings &s) override;
	void saveSettings(QSettings &s) override;
	QVector<QPainterPath> generatePreviewPaths() override;
	void commitToCanvas() override;

private:
	void buildAllPieces(QVector<QPainterPath> &pieces) const;

	QDoubleSpinBox *widthSpin_ = nullptr;
	QDoubleSpinBox *heightSpin_ = nullptr;
	QDoubleSpinBox *depthSpin_ = nullptr;
	QDoubleSpinBox *thicknessSpin_ = nullptr;
	QSpinBox *shelfCountSpin_ = nullptr;
	QComboBox *backPanelCombo_ = nullptr;
	QDoubleSpinBox *kerfSpin_ = nullptr;
};
