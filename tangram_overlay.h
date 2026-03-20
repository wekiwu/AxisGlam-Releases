// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once
#include "generator_overlay.h"
class QDoubleSpinBox;
class QCheckBox;

class TangramOverlay : public GeneratorOverlay {
	Q_OBJECT
public:
	explicit TangramOverlay(GeneratorOverlayHost *host, QWidget *canvasContainer, QWidget *parent = nullptr);
	QString generatorTitle() const override { return QStringLiteral("Tangram"); }
	QString settingsKeyBase() const override { return QStringLiteral("gen/tangram/"); }
protected:
	void buildForm(QFormLayout *form) override;
	void loadSettings(QSettings &s) override;
	void saveSettings(QSettings &s) override;
	QVector<QPainterPath> generatePreviewPaths() override;
	void commitToCanvas() override;
	QColor accentColor() const override { return QColor(200, 80, 80); }
	QString previewId() const override { return QStringLiteral("tangram"); }
private:
	QDoubleSpinBox *sizeSpin_ = nullptr;
	QCheckBox *frameCheck_ = nullptr;
};
