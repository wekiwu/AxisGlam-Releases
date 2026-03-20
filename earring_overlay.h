// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include "generator_overlay.h"

class QDoubleSpinBox;
class QSpinBox;
class QComboBox;
class QCheckBox;

class EarringOverlay : public GeneratorOverlay {
	Q_OBJECT
public:
	explicit EarringOverlay(GeneratorOverlayHost *host,
							QWidget *canvasContainer,
							QWidget *parent = nullptr);

protected:
	QString generatorTitle() const override { return QStringLiteral("EARRING"); }
	QString settingsKeyBase() const override { return QStringLiteral("Generators/Earring/"); }
	int overlayWidth() const override { return 300; }
	QColor accentColor() const override { return QColor(220, 170, 60); }

	void buildForm(QFormLayout *form) override;
	void loadSettings(QSettings &s) override;
	void saveSettings(QSettings &s) override;
	QVector<QPainterPath> generatePreviewPaths() override;
	void commitToCanvas() override;

private:
	QPainterPath buildEarringPath() const;

	QComboBox *styleCombo_ = nullptr;       // Teardrop, Geometric, Hoop, Leaf, Chandelier
	QDoubleSpinBox *widthSpin_ = nullptr;
	QDoubleSpinBox *heightSpin_ = nullptr;
	QDoubleSpinBox *hookHoleSpin_ = nullptr;
	QSpinBox *symmetrySpin_ = nullptr;      // Rotational symmetry count
	QComboBox *patternCombo_ = nullptr;     // None, Filigree, Cutouts, Lattice
	QCheckBox *mirrorPairCheck_ = nullptr;
};
