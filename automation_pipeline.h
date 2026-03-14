// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once
// automation_pipeline.h — Multi-step production automation orchestrator.
//
// Chains stages like ConveyorAdvance → BarcodeVerify → JobExecute →
// CooldownWait → ConveyorEject → repeat, enabling lights-out manufacturing.

#include <QObject>
#include <QString>
#include <QVector>

class AuxScriptEngine;

namespace laserapp {

class MachineSession;
class ConveyorController;
class BarcodeScanner;

// ---------------------------------------------------------------------------
// Pipeline stage types
// ---------------------------------------------------------------------------

enum class PipelineStageType {
	ConveyorAdvance,    // Move conveyor for a set duration
	BarcodeVerify,      // Scan and verify a barcode matches expected pattern
	JobExecute,         // Run G-code on the bound machine session
	CooldownWait,       // Wait a fixed duration (material cooling, etc.)
	ConveyorEject,      // Advance conveyor to eject finished workpiece
	CustomScript,       // Run an AuxScript
	RobotFetch,         // Robot picks up material from a station
	RobotDeliver,       // Robot delivers material to a station
	DroneTransport,     // Drone carries material between stations
	AIDecision,         // AI planner evaluates and dispatches
};

struct PipelineStage {
	PipelineStageType type = PipelineStageType::JobExecute;
	QString label;                  // User-visible name
	int durationMs = 0;             // For ConveyorAdvance, CooldownWait, ConveyorEject
	QString gcode;                  // For JobExecute
	QString expectedBarcode;        // For BarcodeVerify (regex or exact match)
	QString script;                 // For CustomScript
	int scriptDeviceIndex = 0;      // Which aux device to run the script on

	// Transport stage fields
	QString sourceStationId;        // For RobotFetch, DroneTransport
	QString destStationId;          // For RobotDeliver, DroneTransport
	QString preferredUnitId;        // Optional: specific unit preference
	int timeoutMs = 120000;         // Max wait for transport completion
};

struct PipelineConfig {
	QString name;
	QVector<PipelineStage> stages;
	int repeatCount = 1;            // 0 = infinite until stopped
};

// ---------------------------------------------------------------------------
// AutomationPipeline
// ---------------------------------------------------------------------------

class AutomationPipeline : public QObject {
	Q_OBJECT
public:
	explicit AutomationPipeline(QObject *parent = nullptr);

	// Bind resources
	void setSession(MachineSession *session);
	void setConveyor(ConveyorController *conveyor);
	void setScanner(BarcodeScanner *scanner);
	void setScriptEngine(AuxScriptEngine *engine);

	// Configuration
	void setConfig(const PipelineConfig &config);
	PipelineConfig config() const { return config_; }

	// Control
	bool start();
	void stop();
	void pause();
	void resume();

	// State
	bool isRunning() const { return running_; }
	bool isPaused() const { return paused_; }
	int currentStageIndex() const { return currentStage_; }
	int completedCycles() const { return completedCycles_; }
	int totalCycles() const { return config_.repeatCount; }

signals:
	void stageStarted(int stageIndex, const QString &label);
	void stageCompleted(int stageIndex);
	void cycleCompleted(int cycleNumber);
	void pipelineFinished();
	void pipelineError(const QString &reason);
	void pipelinePaused();
	void pipelineResumed();

private:
	void executeStage(int index);
	void onStageComplete();
	void advanceToNextStage();

	void executeConveyorAdvance(const PipelineStage &stage);
	void executeBarcodeVerify(const PipelineStage &stage);
	void executeJobRun(const PipelineStage &stage);
	void executeCooldownWait(const PipelineStage &stage);
	void executeConveyorEject(const PipelineStage &stage);
	void executeCustomScript(const PipelineStage &stage);

	// Resources
	MachineSession *session_ = nullptr;
	ConveyorController *conveyor_ = nullptr;
	BarcodeScanner *scanner_ = nullptr;
	AuxScriptEngine *scriptEngine_ = nullptr;

	// State
	PipelineConfig config_;
	bool running_ = false;
	bool paused_ = false;
	int currentStage_ = -1;
	int completedCycles_ = 0;
};

} // namespace laserapp
