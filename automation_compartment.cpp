#include "pch.h"
#include "automation_compartment.h"

#include <QVBoxLayout>
#include <QHBoxLayout>

namespace laserapp {

// ─── Styling constants ──────────────────────────────────────────────────────

static const QColor kAccent(220, 140, 255);

static const char *kSectionStyle =
	"QLabel { color: rgba(220,140,255,0.50); font-size: 8px; font-weight: 700; "
	"letter-spacing: 1px; background: transparent; border: none; padding: 0px; }";

static const char *kInfoStyle =
	"QLabel { color: rgba(200,200,210,0.70); font-size: 9px; "
	"background: transparent; border: none; }";

static const char *kListStyle =
	"QListWidget { background: rgba(0,0,0,0.2); "
	"color: rgba(200,200,210,0.85); border: 1px solid rgba(220,140,255,0.12); "
	"border-radius: 4px; font-size: 9px; } "
	"QListWidget::item { padding: 3px 6px; } "
	"QListWidget::item:selected { background: rgba(220,140,255,0.2); }";

static const char *kBtnStyle =
	"QPushButton { background: rgba(220,140,255,0.15); "
	"color: rgba(220,140,255,0.85); border: 1px solid rgba(220,140,255,0.3); "
	"border-radius: 4px; font-size: 9px; font-weight: 600; padding: 4px 10px; }"
	"QPushButton:hover { background: rgba(220,140,255,0.25); }"
	"QPushButton:disabled { color: rgba(220,140,255,0.3); "
	"border-color: rgba(220,140,255,0.1); }";

static const char *kSpinStyle =
	"QSpinBox { background: rgba(255,255,255,0.06); "
	"color: rgba(200,200,210,0.85); border: 1px solid rgba(220,140,255,0.2); "
	"border-radius: 4px; font-size: 9px; padding: 2px 4px; }";

static const char *kProgressStyle =
	"QProgressBar { background: rgba(255,255,255,0.06); "
	"border: 1px solid rgba(220,140,255,0.15); border-radius: 3px; "
	"height: 10px; text-align: center; font-size: 0px; }"
	"QProgressBar::chunk { background: qlineargradient("
	"x1:0,y1:0,x2:1,y2:0, stop:0 rgba(220,140,255,0.5), "
	"stop:1 rgba(240,180,255,0.7)); border-radius: 2px; }";

static QLabel *makeSectionLabel(const QString &text, QWidget *parent) {
	auto *lbl = new QLabel(text, parent);
	lbl->setStyleSheet(QLatin1String(kSectionStyle));
	return lbl;
}

static QString stageTypeName(PipelineStageType type) {
	switch (type) {
	case PipelineStageType::ConveyorAdvance: return QStringLiteral("Conveyor");
	case PipelineStageType::BarcodeVerify:   return QStringLiteral("Scan");
	case PipelineStageType::JobExecute:      return QStringLiteral("Job");
	case PipelineStageType::CooldownWait:    return QStringLiteral("Wait");
	case PipelineStageType::ConveyorEject:   return QStringLiteral("Eject");
	case PipelineStageType::CustomScript:    return QStringLiteral("Script");
	}
	return QStringLiteral("?");
}

// ─── Construction ───────────────────────────────────────────────────────────

AutomationCompartment::AutomationCompartment(QWidget *parent)
	: CanvasCompartment(parent)
{
	setCompartmentStyle(QStringLiteral("AUTOMATION"), kAccent, 320, 550);
	createContent();
}

void AutomationCompartment::createContent()
{
	auto *layout = contentLayout();
	if (!layout) return;

	setupStageList();
	layout->addSpacing(6);
	setupControls();
	layout->addSpacing(6);
	setupProgress();
	layout->addStretch();
}

// ─── Stage list ─────────────────────────────────────────────────────────────

void AutomationCompartment::setupStageList()
{
	auto *layout = contentLayout();

	layout->addWidget(makeSectionLabel(QStringLiteral("PIPELINE STAGES"), getContentWidget()));
	layout->addSpacing(2);

	stageList_ = new QListWidget(getContentWidget());
	stageList_->setMaximumHeight(120);
	stageList_->setStyleSheet(QLatin1String(kListStyle));
	layout->addWidget(stageList_);
}

void AutomationCompartment::updateStageList()
{
	if (!stageList_ || !pipeline_) return;
	stageList_->clear();

	const auto &stages = pipeline_->config().stages;
	for (int i = 0; i < stages.size(); ++i) {
		const auto &s = stages[i];
		const QString prefix = (i == pipeline_->currentStageIndex() && pipeline_->isRunning())
			? QStringLiteral("> ") : QStringLiteral("  ");
		const QString text = QStringLiteral("%1%2. [%3] %4")
			.arg(prefix)
			.arg(i + 1)
			.arg(stageTypeName(s.type))
			.arg(s.label.isEmpty() ? stageTypeName(s.type) : s.label);
		stageList_->addItem(text);
	}

	if (stages.isEmpty())
		stageList_->addItem(QStringLiteral("  No stages configured"));
}

// ─── Controls ───────────────────────────────────────────────────────────────

void AutomationCompartment::setupControls()
{
	auto *layout = contentLayout();

	layout->addWidget(makeSectionLabel(QStringLiteral("CONTROLS"), getContentWidget()));
	layout->addSpacing(2);

	// Repeat spinner row
	auto *repeatRow = new QHBoxLayout();
	repeatRow->setSpacing(4);
	auto *repeatLabel = new QLabel(QStringLiteral("Repeat:"), getContentWidget());
	repeatLabel->setStyleSheet(QLatin1String(kInfoStyle));
	repeatRow->addWidget(repeatLabel);

	repeatSpin_ = new QSpinBox(getContentWidget());
	repeatSpin_->setRange(0, 99999);
	repeatSpin_->setValue(1);
	repeatSpin_->setSpecialValueText(QStringLiteral("Infinite"));
	repeatSpin_->setStyleSheet(QLatin1String(kSpinStyle));
	repeatSpin_->setFixedWidth(70);
	repeatRow->addWidget(repeatSpin_);
	repeatRow->addStretch();
	layout->addLayout(repeatRow);

	layout->addSpacing(4);

	// Button row
	auto *btnRow = new QHBoxLayout();
	btnRow->setSpacing(4);

	startBtn_ = new QPushButton(QStringLiteral("Start"), getContentWidget());
	startBtn_->setFixedHeight(24);
	startBtn_->setStyleSheet(QLatin1String(kBtnStyle));
	btnRow->addWidget(startBtn_);

	pauseBtn_ = new QPushButton(QStringLiteral("Pause"), getContentWidget());
	pauseBtn_->setFixedHeight(24);
	pauseBtn_->setStyleSheet(QLatin1String(kBtnStyle));
	pauseBtn_->setEnabled(false);
	btnRow->addWidget(pauseBtn_);

	stopBtn_ = new QPushButton(QStringLiteral("Stop"), getContentWidget());
	stopBtn_->setFixedHeight(24);
	stopBtn_->setStyleSheet(QLatin1String(kBtnStyle));
	stopBtn_->setEnabled(false);
	btnRow->addWidget(stopBtn_);

	layout->addLayout(btnRow);

	// Connect buttons (wired in setPipeline)
}

void AutomationCompartment::updateControlStates()
{
	if (!pipeline_) return;

	const bool running = pipeline_->isRunning();
	const bool paused = pipeline_->isPaused();

	startBtn_->setEnabled(!running);
	stopBtn_->setEnabled(running);
	pauseBtn_->setEnabled(running);
	pauseBtn_->setText(paused ? QStringLiteral("Resume") : QStringLiteral("Pause"));
	repeatSpin_->setEnabled(!running);
}

// ─── Progress ───────────────────────────────────────────────────────────────

void AutomationCompartment::setupProgress()
{
	auto *layout = contentLayout();

	layout->addWidget(makeSectionLabel(QStringLiteral("PROGRESS"), getContentWidget()));
	layout->addSpacing(2);

	statusLabel_ = new QLabel(QStringLiteral("Idle"), getContentWidget());
	statusLabel_->setStyleSheet(QLatin1String(kInfoStyle));
	layout->addWidget(statusLabel_);

	progressBar_ = new QProgressBar(getContentWidget());
	progressBar_->setRange(0, 100);
	progressBar_->setValue(0);
	progressBar_->setTextVisible(false);
	progressBar_->setFixedHeight(10);
	progressBar_->setStyleSheet(QLatin1String(kProgressStyle));
	layout->addWidget(progressBar_);

	cycleLabel_ = new QLabel(getContentWidget());
	cycleLabel_->setStyleSheet(QLatin1String(kInfoStyle));
	layout->addWidget(cycleLabel_);
}

// ─── Pipeline connection ────────────────────────────────────────────────────

void AutomationCompartment::setPipeline(AutomationPipeline *pipeline)
{
	pipeline_ = pipeline;
	if (!pipeline_) return;

	// Wire buttons
	connect(startBtn_, &QPushButton::clicked, this, [this]() {
		if (!pipeline_) return;
		auto cfg = pipeline_->config();
		cfg.repeatCount = repeatSpin_->value();
		pipeline_->setConfig(cfg);
		pipeline_->start();
	});
	connect(stopBtn_, &QPushButton::clicked, this, [this]() {
		if (pipeline_) pipeline_->stop();
	});
	connect(pauseBtn_, &QPushButton::clicked, this, [this]() {
		if (!pipeline_) return;
		if (pipeline_->isPaused())
			pipeline_->resume();
		else
			pipeline_->pause();
	});

	// Wire signals
	connect(pipeline_, &AutomationPipeline::stageStarted,
	        this, [this](int index, const QString &label) {
		if (statusLabel_)
			statusLabel_->setText(QStringLiteral("Stage %1: %2").arg(index + 1).arg(label));
		const auto &stages = pipeline_->config().stages;
		if (!stages.isEmpty() && progressBar_) {
			progressBar_->setMaximum(stages.size());
			progressBar_->setValue(index);
		}
		updateStageList();
		updateControlStates();
	});

	connect(pipeline_, &AutomationPipeline::stageCompleted,
	        this, [this](int index) {
		Q_UNUSED(index)
		updateStageList();
	});

	connect(pipeline_, &AutomationPipeline::cycleCompleted,
	        this, [this](int cycle) {
		if (cycleLabel_) {
			const int total = pipeline_->totalCycles();
			if (total > 0)
				cycleLabel_->setText(QStringLiteral("Cycle %1 / %2").arg(cycle).arg(total));
			else
				cycleLabel_->setText(QStringLiteral("Cycle %1 (continuous)").arg(cycle));
		}
	});

	connect(pipeline_, &AutomationPipeline::pipelineFinished,
	        this, [this]() {
		if (statusLabel_)
			statusLabel_->setText(QStringLiteral("Pipeline complete"));
		if (progressBar_)
			progressBar_->setValue(progressBar_->maximum());
		updateControlStates();
		updateStageList();
	});

	connect(pipeline_, &AutomationPipeline::pipelineError,
	        this, [this](const QString &reason) {
		if (statusLabel_)
			statusLabel_->setText(QStringLiteral("Error: %1").arg(reason));
		updateControlStates();
	});

	connect(pipeline_, &AutomationPipeline::pipelinePaused,
	        this, [this]() {
		if (statusLabel_)
			statusLabel_->setText(QStringLiteral("Paused"));
		updateControlStates();
	});

	connect(pipeline_, &AutomationPipeline::pipelineResumed,
	        this, [this]() {
		updateControlStates();
	});

	updateStageList();
	updateControlStates();
}

} // namespace laserapp
