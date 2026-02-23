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
};

} // namespace laserapp
