// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include "generator_overlay.h"

class QDoubleSpinBox;
class QComboBox;
class QCheckBox;
class QLineEdit;

/**
 * @brief Canvas overlay for the name ornament generator.
 *
 * Generates a flat laser-cuttable ornament with custom text (name, year)
 * integrated into a decorative frame shape. The text is subtracted from
 * the frame as negative space (cut-out letters). Letters with enclosed
 * counters (A, B, D, O, P, Q, R, etc.) retain their counter islands as
 * inner contours, which is correct for laser cutting.
 */
class NameOrnamentOverlay : public GeneratorOverlay {
	Q_OBJECT
public:
	explicit NameOrnamentOverlay(GeneratorOverlayHost *host,
								 QWidget *canvasContainer,
								 QWidget *parent = nullptr);

protected:
	QString generatorTitle() const override { return QStringLiteral("NAME ORNAMENT"); }
	QString settingsKeyBase() const override { return QStringLiteral("Generators/NameOrnament/"); }
	QColor accentColor() const override { return QColor(200, 160, 60); }

	void buildForm(QFormLayout *form) override;
	void loadSettings(QSettings &s) override;
	void saveSettings(QSettings &s) override;
	QVector<QPainterPath> generatePreviewPaths() override;
	void commitToCanvas() override;

private:
	QLineEdit *nameEdit_ = nullptr;
	QLineEdit *yearEdit_ = nullptr;
	QCheckBox *showYearCheck_ = nullptr;
	QComboBox *frameShapeCombo_ = nullptr;
	QDoubleSpinBox *sizeSpin_ = nullptr;
	QComboBox *fontCombo_ = nullptr;
	QComboBox *textArrangementCombo_ = nullptr;
	QComboBox *borderStyleCombo_ = nullptr;
	QDoubleSpinBox *hangingHoleSpin_ = nullptr;
};
