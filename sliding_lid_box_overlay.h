// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include "generator_overlay.h"

class QDoubleSpinBox;
class QSpinBox;

class SlidingLidBoxOverlay : public GeneratorOverlay {
	Q_OBJECT
public:
	explicit SlidingLidBoxOverlay(GeneratorOverlayHost *host,
								  QWidget *canvasContainer,
								  QWidget *parent = nullptr);

protected:
	QString generatorTitle() const override { return QStringLiteral("SLIDING LID BOX"); }
	QString settingsKeyBase() const override { return QStringLiteral("Generators/SlidingLidBox/"); }
	QColor accentColor() const override { return QColor(180, 130, 70); }
	QVector<QColor> previewColors() const override;

	void buildForm(QFormLayout *form) override;
	void loadSettings(QSettings &s) override;
	void saveSettings(QSettings &s) override;
	QVector<QPainterPath> generatePreviewPaths() override;
	void commitToCanvas() override;

private:
	void buildAllPieces(QVector<QPainterPath> &pieces) const;

	QDoubleSpinBox *widthSpin_ = nullptr;
	QDoubleSpinBox *depthSpin_ = nullptr;
	QDoubleSpinBox *heightSpin_ = nullptr;
	QDoubleSpinBox *thicknessSpin_ = nullptr;
	QDoubleSpinBox *lidThicknessSpin_ = nullptr;
	QSpinBox *fingerCountSpin_ = nullptr;
	QDoubleSpinBox *kerfSpin_ = nullptr;
};
