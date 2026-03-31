// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include "generator_overlay.h"

class QDoubleSpinBox;
class QSpinBox;
class QComboBox;
class QCheckBox;
class QPushButton;
class QSlider;

struct EarringPatterns {
	QPainterPath score;
	QPainterPath fillA;  // primary fill (or sole fill for 2-color inlay)
	QPainterPath fillB;  // secondary fill (for 3-color inlay split)
};

class EarringOverlay : public GeneratorOverlay {
	Q_OBJECT
public:
	explicit EarringOverlay(GeneratorOverlayHost *host,
							QWidget *canvasContainer,
							QWidget *parent = nullptr);

protected:
	QString generatorTitle() const override { return QStringLiteral("EARRING"); }
	QString settingsKeyBase() const override { return QStringLiteral("Generators/Earring/"); }
	int overlayWidth() const override { return 380; }
	QColor accentColor() const override { return QColor(220, 170, 60); }

	void buildForm(QFormLayout *form) override;
	void loadSettings(QSettings &s) override;
	void saveSettings(QSettings &s) override;
	QVector<QPainterPath> generatePreviewPaths() override;
	void commitToCanvas() override;

private:
	static constexpr double kMinHoleDiaMm = 1.0;   // min hole diameter a laser can cut reliably

	double wallWidth() const;  // user-set wall/border thickness (mm)

	QPainterPath buildEarringPath() const;
	QPainterPath buildOutline() const;
	QPainterPath buildHookHole() const;
	EarringPatterns buildPattern() const;

	void updatePatternControlsVisibility();
	void updateFrameControlsVisibility();
	void applySizePreset(int index);
	void onWidthChanged(double w);
	void onHeightChanged(double h);

	QComboBox *sizePresetCombo_ = nullptr;  // Stud, Small, Medium, Large, Statement, Chandelier
	QComboBox *styleCombo_ = nullptr;       // Teardrop, Geometric, Hoop, Leaf, Chandelier, Crescent Moon, Butterfly, Fan
	QDoubleSpinBox *widthSpin_ = nullptr;
	QDoubleSpinBox *heightSpin_ = nullptr;
	QCheckBox *aspectLockCheck_ = nullptr;  // Lock width/height ratio
	QDoubleSpinBox *hookHoleSpin_ = nullptr;
	QDoubleSpinBox *hookHoleYSpin_ = nullptr;  // Hook hole Y offset (mm)
	QSpinBox *symmetrySpin_ = nullptr;      // Rotational symmetry count
	QComboBox *patternCombo_ = nullptr;     // None, Mandala, Starburst, Gears, Floral, Filigree, Cutouts, Lattice
	QSpinBox *seedSpin_ = nullptr;          // Seed for pattern variation
	QPushButton *randomizeBtn_ = nullptr;   // Randomize seed
	QSpinBox *densitySpin_ = nullptr;       // Pattern detail level 1-5
	QDoubleSpinBox *patScaleSpin_ = nullptr; // Pattern scale factor
	QDoubleSpinBox *patOffXSpin_ = nullptr;  // Pattern X offset (mm)
	QDoubleSpinBox *patOffYSpin_ = nullptr;  // Pattern Y offset (mm)
	QDoubleSpinBox *patRotSpin_ = nullptr;   // Pattern rotation (degrees)
	QDoubleSpinBox *wallWidthSpin_ = nullptr; // Border & wall thickness (mm)
	QComboBox *inlayCombo_ = nullptr;       // None, 2-Color, 3-Color
	QCheckBox *mirrorPairCheck_ = nullptr;

	QFormLayout *form_ = nullptr;           // Stored for row visibility toggling
	QVector<QWidget*> patternWidgets_;      // Widgets hidden when Pattern=None
	double lastAspect_ = 1.8;              // height/width for aspect lock
	bool updatingSize_ = false;            // Guard against aspect lock recursion

	QCheckBox *frameOnlyCheck_ = nullptr;  // Show only frame (ribs) for stained-glass
	QDoubleSpinBox *inlayKerfSpin_ = nullptr; // Kerf offset applied to inlay pieces (mm)
};
