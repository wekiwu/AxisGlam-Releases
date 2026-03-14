// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include "generator_overlay.h"

class QDoubleSpinBox;
class QSpinBox;
class QComboBox;

/**
 * @brief Canvas overlay for the slot/tab joint generator.
 *
 * Generates interlocking edge or T-slot joint profiles for
 * laser-cut assembly with kerf compensation.
 */
class SlotTabJointOverlay : public GeneratorOverlay {
	Q_OBJECT
public:
	explicit SlotTabJointOverlay(GeneratorOverlayHost *host,
								  QWidget *canvasContainer,
								  QWidget *parent = nullptr);

protected:
	QString generatorTitle() const override { return QStringLiteral("SLOT/TAB JOINT"); }
	QString settingsKeyBase() const override { return QStringLiteral("Generators/SlotTabJoint/"); }
	int overlayWidth() const override { return 280; }
	QColor accentColor() const override { return QColor(200, 160, 80); }
	QVector<QColor> previewColors() const override;

	void buildForm(QFormLayout *form) override;
	void loadSettings(QSettings &s) override;
	void saveSettings(QSettings &s) override;
	QVector<QPainterPath> generatePreviewPaths() override;
	void commitToCanvas() override;

private:
	void buildJointPaths(QPainterPath &slotPiece, QPainterPath &tabPiece) const;

	QDoubleSpinBox *boardLengthSpin_ = nullptr;
	QDoubleSpinBox *thicknessSpin_ = nullptr;
	QDoubleSpinBox *boardHeightSpin_ = nullptr;
	QSpinBox *tabCountSpin_ = nullptr;
	QDoubleSpinBox *tabWidthSpin_ = nullptr;
	QDoubleSpinBox *clearanceSpin_ = nullptr;
	QDoubleSpinBox *kerfSpin_ = nullptr;
	QComboBox *jointTypeCombo_ = nullptr;
};
