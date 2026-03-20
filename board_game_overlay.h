// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once
#include "generator_overlay.h"
class QDoubleSpinBox;
class QSpinBox;
class QComboBox;

class BoardGameOverlay : public GeneratorOverlay {
	Q_OBJECT
public:
	explicit BoardGameOverlay(GeneratorOverlayHost *host, QWidget *canvasContainer, QWidget *parent = nullptr);
	QString generatorTitle() const override { return QStringLiteral("Board Game Kit"); }
	QString settingsKeyBase() const override { return QStringLiteral("gen/boardgame/"); }
protected:
	void buildForm(QFormLayout *form) override;
	void loadSettings(QSettings &s) override;
	void saveSettings(QSettings &s) override;
	QVector<QPainterPath> generatePreviewPaths() override;
	void commitToCanvas() override;
	QColor accentColor() const override { return QColor(180, 120, 60); }
	QString previewId() const override { return QStringLiteral("boardgame"); }
private:
	QComboBox *componentCombo_ = nullptr;
	QDoubleSpinBox *sizeSpin_ = nullptr;
	QSpinBox *countSpin_ = nullptr;
};
