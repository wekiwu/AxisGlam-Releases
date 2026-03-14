// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "automation_compartment.h"

#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QDialog>
#include <QFormLayout>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QJsonDocument>
#include <QJsonArray>
#include <QJsonObject>
#include <QFile>
#include <QMessageBox>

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

	// Restore persisted settings
	{
		QSettings settings;
		settings.beginGroup(QStringLiteral("AutomationCompartment"));
		if (repeatSpin_) repeatSpin_->setValue(settings.value(QStringLiteral("repeatCount"), 1).toInt());
		if (pipelineNameEdit_) pipelineNameEdit_->setText(settings.value(QStringLiteral("pipelineName")).toString());
		settings.endGroup();
	}

	// Persist on change
	connect(repeatSpin_, QOverload<int>::of(&QSpinBox::valueChanged), this, [](int val) {
		QSettings s;
		s.setValue(QStringLiteral("AutomationCompartment/repeatCount"), val);
	});
	connect(pipelineNameEdit_, &QLineEdit::textChanged, this, [](const QString &text) {
		QSettings s;
		s.setValue(QStringLiteral("AutomationCompartment/pipelineName"), text);
	});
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

	connect(stageList_, &QListWidget::itemDoubleClicked, this, [this](QListWidgetItem *item) {
		int row = stageList_->row(item);
		onEditStage(row);
	});

	auto *stageBtnRow = new QHBoxLayout();
	stageBtnRow->setSpacing(3);

	addStageBtn_ = new QPushButton(QStringLiteral("+"), getContentWidget());
	addStageBtn_->setFixedSize(24, 24);
	addStageBtn_->setStyleSheet(QLatin1String(kBtnStyle));
	addStageBtn_->setToolTip(QStringLiteral("Add a new pipeline stage"));
	connect(addStageBtn_, &QPushButton::clicked, this, &AutomationCompartment::onAddStage);
	stageBtnRow->addWidget(addStageBtn_);

	removeStageBtn_ = new QPushButton(QStringLiteral("\u2212"), getContentWidget());
	removeStageBtn_->setFixedSize(24, 24);
	removeStageBtn_->setStyleSheet(QLatin1String(kBtnStyle));
	removeStageBtn_->setToolTip(QStringLiteral("Remove selected stage"));
	connect(removeStageBtn_, &QPushButton::clicked, this, &AutomationCompartment::onRemoveStage);
	stageBtnRow->addWidget(removeStageBtn_);

	moveUpBtn_ = new QPushButton(QStringLiteral("\u25B2"), getContentWidget());
	moveUpBtn_->setFixedSize(24, 24);
	moveUpBtn_->setStyleSheet(QLatin1String(kBtnStyle));
	moveUpBtn_->setToolTip(QStringLiteral("Move stage up in execution order"));
	connect(moveUpBtn_, &QPushButton::clicked, this, &AutomationCompartment::onMoveStageUp);
	stageBtnRow->addWidget(moveUpBtn_);

	moveDownBtn_ = new QPushButton(QStringLiteral("\u25BC"), getContentWidget());
	moveDownBtn_->setFixedSize(24, 24);
	moveDownBtn_->setStyleSheet(QLatin1String(kBtnStyle));
	moveDownBtn_->setToolTip(QStringLiteral("Move stage down in execution order"));
	connect(moveDownBtn_, &QPushButton::clicked, this, &AutomationCompartment::onMoveStageDown);
	stageBtnRow->addWidget(moveDownBtn_);

	stageBtnRow->addStretch();
	layout->addLayout(stageBtnRow);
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
		const QString text = QStringLiteral("%1%2. [%3] %4 \u2014 %5s")
			.arg(prefix)
			.arg(i + 1)
			.arg(stageTypeName(s.type))
			.arg(s.label.isEmpty() ? stageTypeName(s.type) : s.label)
			.arg(s.durationMs / 1000);
		stageList_->addItem(text);
	}

	if (stages.isEmpty())
		stageList_->addItem(QStringLiteral("  No stages configured"));
}

