// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once
#include "generator_overlay.h"
#include "helical_gears.h"

class QComboBox;
class QCheckBox;
class QDoubleSpinBox;
class QLabel;
class QPushButton;
class QSpinBox;
class QTableWidget;

class GearTrainOverlay : public GeneratorOverlay {
	Q_OBJECT
public:
	explicit GearTrainOverlay(GeneratorOverlayHost *host,
							  QWidget *canvasContainer,
							  QWidget *parent = nullptr);

protected:
	QString generatorTitle() const override { return QStringLiteral("GEAR TRAIN SOLVER"); }
	QString settingsKeyBase() const override { return QStringLiteral("Generators/GearTrain/"); }
	int overlayWidth() const override { return 420; }
	int overlayMaxHeight() const override { return 700; }
	QColor accentColor() const override { return QColor(255, 200, 40); }

	void buildForm(QFormLayout *form) override;
	void loadSettings(QSettings &s) override;
	void saveSettings(QSettings &s) override;
	QVector<QPainterPath> generatePreviewPaths() override;
	void commitToCanvas() override;

	void updateLivePreview() override;
	QString previewId() const override { return QString(); }

private slots:
	void onSolveClicked();

private:
	void updatePreviewForRow(int row);

	QDoubleSpinBox *ratioSpin_ = nullptr;
	QSpinBox *minTeethSpin_ = nullptr;
	QSpinBox *maxTeethSpin_ = nullptr;
	QComboBox *stagesCombo_ = nullptr;
	QDoubleSpinBox *moduleOrDpSpin_ = nullptr;
	QDoubleSpinBox *pressureSpin_ = nullptr;
	QDoubleSpinBox *backlashSpin_ = nullptr;
	QDoubleSpinBox *clearanceSpin_ = nullptr;
	QDoubleSpinBox *kerfSpin_ = nullptr;
	QSpinBox *layersSpin_ = nullptr;
	QCheckBox *splitStagesCheck_ = nullptr;

	QTableWidget *solutionsTable_ = nullptr;
	QLabel *infoLabel_ = nullptr;
	QPushButton *solveBtn_ = nullptr;

	QVector<helical_gears::GearTrainSolution> solutions_;
	bool useInches_ = false;
	double unitToMm_ = 1.0;
};
