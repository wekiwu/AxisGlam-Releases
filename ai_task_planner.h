// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include <QObject>
#include <QVector>
#include <QMap>
#include <QDateTime>
#include <QJsonObject>

#ifdef LASERAPP_USE_ONNXRUNTIME
#include "ai/ai_model_runner.h"  // provides <onnxruntime_cxx_api.h> + createOrtSession()
#endif

class QSettings;

namespace laserapp {

class TransportManager;
struct TransportTask;
struct TransportUnitInfo;
struct FacilityStation;
enum class AuxEvent;

// ---------------------------------------------------------------------------
// TransportRule — a user-configurable rule for automatic transport dispatch
// ---------------------------------------------------------------------------

struct TransportRule {
    QString name;                        // Human label
    int triggerEvent = 0;                // Cast to AuxEvent
    QString sourceStationType;           // "Machine", "Storage", etc. (empty = any)
    QString destStationType;             // Target station type
    int preferredUnitType = 0;           // 0=Any, 1=WheeledRobot, 2=Drone
    int priority = 5;                    // 1=highest, 10=lowest
    bool enabled = true;

    QJsonObject toJson() const;
    static TransportRule fromJson(const QJsonObject &obj);
};

// ---------------------------------------------------------------------------
// PlannerDecision — a single logged decision made by the planner
// ---------------------------------------------------------------------------

struct PlannerDecision {
    QDateTime timestamp;
    QString description;                 // Human-readable reasoning
    QString taskId;                      // Dispatched task ID (empty if no action)
    QString triggerEvent;                // What triggered evaluation
    bool wasAutomatic = true;            // true if AI/rule-driven, false if manual
};

// ---------------------------------------------------------------------------
// AITaskPlanner — observes facility state and dispatches transport tasks
// ---------------------------------------------------------------------------

class AITaskPlanner : public QObject {
    Q_OBJECT
public:
    explicit AITaskPlanner(TransportManager *manager, QObject *parent = nullptr);
    ~AITaskPlanner() override;

    // Enable/disable autonomous operation
    void setEnabled(bool enabled);
    bool isEnabled() const;

    // Decision mode
    enum class Mode { RuleBased, ONNXModel, Hybrid };
    void setMode(Mode mode);
    Mode mode() const;

    // Manual trigger
    void evaluate(const QString &triggerReason = QString());

    // Rule management
    int ruleCount() const;
    const TransportRule &ruleAt(int index) const;
    void addRule(const TransportRule &rule);
    void updateRule(int index, const TransportRule &rule);
    void removeRule(int index);
    QVector<TransportRule> rules() const;

    // ONNX model
    bool loadDecisionModel(const QString &modelPath, QString *error = nullptr);
    bool isModelLoaded() const;
    QString modelPath() const;

    // Event hook — called by AuxiliaryManager or TransportManager
    void onAuxEvent(int event);

    // Decision log
    QVector<PlannerDecision> recentDecisions(int maxCount = 50) const;
    void clearDecisionLog();

    // Persistence
    void saveSettings(QSettings &s) const;
    void loadSettings(QSettings &s);

signals:
    void decisionMade(const laserapp::PlannerDecision &decision);
    void evaluationComplete(int tasksDispatched);
    void rulesChanged();
    void enabledChanged(bool enabled);
    void modeChanged(AITaskPlanner::Mode mode);

private:
    // Internal state snapshot for decision-making
    struct FacilitySnapshot {
        QVector<TransportUnitInfo> units;
        QVector<FacilityStation> stations;
        QVector<TransportTask> activeTasks;
        QMap<QString, bool> stationHasMaterial;  // stationId -> has material
    };

    FacilitySnapshot gatherSnapshot() const;
    QVector<TransportTask> evaluateRules(const FacilitySnapshot &snap,
                                         const QString &trigger);
    QVector<TransportTask> evaluateONNX(const FacilitySnapshot &snap);
    QString selectBestUnit(const TransportTask &task,
                           const FacilitySnapshot &snap,
                           int preferredUnitType = 0) const;
    void logDecision(const QString &description, const QString &taskId,
                     const QString &trigger, bool automatic);

    TransportManager *manager_ = nullptr;
    bool enabled_ = false;
    Mode mode_ = Mode::RuleBased;
    QVector<TransportRule> rules_;
    QVector<PlannerDecision> decisionLog_;

    static constexpr int kMaxDecisionLogSize = 200;

#ifdef LASERAPP_USE_ONNXRUNTIME
    std::unique_ptr<Ort::Session> decisionSession_;
    QString modelPath_;
    Ort::Env env_{ORT_LOGGING_LEVEL_WARNING, "AITaskPlanner"};
#endif
};

} // namespace laserapp

Q_DECLARE_METATYPE(laserapp::PlannerDecision)
