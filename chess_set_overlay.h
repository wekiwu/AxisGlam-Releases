// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once
#include "generator_overlay.h"
class QDoubleSpinBox;
class QComboBox;
class QCheckBox;

class ChessSetOverlay : public GeneratorOverlay {
	Q_OBJECT
public:
	explicit ChessSetOverlay(GeneratorOverlayHost *host, QWidget *canvasContainer, QWidget *parent = nullptr);
	QString generatorTitle() const override { return QStringLiteral("Chess Set"); }
	QString settingsKeyBase() const override { return QStringLiteral("gen/chess/"); }
protected:
	void buildForm(QFormLayout *form) override;
	void loadSettings(QSettings &s) override;
	void saveSettings(QSettings &s) override;
	QVector<QPainterPath> generatePreviewPaths() override;
	void commitToCanvas() override;
	QColor accentColor() const override { return QColor(80, 70, 60); }
	QString previewId() const override { return QStringLiteral("chess"); }
private:
	QDoubleSpinBox *squareSizeSpin_ = nullptr;
	QComboBox *pieceStyleCombo_ = nullptr;
	QCheckBox *boardCheck_ = nullptr;
};
