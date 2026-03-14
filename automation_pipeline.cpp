// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "automation_pipeline.h"
#include "machine_session.h"
#include "conveyor_controller.h"
#include "barcode_scanner.h"
#include "aux_script_engine.h"

#include <QTimer>
#include <QRegularExpression>

namespace laserapp {

AutomationPipeline::AutomationPipeline(QObject *parent)
	: QObject(parent)
{
}

void AutomationPipeline::setSession(MachineSession *session)
{
	session_ = session;
}

void AutomationPipeline::setConveyor(ConveyorController *conveyor)
{
	conveyor_ = conveyor;
}

void AutomationPipeline::setScanner(BarcodeScanner *scanner)
{
	scanner_ = scanner;
}

void AutomationPipeline::setScriptEngine(AuxScriptEngine *engine)
{
	scriptEngine_ = engine;
}

void AutomationPipeline::setConfig(const PipelineConfig &config)
{
	config_ = config;
}

// ---------------------------------------------------------------------------
// Control
// ---------------------------------------------------------------------------

bool AutomationPipeline::start()
{
	if (running_) return false;
	if (config_.stages.isEmpty()) {
		emit pipelineError(QStringLiteral("No stages configured"));
		return false;
	}

	running_ = true;
	paused_ = false;
	currentStage_ = 0;
	completedCycles_ = 0;
	executeStage(0);
	return true;
}

void AutomationPipeline::stop()
{
	running_ = false;
	paused_ = false;
	currentStage_ = -1;
	emit pipelineFinished();
}

void AutomationPipeline::pause()
{
	if (!running_ || paused_) return;
	paused_ = true;
	emit pipelinePaused();
}

void AutomationPipeline::resume()
{
	if (!running_ || !paused_) return;
	paused_ = false;
	emit pipelineResumed();
	// Re-run current stage (it will check paused_ before executing)
	if (currentStage_ >= 0 && currentStage_ < config_.stages.size())
		executeStage(currentStage_);
}

// ---------------------------------------------------------------------------
// Stage execution
// ---------------------------------------------------------------------------

void AutomationPipeline::executeStage(int index)
{
	if (!running_ || paused_) return;
	if (index < 0 || index >= config_.stages.size()) return;

	currentStage_ = index;
	const auto &stage = config_.stages[index];
	emit stageStarted(index, stage.label);

	switch (stage.type) {
	case PipelineStageType::ConveyorAdvance:
		executeConveyorAdvance(stage);
		break;
	case PipelineStageType::BarcodeVerify:
		executeBarcodeVerify(stage);
		break;
	case PipelineStageType::JobExecute:
		executeJobRun(stage);
		break;
	case PipelineStageType::CooldownWait:
		executeCooldownWait(stage);
		break;
	case PipelineStageType::ConveyorEject:
		executeConveyorEject(stage);
		break;
	case PipelineStageType::CustomScript:
		executeCustomScript(stage);
		break;
	}
}

void AutomationPipeline::onStageComplete()
{
	if (!running_) return;
	emit stageCompleted(currentStage_);
	advanceToNextStage();
}

void AutomationPipeline::advanceToNextStage()
{
	if (!running_) return;

	const int nextStage = currentStage_ + 1;

	if (nextStage >= config_.stages.size()) {
		// Cycle complete
		completedCycles_++;
		emit cycleCompleted(completedCycles_);

		// Check if we should repeat
		if (config_.repeatCount > 0 && completedCycles_ >= config_.repeatCount) {
			running_ = false;
			currentStage_ = -1;
			emit pipelineFinished();
			return;
		}

		// Start next cycle from stage 0
		currentStage_ = 0;
		executeStage(0);
	} else {
		executeStage(nextStage);
	}
}

// ---------------------------------------------------------------------------
// Stage implementations
// ---------------------------------------------------------------------------

void AutomationPipeline::executeConveyorAdvance(const PipelineStage &stage)
{
	if (!conveyor_) {
		emit pipelineError(QStringLiteral("No conveyor configured for ConveyorAdvance stage"));
		stop();
		return;
	}

	auto conn = std::make_shared<QMetaObject::Connection>();
	*conn = connect(conveyor_, &ConveyorController::advanceComplete,
	                this, [this, conn]() {
		disconnect(*conn);
		onStageComplete();
	});

	if (!conveyor_->advanceForDuration(stage.durationMs)) {
		disconnect(*conn);
		emit pipelineError(QStringLiteral("Failed to start conveyor advance"));
		stop();
	}
}

void AutomationPipeline::executeBarcodeVerify(const PipelineStage &stage)
{
	if (!scanner_) {
		emit pipelineError(QStringLiteral("No barcode scanner configured for BarcodeVerify stage"));
		stop();
		return;
	}

	auto conn = std::make_shared<QMetaObject::Connection>();
	*conn = connect(scanner_, &BarcodeScanner::barcodeScanned,
	                this, [this, conn, expected = stage.expectedBarcode](const QString &barcode) {
		disconnect(*conn);

		if (expected.isEmpty()) {
			// Any barcode is valid
			onStageComplete();
			return;
		}

		// Try regex match
		QRegularExpression re(expected);
		if (re.isValid() && re.match(barcode).hasMatch()) {
			onStageComplete();
		} else if (barcode == expected) {
			onStageComplete();
		} else {
			emit pipelineError(QStringLiteral("Barcode mismatch: got '%1', expected '%2'")
				.arg(barcode, expected));
			stop();
		}
	});

	// Timeout: if no barcode received within 30 seconds, fail
	auto *timeout = new QTimer(this);
	timeout->setSingleShot(true);
	connect(timeout, &QTimer::timeout, this, [this, conn, timeout]() {
		disconnect(*conn);
		timeout->deleteLater();
		emit pipelineError(QStringLiteral("Barcode scan timeout"));
		stop();
	});
	timeout->start(30000);
}

void AutomationPipeline::executeJobRun(const PipelineStage &stage)
{
	if (!session_) {
		emit pipelineError(QStringLiteral("No machine session configured for JobExecute stage"));
		stop();
		return;
	}

	QueuedJob job;
	job.id = QStringLiteral("auto_%1_%2").arg(completedCycles_).arg(currentStage_);
	job.name = stage.label.isEmpty() ? QStringLiteral("Pipeline Job") : stage.label;
	job.gcode = stage.gcode;
	job.totalLines = stage.gcode.count(QLatin1Char('\n')) + 1;

	auto conn = std::make_shared<QMetaObject::Connection>();
	*conn = connect(session_, &MachineSession::jobFinished,
	                this, [this, conn](bool success, const QString &msg) {
		disconnect(*conn);
		if (success) {
			onStageComplete();
		} else {
			emit pipelineError(QStringLiteral("Job failed: %1").arg(msg));
			stop();
		}
	});

	session_->enqueueJob(job);
	if (!session_->isQueueRunning())
		session_->startQueue();
}

void AutomationPipeline::executeCooldownWait(const PipelineStage &stage)
{
	QTimer::singleShot(stage.durationMs, this, [this]() {
		if (running_ && !paused_)
			onStageComplete();
	});
}

void AutomationPipeline::executeConveyorEject(const PipelineStage &stage)
{
	// Same as ConveyorAdvance but semantically for ejecting
	executeConveyorAdvance(stage);
}

void AutomationPipeline::executeCustomScript(const PipelineStage &stage)
{
	if (!scriptEngine_) {
		emit pipelineError(QStringLiteral("No script engine configured for CustomScript stage"));
		stop();
		return;
	}

	auto conn = std::make_shared<QMetaObject::Connection>();
	*conn = connect(scriptEngine_, &AuxScriptEngine::scriptFinished,
	                this, [this, conn](bool success, const QString &error) {
		disconnect(*conn);
		if (success) {
			onStageComplete();
		} else {
			emit pipelineError(QStringLiteral("Script failed: %1").arg(error));
			stop();
		}
	});

	scriptEngine_->runScript(stage.script, stage.scriptDeviceIndex);
}

} // namespace laserapp
