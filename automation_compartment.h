// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once
// automation_compartment.h — CanvasCompartment for configuring and monitoring
// multi-step automation pipelines.

#include "canvas_compartment.h"
#include "automation_pipeline.h"

#include <QLabel>
#include <QListWidget>
#include <QProgressBar>
#include <QPushButton>
#include <QSpinBox>
#include <QLineEdit>
#include <QTimer>
#include <QDateTime>

namespace laserapp {

class AutomationPipeline;

class AutomationCompartment : public CanvasCompartment {
	Q_OBJECT
public:
	explicit AutomationCompartment(QWidget *parent = nullptr);

	void setPipeline(AutomationPipeline *pipeline);

protected:
	void createContent() override;

private:
	void setupStageList();
	void setupControls();
	void setupProgress();

	void updateStageList();
	void updateControlStates();

	void onAddStage();
	void onRemoveStage();
	void onMoveStageUp();
	void onMoveStageDown();
	void onSavePipeline();
	void onLoadPipeline();
	void onEditStage(int index);

	AutomationPipeline *pipeline_ = nullptr;

	// Stage list
	QListWidget *stageList_ = nullptr;

	// Controls
	QPushButton *startBtn_ = nullptr;
	QPushButton *stopBtn_ = nullptr;
	QPushButton *pauseBtn_ = nullptr;
	QSpinBox *repeatSpin_ = nullptr;

	// Progress
	QLabel *statusLabel_ = nullptr;
	QLabel *cycleLabel_ = nullptr;
	QProgressBar *progressBar_ = nullptr;
	QLabel *elapsedLabel_ = nullptr;
	QTimer *elapsedTimer_ = nullptr;
	QDateTime pipelineStartTime_;

	// Stage management
	QPushButton *addStageBtn_ = nullptr;
	QPushButton *removeStageBtn_ = nullptr;
	QPushButton *moveUpBtn_ = nullptr;
	QPushButton *moveDownBtn_ = nullptr;
	QLineEdit *pipelineNameEdit_ = nullptr;
	QPushButton *savePipelineBtn_ = nullptr;
	QPushButton *loadPipelineBtn_ = nullptr;
};

} // namespace laserapp
