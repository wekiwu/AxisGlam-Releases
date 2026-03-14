// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include "generator_overlay.h"

class QDoubleSpinBox;
class QComboBox;

/**
 * @brief Canvas overlay for the hinged-lid box generator.
 *
 * Generates a finger-jointed box body (4 walls + bottom) and a matching
 * lid (top panel + 3 short walls) with either pin-hinge holes or a
 * living-hinge strip connecting them along the back edge.
 */
class HingedLidBoxOverlay : public GeneratorOverlay {
	Q_OBJECT
public:
	explicit HingedLidBoxOverlay(GeneratorOverlayHost *host,
								  QWidget *canvasContainer,
								  QWidget *parent = nullptr);

protected:
	QString generatorTitle() const override { return QStringLiteral("HINGED LID BOX"); }
	QString settingsKeyBase() const override { return QStringLiteral("Generators/HingedLidBox/"); }
	int overlayWidth() const override { return 300; }
	QColor accentColor() const override { return QColor(160, 100, 50); }
	QVector<QColor> previewColors() const override;

	void buildForm(QFormLayout *form) override;
	void loadSettings(QSettings &s) override;
	void saveSettings(QSettings &s) override;
	QVector<QPainterPath> generatePreviewPaths() override;
	void commitToCanvas() override;

private:
	void buildBoxBodyPath(QPainterPath &bodyPath) const;
	void buildLidPath(QPainterPath &lidPath) const;

	QDoubleSpinBox *widthSpin_ = nullptr;
	QDoubleSpinBox *depthSpin_ = nullptr;
	QDoubleSpinBox *heightSpin_ = nullptr;
	QDoubleSpinBox *lidHeightSpin_ = nullptr;
	QDoubleSpinBox *thicknessSpin_ = nullptr;
	QDoubleSpinBox *fingerWidthSpin_ = nullptr;
	QComboBox *hingeTypeCombo_ = nullptr;
	QDoubleSpinBox *kerfSpin_ = nullptr;
};
