// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include "generator_overlay.h"

#include <QComboBox>
#include <QDoubleSpinBox>
#include <QSpinBox>
#include <QTableWidget>

class OrnamentOverlay : public GeneratorOverlay {
	Q_OBJECT
public:
	explicit OrnamentOverlay(GeneratorOverlayHost *host,
							 QWidget *canvasContainer,
							 QWidget *parent = nullptr);

protected:
	QString generatorTitle() const override { return QStringLiteral("ORNAMENT"); }
	QString settingsKeyBase() const override { return QStringLiteral("Generators/Ornament/"); }
	int overlayWidth() const override { return 320; }
	int overlayMaxHeight() const override { return 600; }
	QColor accentColor() const override { return QColor(180, 60, 60); }

	void buildForm(QFormLayout *form) override;
	void loadSettings(QSettings &s) override;
	void saveSettings(QSettings &s) override;
	QVector<QPainterPath> generatePreviewPaths() override;
	void commitToCanvas() override;

private:
	void rebuildLayerTable();

	QComboBox *typeCombo_ = nullptr;
	QDoubleSpinBox *wSpin_ = nullptr;
	QDoubleSpinBox *hSpin_ = nullptr;
	QDoubleSpinBox *holeSpin_ = nullptr;
	QDoubleSpinBox *holeInsetSpin_ = nullptr;
	QDoubleSpinBox *kerfSpin_ = nullptr;
	QSpinBox *layersSpin_ = nullptr;
	QTableWidget *layerTable_ = nullptr;
};