// ─── Controls ───────────────────────────────────────────────────────────────

void AutomationCompartment::setupControls()
{
	auto *layout = contentLayout();

	layout->addWidget(makeSectionLabel(QStringLiteral("PIPELINE"), getContentWidget()));
	layout->addSpacing(2);

	// Pipeline name
	auto *nameRow = new QHBoxLayout();
	nameRow->setSpacing(4);
	auto *nameLabel = new QLabel(QStringLiteral("Name:"), getContentWidget());
	nameLabel->setStyleSheet(QLatin1String(kInfoStyle));
	nameRow->addWidget(nameLabel);

	pipelineNameEdit_ = new QLineEdit(getContentWidget());
	pipelineNameEdit_->setPlaceholderText(QStringLiteral("Pipeline name..."));
	pipelineNameEdit_->setStyleSheet(
		QStringLiteral("QLineEdit { background: rgba(255,255,255,0.06); "
		"color: rgba(200,200,210,0.85); border: 1px solid rgba(220,140,255,0.2); "
		"border-radius: 4px; font-size: 9px; padding: 3px 6px; }"));
	pipelineNameEdit_->setToolTip(QStringLiteral("Name for this automation pipeline"));
	nameRow->addWidget(pipelineNameEdit_, 1);
	layout->addLayout(nameRow);

	// Save/Load
	auto *ioRow = new QHBoxLayout();
	ioRow->setSpacing(4);

	savePipelineBtn_ = new QPushButton(QStringLiteral("Save"), getContentWidget());
	savePipelineBtn_->setFixedHeight(22);
	savePipelineBtn_->setStyleSheet(QLatin1String(kBtnStyle));
	savePipelineBtn_->setToolTip(QStringLiteral("Save pipeline configuration to JSON file"));
	connect(savePipelineBtn_, &QPushButton::clicked, this, &AutomationCompartment::onSavePipeline);
	ioRow->addWidget(savePipelineBtn_);

	loadPipelineBtn_ = new QPushButton(QStringLiteral("Load"), getContentWidget());
	loadPipelineBtn_->setFixedHeight(22);
	loadPipelineBtn_->setStyleSheet(QLatin1String(kBtnStyle));
	loadPipelineBtn_->setToolTip(QStringLiteral("Load pipeline configuration from JSON file"));
	connect(loadPipelineBtn_, &QPushButton::clicked, this, &AutomationCompartment::onLoadPipeline);
	ioRow->addWidget(loadPipelineBtn_);

	ioRow->addStretch();
	layout->addLayout(ioRow);

	layout->addSpacing(4);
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
	repeatSpin_->setToolTip(QStringLiteral("Number of pipeline cycles (0 = infinite)"));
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
	startBtn_->setToolTip(QStringLiteral("Start pipeline execution"));
	btnRow->addWidget(startBtn_);

	pauseBtn_ = new QPushButton(QStringLiteral("Pause"), getContentWidget());
	pauseBtn_->setFixedHeight(24);
	pauseBtn_->setStyleSheet(QLatin1String(kBtnStyle));
	pauseBtn_->setToolTip(QStringLiteral("Pause/resume pipeline"));
	pauseBtn_->setEnabled(false);
	btnRow->addWidget(pauseBtn_);

	stopBtn_ = new QPushButton(QStringLiteral("Stop"), getContentWidget());
	stopBtn_->setFixedHeight(24);
	stopBtn_->setStyleSheet(QLatin1String(kBtnStyle));
	stopBtn_->setToolTip(QStringLiteral("Stop pipeline execution"));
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

	elapsedLabel_ = new QLabel(QStringLiteral("Elapsed: \u2014"), getContentWidget());
	elapsedLabel_->setStyleSheet(QLatin1String(kInfoStyle));
	layout->addWidget(elapsedLabel_);

	elapsedTimer_ = new QTimer(this);
	elapsedTimer_->setInterval(1000);
	connect(elapsedTimer_, &QTimer::timeout, this, [this]() {
		if (pipelineStartTime_.isNull()) return;
		const qint64 sec = pipelineStartTime_.secsTo(QDateTime::currentDateTime());
		elapsedLabel_->setText(QStringLiteral("Elapsed: %1:%2:%3")
			.arg(sec / 3600, 2, 10, QChar('0'))
			.arg((sec % 3600) / 60, 2, 10, QChar('0'))
			.arg(sec % 60, 2, 10, QChar('0')));
	});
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
		pipelineStartTime_ = QDateTime::currentDateTime();
		if (elapsedLabel_) elapsedLabel_->setText(QStringLiteral("Elapsed: 00:00:00"));
		if (elapsedTimer_) elapsedTimer_->start();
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
		if (elapsedTimer_) elapsedTimer_->stop();
		updateControlStates();
		updateStageList();
	});

	connect(pipeline_, &AutomationPipeline::pipelineError,
	        this, [this](const QString &reason) {
		if (statusLabel_)
			statusLabel_->setText(QStringLiteral("Error: %1").arg(reason));
		if (elapsedTimer_) elapsedTimer_->stop();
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

void AutomationCompartment::onAddStage()
{
	if (!pipeline_) return;

	QDialog dlg(this);
	dlg.setWindowTitle(QStringLiteral("Add Pipeline Stage"));
	dlg.setMinimumWidth(320);
	dlg.setStyleSheet(QStringLiteral(
		"QDialog { background: #2b2b3d; color: #ddd; }"
		"QLabel { color: #ccc; }"
		"QLineEdit, QSpinBox, QComboBox { background: #363649; color: #ddd; "
		"border: 1px solid rgba(220,140,255,0.25); border-radius: 3px; padding: 3px; }"));
	auto *form = new QFormLayout(&dlg);

	auto *typeCombo = new QComboBox();
	typeCombo->addItem(QStringLiteral("Conveyor Advance"), static_cast<int>(PipelineStageType::ConveyorAdvance));
	typeCombo->addItem(QStringLiteral("Barcode Verify"), static_cast<int>(PipelineStageType::BarcodeVerify));
	typeCombo->addItem(QStringLiteral("Job Execute"), static_cast<int>(PipelineStageType::JobExecute));
	typeCombo->addItem(QStringLiteral("Cooldown Wait"), static_cast<int>(PipelineStageType::CooldownWait));
	typeCombo->addItem(QStringLiteral("Conveyor Eject"), static_cast<int>(PipelineStageType::ConveyorEject));
	typeCombo->addItem(QStringLiteral("Custom Script"), static_cast<int>(PipelineStageType::CustomScript));
	form->addRow(QStringLiteral("Type:"), typeCombo);

	auto *labelEdit = new QLineEdit();
	form->addRow(QStringLiteral("Label:"), labelEdit);

	auto *durationSpin = new QSpinBox();
	durationSpin->setRange(0, 600000);
	durationSpin->setSuffix(QStringLiteral(" ms"));
	durationSpin->setValue(5000);
	form->addRow(QStringLiteral("Duration:"), durationSpin);

	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
	connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
	connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
	form->addRow(buttons);

	if (dlg.exec() != QDialog::Accepted) return;

	PipelineStage stage;
	stage.type = static_cast<PipelineStageType>(typeCombo->currentData().toInt());
	stage.label = labelEdit->text();
	stage.durationMs = durationSpin->value();

	auto cfg = pipeline_->config();
	cfg.stages.append(stage);
	pipeline_->setConfig(cfg);
	updateStageList();
}

void AutomationCompartment::onEditStage(int index)
{
	if (!pipeline_) return;
	auto cfg = pipeline_->config();
	if (index < 0 || index >= cfg.stages.size()) return;

	const auto &existing = cfg.stages[index];

	QDialog dlg(this);
	dlg.setWindowTitle(QStringLiteral("Edit Pipeline Stage"));
	dlg.setMinimumWidth(320);
	dlg.setStyleSheet(QStringLiteral(
		"QDialog { background: #2b2b3d; color: #ddd; }"
		"QLabel { color: #ccc; }"
		"QLineEdit, QSpinBox, QComboBox { background: #363649; color: #ddd; "
		"border: 1px solid rgba(220,140,255,0.25); border-radius: 3px; padding: 3px; }"));
	auto *form = new QFormLayout(&dlg);

	auto *typeCombo = new QComboBox();
	typeCombo->addItem(QStringLiteral("Conveyor Advance"), static_cast<int>(PipelineStageType::ConveyorAdvance));
	typeCombo->addItem(QStringLiteral("Barcode Verify"), static_cast<int>(PipelineStageType::BarcodeVerify));
	typeCombo->addItem(QStringLiteral("Job Execute"), static_cast<int>(PipelineStageType::JobExecute));
	typeCombo->addItem(QStringLiteral("Cooldown Wait"), static_cast<int>(PipelineStageType::CooldownWait));
	typeCombo->addItem(QStringLiteral("Conveyor Eject"), static_cast<int>(PipelineStageType::ConveyorEject));
	typeCombo->addItem(QStringLiteral("Custom Script"), static_cast<int>(PipelineStageType::CustomScript));
	for (int i = 0; i < typeCombo->count(); ++i) {
		if (typeCombo->itemData(i).toInt() == static_cast<int>(existing.type)) {
			typeCombo->setCurrentIndex(i);
			break;
		}
	}
	form->addRow(QStringLiteral("Type:"), typeCombo);

	auto *labelEdit = new QLineEdit();
	labelEdit->setText(existing.label);
	form->addRow(QStringLiteral("Label:"), labelEdit);

	auto *durationSpin = new QSpinBox();
	durationSpin->setRange(0, 600000);
	durationSpin->setSuffix(QStringLiteral(" ms"));
	durationSpin->setValue(existing.durationMs);
	form->addRow(QStringLiteral("Duration:"), durationSpin);

	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
	connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
	connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
	form->addRow(buttons);

	if (dlg.exec() != QDialog::Accepted) return;

	PipelineStage stage;
	stage.type = static_cast<PipelineStageType>(typeCombo->currentData().toInt());
	stage.label = labelEdit->text();
	stage.durationMs = durationSpin->value();
	stage.gcode = existing.gcode;
	stage.expectedBarcode = existing.expectedBarcode;
	stage.script = existing.script;
	stage.scriptDeviceIndex = existing.scriptDeviceIndex;

	cfg.stages[index] = stage;
	pipeline_->setConfig(cfg);
	updateStageList();
}

void AutomationCompartment::onRemoveStage()
{
	if (!pipeline_ || !stageList_) return;
	const int row = stageList_->currentRow();
	if (row < 0) return;

	auto answer = QMessageBox::question(this, QStringLiteral("Remove Stage"),
		QStringLiteral("Remove this pipeline stage?"),
		QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
	if (answer != QMessageBox::Yes) return;

	auto cfg = pipeline_->config();
	if (row >= cfg.stages.size()) return;
	cfg.stages.removeAt(row);
	pipeline_->setConfig(cfg);
	updateStageList();
}

void AutomationCompartment::onMoveStageUp()
{
	if (!pipeline_ || !stageList_) return;
	const int row = stageList_->currentRow();
	if (row <= 0) return;

	auto cfg = pipeline_->config();
	if (row >= cfg.stages.size()) return;
	cfg.stages.swapItemsAt(row, row - 1);
	pipeline_->setConfig(cfg);
	updateStageList();
	stageList_->setCurrentRow(row - 1);
}

void AutomationCompartment::onMoveStageDown()
{
	if (!pipeline_ || !stageList_) return;
	const int row = stageList_->currentRow();
	if (row < 0) return;

	auto cfg = pipeline_->config();
	if (row >= cfg.stages.size() - 1) return;
	cfg.stages.swapItemsAt(row, row + 1);
	pipeline_->setConfig(cfg);
	updateStageList();
	stageList_->setCurrentRow(row + 1);
}

void AutomationCompartment::onSavePipeline()
{
	if (!pipeline_) return;

	const QString path = QFileDialog::getSaveFileName(this,
		QStringLiteral("Save Pipeline"),
		QStringLiteral("pipeline.json"),
		QStringLiteral("JSON Files (*.json)"));
	if (path.isEmpty()) return;

	auto cfg = pipeline_->config();
	if (pipelineNameEdit_)
		cfg.name = pipelineNameEdit_->text();

	QJsonArray stagesArr;
	for (const auto &s : cfg.stages) {
		QJsonObject sObj;
		sObj[QStringLiteral("type")] = static_cast<int>(s.type);
		sObj[QStringLiteral("label")] = s.label;
		sObj[QStringLiteral("durationMs")] = s.durationMs;
		sObj[QStringLiteral("gcode")] = s.gcode;
		sObj[QStringLiteral("expectedBarcode")] = s.expectedBarcode;
		sObj[QStringLiteral("script")] = s.script;
		stagesArr.append(sObj);
	}

	QJsonObject root;
	root[QStringLiteral("name")] = cfg.name;
	root[QStringLiteral("repeatCount")] = cfg.repeatCount;
	root[QStringLiteral("stages")] = stagesArr;

	QFile f(path);
	if (f.open(QIODevice::WriteOnly)) {
		f.write(QJsonDocument(root).toJson(QJsonDocument::Indented));
		f.close();
		if (statusLabel_)
			statusLabel_->setText(QStringLiteral("Pipeline saved to %1").arg(QFileInfo(path).fileName()));
	} else {
		QMessageBox::warning(this, QStringLiteral("Save Failed"),
			QStringLiteral("Could not write pipeline file."));
	}
}

void AutomationCompartment::onLoadPipeline()
{
	if (!pipeline_) return;

	// Warn if there are existing stages
	if (!pipeline_->config().stages.isEmpty()) {
		auto answer = QMessageBox::question(this, QStringLiteral("Load Pipeline"),
			QStringLiteral("Loading will replace the current pipeline stages. Continue?"),
			QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
		if (answer != QMessageBox::Yes) return;
	}

	const QString path = QFileDialog::getOpenFileName(this,
		QStringLiteral("Load Pipeline"),
		{}, QStringLiteral("JSON Files (*.json)"));
	if (path.isEmpty()) return;

	QFile f(path);
	if (!f.open(QIODevice::ReadOnly)) return;

	const auto data = f.readAll();
	f.close();
	const auto doc = QJsonDocument::fromJson(data);
	if (doc.isNull() || !doc.isObject()) {
		QMessageBox::warning(this, QStringLiteral("Load Failed"),
			QStringLiteral("Invalid pipeline file format."));
		return;
	}
	const auto root = doc.object();

	PipelineConfig cfg;
	cfg.name = root[QStringLiteral("name")].toString();
	cfg.repeatCount = root[QStringLiteral("repeatCount")].toInt(1);

	const auto stagesArr = root[QStringLiteral("stages")].toArray();
	for (const auto &val : stagesArr) {
		const auto sObj = val.toObject();
		PipelineStage s;
		s.type = static_cast<PipelineStageType>(sObj[QStringLiteral("type")].toInt());
		s.label = sObj[QStringLiteral("label")].toString();
		s.durationMs = sObj[QStringLiteral("durationMs")].toInt();
		s.gcode = sObj[QStringLiteral("gcode")].toString();
		s.expectedBarcode = sObj[QStringLiteral("expectedBarcode")].toString();
		s.script = sObj[QStringLiteral("script")].toString();
		cfg.stages.append(s);
	}

	pipeline_->setConfig(cfg);
	if (pipelineNameEdit_)
		pipelineNameEdit_->setText(cfg.name);
	if (repeatSpin_)
		repeatSpin_->setValue(cfg.repeatCount);
	updateStageList();
}

} // namespace laserapp
