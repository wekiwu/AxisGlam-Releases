// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include "generator_overlay.h"

namespace cardboard { struct Params; }

class QDoubleSpinBox;
class QSpinBox;
class QComboBox;
class QCheckBox;
class QGroupBox;

/**
 * @brief Canvas overlay for the corrugated cardboard box generator.
 *
 * Replaces the former modal QDialog in MainWindow::generateCardboardBox().
 * Supports 9 box styles (RSC, Half-Slotted, Full-Overlap, Mailer, Tray,
 * Two-Piece, Pizza Folder, Custom Slotted, Custom Folder) with
 * multi-path preview (cut / score / labels).
 */
class CardboardBoxOverlay : public GeneratorOverlay {
	Q_OBJECT
public:
	explicit CardboardBoxOverlay(GeneratorOverlayHost *host,
								 QWidget *canvasContainer,
								 QWidget *parent = nullptr);

protected:
	QString generatorTitle() const override { return QStringLiteral("CARDBOARD BOX"); }
	QString settingsKeyBase() const override { return QStringLiteral("Generators/CardboardBox/"); }
	int overlayWidth() const override { return 340; }
	int overlayMaxHeight() const override { return 520; }
	QColor accentColor() const override { return QColor(210, 160, 60); }
	QVector<QColor> previewColors() const override;
	bool previewFill() const override { return true; }

	void buildForm(QFormLayout *form) override;
	void loadSettings(QSettings &s) override;
	void saveSettings(QSettings &s) override;
	QVector<QPainterPath> generatePreviewPaths() override;
	void commitToCanvas() override;

private:
	void updateStyleVisibility();
	cardboard::Params buildParams() const;
	QPainterPath shapesToLocalPath(const QVector<laserapp::SvgShape> &shapes,
								   const QPointF &translate) const;

	// Main controls
	QComboBox *styleCombo_ = nullptr;
	QComboBox *dimModeCombo_ = nullptr;
	QDoubleSpinBox *lenSpin_ = nullptr;
	QDoubleSpinBox *widSpin_ = nullptr;
	QDoubleSpinBox *hSpin_ = nullptr;
	QDoubleSpinBox *thicknessSpin_ = nullptr;
	QDoubleSpinBox *foldAllowanceSpin_ = nullptr;
	QDoubleSpinBox *glueSpin_ = nullptr;

	// RSC flap controls
	QCheckBox *topFlapsCheck_ = nullptr;
	QCheckBox *bottomFlapsCheck_ = nullptr;
	QCheckBox *autoFlapsCheck_ = nullptr;
	QCheckBox *separateEndFlapsCheck_ = nullptr;
	QDoubleSpinBox *majorFlapSpin_ = nullptr;
	QDoubleSpinBox *minorFlapSpin_ = nullptr;
	QDoubleSpinBox *flapGapSpin_ = nullptr;

	// Bottom flap controls (separate end flaps)
	QCheckBox *bottomAutoFlapsCheck_ = nullptr;
	QDoubleSpinBox *bottomMajorFlapSpin_ = nullptr;
	QDoubleSpinBox *bottomMinorFlapSpin_ = nullptr;
	QDoubleSpinBox *bottomFlapGapSpin_ = nullptr;

	// Labels / flute
	QCheckBox *includeLabelsCheck_ = nullptr;
	QCheckBox *includeFluteCheck_ = nullptr;
	QComboBox *fluteCombo_ = nullptr;

	// Mailer group
	QGroupBox *mailerGroup_ = nullptr;
	QDoubleSpinBox *lidClearSpin_ = nullptr;
	QDoubleSpinBox *tuckSpin_ = nullptr;
	QDoubleSpinBox *dustSpin_ = nullptr;
	QCheckBox *thumbNotchesCheck_ = nullptr;
	QDoubleSpinBox *thumbRadiusSpin_ = nullptr;
	QCheckBox *folderAdvancedCheck_ = nullptr;
	QCheckBox *includeSideWallsCheck_ = nullptr;
	QCheckBox *includeFrontWallCheck_ = nullptr;
	QCheckBox *includeLidCheck_ = nullptr;
	QDoubleSpinBox *sideWallSpin_ = nullptr;
	QDoubleSpinBox *frontWallSpin_ = nullptr;
	QDoubleSpinBox *backWallSpin_ = nullptr;

	// Two-piece group
	QGroupBox *twoPieceGroup_ = nullptr;
	QDoubleSpinBox *twoPieceClearSpin_ = nullptr;
	QDoubleSpinBox *twoPieceGapSpin_ = nullptr;

	// Tray group
	QGroupBox *trayGroup_ = nullptr;
	QDoubleSpinBox *trayReliefSpin_ = nullptr;
};
