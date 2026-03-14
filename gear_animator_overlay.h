// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once
#include "generator_overlay.h"

class QDoubleSpinBox;
class QLabel;
class QPushButton;
class QSlider;
class QSpinBox;
class QTimer;
class GearAnimatorDialog;

class GearAnimatorOverlay : public GeneratorOverlay {
	Q_OBJECT
public:
	explicit GearAnimatorOverlay(GeneratorOverlayHost *host,
								 QWidget *canvasContainer,
								 QWidget *parent = nullptr);
	~GearAnimatorOverlay() override;

protected:
	QString generatorTitle() const override { return QStringLiteral("GEAR ANIMATOR"); }
	QString settingsKeyBase() const override { return QStringLiteral("Generators/GearAnimator/"); }
	int overlayWidth() const override { return 300; }
	int overlayMaxHeight() const override { return 600; }
	QColor accentColor() const override { return QColor(80, 200, 120); }

	void buildForm(QFormLayout *form) override;
	void loadSettings(QSettings &s) override;
	void saveSettings(QSettings &s) override;
	QVector<QPainterPath> generatePreviewPaths() override;
	void commitToCanvas() override;

private slots:
	void onPlayPause();
	void onAnimationTick();
	void onFullEditorClicked();

private:
	void updateStaticPreview();

	QSpinBox *teeth1Spin_ = nullptr;
	QSpinBox *teeth2Spin_ = nullptr;
	QDoubleSpinBox *moduleSpin_ = nullptr;
	QDoubleSpinBox *pressureSpin_ = nullptr;
	QDoubleSpinBox *backlashSpin_ = nullptr;
	QDoubleSpinBox *clearanceSpin_ = nullptr;
	QDoubleSpinBox *kerfSpin_ = nullptr;
	QSpinBox *layersSpin_ = nullptr;

	QSlider *speedSlider_ = nullptr;
	QLabel *speedLabel_ = nullptr;
	QPushButton *playBtn_ = nullptr;

	QTimer *animTimer_ = nullptr;
	double angle1_ = 0.0;
	bool playing_ = false;
};
