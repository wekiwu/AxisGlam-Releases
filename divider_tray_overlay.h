// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include "generator_overlay.h"

class QDoubleSpinBox;
class QSpinBox;

/**
 * @brief Canvas overlay for the divider tray generator.
 *
 * Generates a flat-pack divider tray/organizer with a configurable
 * grid of compartments using cross-lap interlocking dividers.
 */
class DividerTrayOverlay : public GeneratorOverlay {
	Q_OBJECT
public:
	explicit DividerTrayOverlay(GeneratorOverlayHost *host,
								  QWidget *canvasContainer,
								  QWidget *parent = nullptr);

protected:
	QString generatorTitle() const override { return QStringLiteral("DIVIDER TRAY"); }
	QString settingsKeyBase() const override { return QStringLiteral("Generators/DividerTray/"); }
	int overlayWidth() const override { return 280; }
	QColor accentColor() const override { return QColor(220, 140, 50); }
	QVector<QColor> previewColors() const override;

	void buildForm(QFormLayout *form) override;
	void loadSettings(QSettings &s) override;
	void saveSettings(QSettings &s) override;
	QVector<QPainterPath> generatePreviewPaths() override;
	void commitToCanvas() override;

private:
	void buildAllPaths(QVector<QPainterPath> &outerPaths,
						QVector<QPainterPath> &xDivPaths,
						QVector<QPainterPath> &yDivPaths) const;

	QDoubleSpinBox *trayWidthSpin_ = nullptr;
	QDoubleSpinBox *trayDepthSpin_ = nullptr;
	QDoubleSpinBox *wallHeightSpin_ = nullptr;
	QDoubleSpinBox *thicknessSpin_ = nullptr;
	QSpinBox *columnsSpin_ = nullptr;
	QSpinBox *rowsSpin_ = nullptr;
	QDoubleSpinBox *kerfSpin_ = nullptr;
};
