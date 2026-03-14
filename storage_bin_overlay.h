// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include "generator_overlay.h"

class QDoubleSpinBox;
class QSpinBox;
class QCheckBox;

/**
 * @brief Canvas overlay for the storage bin generator.
 *
 * Generates a stackable open-top storage bin/tray from flat
 * laser-cut pieces with finger joints at corners.
 */
class StorageBinOverlay : public GeneratorOverlay {
	Q_OBJECT
public:
	explicit StorageBinOverlay(GeneratorOverlayHost *host,
								QWidget *canvasContainer,
								QWidget *parent = nullptr);

protected:
	QString generatorTitle() const override { return QStringLiteral("STORAGE BIN"); }
	QString settingsKeyBase() const override { return QStringLiteral("Generators/StorageBin/"); }
	QColor accentColor() const override { return QColor(100, 170, 140); }

	void buildForm(QFormLayout *form) override;
	void loadSettings(QSettings &s) override;
	void saveSettings(QSettings &s) override;
	QVector<QPainterPath> generatePreviewPaths() override;
	void commitToCanvas() override;

private:
	QPainterPath buildAllPieces() const;

	QDoubleSpinBox *widthSpin_ = nullptr;
	QDoubleSpinBox *depthSpin_ = nullptr;
	QDoubleSpinBox *heightSpin_ = nullptr;
	QDoubleSpinBox *thicknessSpin_ = nullptr;
	QSpinBox *fingerCountSpin_ = nullptr;
	QCheckBox *stackableCheck_ = nullptr;
	QCheckBox *handleCutoutsCheck_ = nullptr;
	QDoubleSpinBox *kerfSpin_ = nullptr;
};
