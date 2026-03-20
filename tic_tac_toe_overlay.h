// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once
#include "generator_overlay.h"
class QDoubleSpinBox;
class QComboBox;

class TicTacToeOverlay : public GeneratorOverlay {
	Q_OBJECT
public:
	explicit TicTacToeOverlay(GeneratorOverlayHost *host, QWidget *canvasContainer, QWidget *parent = nullptr);
	QString generatorTitle() const override { return QStringLiteral("Tic-Tac-Toe"); }
	QString settingsKeyBase() const override { return QStringLiteral("gen/tictactoe/"); }
protected:
	void buildForm(QFormLayout *form) override;
	void loadSettings(QSettings &s) override;
	void saveSettings(QSettings &s) override;
	QVector<QPainterPath> generatePreviewPaths() override;
	void commitToCanvas() override;
	QColor accentColor() const override { return QColor(100, 160, 100); }
	QString previewId() const override { return QStringLiteral("tictactoe"); }
private:
	QDoubleSpinBox *sizeSpin_ = nullptr;
	QComboBox *styleCombo_ = nullptr;
};
