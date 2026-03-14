// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include "generator_overlay.h"

class QDoubleSpinBox;
class QComboBox;

/**
 * @brief Canvas overlay for the articulated figure ornament generator.
 *
 * Generates flat ornament figures with jointed/movable limbs connected
 * by pin holes. Supports Angel, Nutcracker, Reindeer, and Gingerbread Man
 * figure types with Simple or Detailed construction.
 */
class ArticulatedFigureOverlay : public GeneratorOverlay {
	Q_OBJECT
public:
	explicit ArticulatedFigureOverlay(GeneratorOverlayHost *host,
									   QWidget *canvasContainer,
									   QWidget *parent = nullptr);

protected:
	QString generatorTitle() const override { return QStringLiteral("ARTICULATED FIGURE"); }
	QString settingsKeyBase() const override { return QStringLiteral("Generators/ArticulatedFigure/"); }
	QColor accentColor() const override { return QColor(180, 120, 80); }

	void buildForm(QFormLayout *form) override;
	void loadSettings(QSettings &s) override;
	void saveSettings(QSettings &s) override;
	QVector<QPainterPath> generatePreviewPaths() override;
	void commitToCanvas() override;

private:
	QComboBox *figureTypeCombo_ = nullptr;
	QDoubleSpinBox *heightSpin_ = nullptr;
	QDoubleSpinBox *jointHoleDiaSpin_ = nullptr;
	QComboBox *detailLevelCombo_ = nullptr;
	QDoubleSpinBox *hangingHoleDiaSpin_ = nullptr;
};
