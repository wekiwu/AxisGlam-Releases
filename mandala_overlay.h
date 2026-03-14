// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include "generator_overlay.h"

class QDoubleSpinBox;
class QSpinBox;
class QCheckBox;

/**
 * @brief Canvas overlay for the mandala generator.
 *
 * Creates radially symmetric mandala patterns with multiple rings
 * of procedurally generated motifs.
 */
class MandalaOverlay : public GeneratorOverlay {
	Q_OBJECT
public:
	explicit MandalaOverlay(GeneratorOverlayHost *host,
							QWidget *canvasContainer,
							QWidget *parent = nullptr);

protected:
	QString generatorTitle() const override { return QStringLiteral("MANDALA"); }
	QString settingsKeyBase() const override { return QStringLiteral("Generators/Mandala/"); }
	int overlayWidth() const override { return 300; }
	QColor accentColor() const override { return QColor(200, 80, 200); }

	void buildForm(QFormLayout *form) override;
	void loadSettings(QSettings &s) override;
	void saveSettings(QSettings &s) override;
	QVector<QPainterPath> generatePreviewPaths() override;
	void commitToCanvas() override;

private:
	QPainterPath buildMandalaPath() const;

	QDoubleSpinBox *radiusSpin_ = nullptr;
	QSpinBox *symmetrySpin_ = nullptr;
	QSpinBox *ringCountSpin_ = nullptr;
	QSpinBox *detailSpin_ = nullptr;
	QSpinBox *seedSpin_ = nullptr;
	QCheckBox *outerBorderCheck_ = nullptr;
};
