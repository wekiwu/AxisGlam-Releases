// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "ai_task_planner.h"
#include "transport_manager.h"
#include "drone_fleet_controller.h"
#include "drone_unit.h"
#include "facility_graph.h"
#include "robot_fleet_controller.h"
#include "robot_unit.h"
#include "auxiliary_manager.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QSettings>
#include <QUuid>

#include <QLineF>

#include <algorithm>
#include <cmath>

namespace laserapp {

// ===========================================================================
// TransportRule JSON serialisation
// ===========================================================================

QJsonObject TransportRule::toJson() const
{
    QJsonObject obj;
    obj[QStringLiteral("name")]               = name;
    obj[QStringLiteral("triggerEvent")]        = triggerEvent;
    obj[QStringLiteral("sourceStationType")]   = sourceStationType;
    obj[QStringLiteral("destStationType")]     = destStationType;
    obj[QStringLiteral("preferredUnitType")]   = preferredUnitType;
    obj[QStringLiteral("priority")]            = priority;
    obj[QStringLiteral("enabled")]             = enabled;
    return obj;
}

TransportRule TransportRule::fromJson(const QJsonObject &obj)
{
    TransportRule r;
    r.name              = obj.value(QStringLiteral("name")).toString();
    r.triggerEvent      = obj.value(QStringLiteral("triggerEvent")).toInt();
    r.sourceStationType = obj.value(QStringLiteral("sourceStationType")).toString();
    r.destStationType   = obj.value(QStringLiteral("destStationType")).toString();
    r.preferredUnitType = obj.value(QStringLiteral("preferredUnitType")).toInt();
    r.priority          = obj.value(QStringLiteral("priority")).toInt(5);
    r.enabled           = obj.value(QStringLiteral("enabled")).toBool(true);
    return r;
}

// ===========================================================================
// Helpers — station type strings
// ===========================================================================

static QString auxEventToString(int event)
{
    switch (static_cast<AuxEvent>(event)) {
    case AuxEvent::JobStarted:          return QStringLiteral("JobStarted");
    case AuxEvent::JobPaused:           return QStringLiteral("JobPaused");
    case AuxEvent::JobResumed:          return QStringLiteral("JobResumed");
    case AuxEvent::JobCompletedSuccess: return QStringLiteral("JobCompletedSuccess");
    case AuxEvent::JobCompletedFailed:  return QStringLiteral("JobCompletedFailed");
    default: break;
    }
    return QStringLiteral("Unknown(%1)").arg(event);
}

/// Returns true if the given AuxEvent is one that should trigger evaluation.
static bool isDispatchTrigger(int event)
{
    const auto e = static_cast<AuxEvent>(event);
    return e == AuxEvent::JobCompletedSuccess
        || e == AuxEvent::JobCompletedFailed;
}

// ===========================================================================
// AITaskPlanner
// ===========================================================================

AITaskPlanner::AITaskPlanner(TransportManager *manager, QObject *parent)
    : QObject(parent)
    , manager_(manager)
{
    Q_ASSERT(manager_);
}

AITaskPlanner::~AITaskPlanner() = default;

// ---------------------------------------------------------------------------
// Enable / mode
// ---------------------------------------------------------------------------

void AITaskPlanner::setEnabled(bool enabled)
{
    if (enabled_ == enabled)
        return;
    enabled_ = enabled;
    emit enabledChanged(enabled_);
}

bool AITaskPlanner::isEnabled() const
{
    return enabled_;
}

void AITaskPlanner::setMode(Mode mode)
{
    if (mode_ == mode)
        return;
    mode_ = mode;
    emit modeChanged(mode_);
}

AITaskPlanner::Mode AITaskPlanner::mode() const
{
    return mode_;
}

// ---------------------------------------------------------------------------
// Event hook
// ---------------------------------------------------------------------------

void AITaskPlanner::onAuxEvent(int event)
{
    if (!enabled_)
        return;

    if (!isDispatchTrigger(event))
        return;

    const QString trigger = auxEventToString(event);
    evaluate(trigger);
}

// ---------------------------------------------------------------------------
// Core evaluation
// ---------------------------------------------------------------------------

void AITaskPlanner::evaluate(const QString &triggerReason)
{
    const FacilitySnapshot snap = gatherSnapshot();
    const QString trigger = triggerReason.isEmpty()
                                ? QStringLiteral("ManualEvaluation")
                                : triggerReason;

    QVector<TransportTask> proposed;

    switch (mode_) {
    case Mode::RuleBased:
        proposed = evaluateRules(snap, trigger);
        break;

    case Mode::ONNXModel:
        proposed = evaluateONNX(snap);
        break;

    case Mode::Hybrid: {
        auto ruleTasks = evaluateRules(snap, trigger);
        auto onnxTasks = evaluateONNX(snap);

        // In Hybrid mode, ONNX results take precedence when available.
        // If ONNX returned results, use them; otherwise fall back to rules.
        if (!onnxTasks.isEmpty())
            proposed = onnxTasks;
        else
            proposed = ruleTasks;
        break;
    }
    }

    int dispatched = 0;

    for (auto &task : proposed) {
        // If no unit assigned yet, try to pick one
        if (task.assignedUnitId.isEmpty()) {
            int pref = task.materialId.toInt();
            task.materialId.clear();  // Clean up the temp storage
            task.assignedUnitId = selectBestUnit(task, snap, pref);
        }

        if (task.assignedUnitId.isEmpty()) {
            logDecision(
                QStringLiteral("No available unit for %1 -> %2 (priority %3)")
                    .arg(task.sourceStationId, task.destStationId)
                    .arg(task.priority),
                QString(), trigger, /*automatic=*/true);
            continue;
        }

        const QString taskId = manager_->dispatch(task);
        if (!taskId.isEmpty()) {
            ++dispatched;
            logDecision(
                QStringLiteral("Dispatched %1: %2 -> %3, unit %4")
                    .arg(taskId, task.sourceStationId,
                         task.destStationId, task.assignedUnitId),
                taskId, trigger, /*automatic=*/true);
        } else {
            logDecision(
                QStringLiteral("Dispatch rejected for %1 -> %2")
                    .arg(task.sourceStationId, task.destStationId),
                QString(), trigger, /*automatic=*/true);
        }
    }

    if (proposed.isEmpty()) {
        logDecision(QStringLiteral("Evaluation found no tasks to dispatch"),
                    QString(), trigger, /*automatic=*/true);
    }

    emit evaluationComplete(dispatched);
}

// ---------------------------------------------------------------------------
// Rule management
// ---------------------------------------------------------------------------

int AITaskPlanner::ruleCount() const
{
    return rules_.size();
}

const TransportRule &AITaskPlanner::ruleAt(int index) const
{
    return rules_.at(index);
}

void AITaskPlanner::addRule(const TransportRule &rule)
{
    rules_.append(rule);
    emit rulesChanged();
}

void AITaskPlanner::updateRule(int index, const TransportRule &rule)
{
    if (index < 0 || index >= rules_.size())
        return;
    rules_[index] = rule;
    emit rulesChanged();
}

void AITaskPlanner::removeRule(int index)
{
    if (index < 0 || index >= rules_.size())
        return;
    rules_.removeAt(index);
    emit rulesChanged();
}

QVector<TransportRule> AITaskPlanner::rules() const
{
    return rules_;
}

// ---------------------------------------------------------------------------
// Decision log
// ---------------------------------------------------------------------------

QVector<PlannerDecision> AITaskPlanner::recentDecisions(int maxCount) const
{
    if (maxCount >= decisionLog_.size())
        return decisionLog_;
    return decisionLog_.mid(0, maxCount);
}

void AITaskPlanner::clearDecisionLog()
{
    decisionLog_.clear();
}

void AITaskPlanner::logDecision(const QString &description,
                                const QString &taskId,
                                const QString &trigger,
                                bool automatic)
{
    PlannerDecision d;
    d.timestamp    = QDateTime::currentDateTime();
    d.description  = description;
    d.taskId       = taskId;
    d.triggerEvent = trigger;
    d.wasAutomatic = automatic;

    decisionLog_.prepend(d);
    if (decisionLog_.size() > kMaxDecisionLogSize)
        decisionLog_.resize(kMaxDecisionLogSize);

    emit decisionMade(d);
}

// ---------------------------------------------------------------------------
// Snapshot gathering
// ---------------------------------------------------------------------------

AITaskPlanner::FacilitySnapshot AITaskPlanner::gatherSnapshot() const
{
    FacilitySnapshot snap;

    // Collect unit info from fleet controllers
    if (auto *robots = manager_->robotFleet()) {
        for (int i = 0; i < robots->unitCount(); ++i) {
            if (auto *u = robots->unitAt(i))
                snap.units.append(u->info());
        }
    }
    if (auto *drones = manager_->droneFleet()) {
        for (int i = 0; i < drones->unitCount(); ++i) {
            if (auto *u = drones->unitAt(i))
                snap.units.append(u->info());
        }
    }

    // Collect stations from facility graph
    if (auto *graph = manager_->facilityGraph())
        snap.stations = graph->stations();

    // Active tasks
    snap.activeTasks = manager_->activeTasks();

    // Build material map — determines which stations likely have material
    // ready for pickup.
    // - Machine stations without active pickups are assumed ready
    // - Storage stations always have material available
    // - LoadingZone stations have material if no active delivery to them
    for (const auto &st : snap.stations) {
        bool hasActivePickup = false;
        bool hasActiveDelivery = false;
        for (const auto &t : snap.activeTasks) {
            if (t.status == TransportTask::Status::Completed
                || t.status == TransportTask::Status::Failed
                || t.status == TransportTask::Status::Cancelled)
                continue;
            if (t.sourceStationId == st.id)
                hasActivePickup = true;
            if (t.destStationId == st.id)
                hasActiveDelivery = true;
        }

        bool hasMaterial = false;
        switch (st.type) {
        case FacilityStation::Type::Machine:
            // Machine with completed job and no pending pickup
            hasMaterial = !hasActivePickup;
            break;
        case FacilityStation::Type::Storage:
            // Storage always has material available
            hasMaterial = true;
            break;
        case FacilityStation::Type::LoadingZone:
            // Loading zones have material unless being delivered to
            hasMaterial = !hasActiveDelivery;
            break;
        case FacilityStation::Type::Inspection:
            // Inspection stations may hold items awaiting pickup
            hasMaterial = !hasActivePickup;
            break;
        case FacilityStation::Type::ChargingDock:
            hasMaterial = false;
            break;
        }
        snap.stationHasMaterial[st.id] = hasMaterial;
    }

    return snap;
}

// ---------------------------------------------------------------------------
// Rule-based evaluation
// ---------------------------------------------------------------------------

QVector<TransportTask> AITaskPlanner::evaluateRules(
    const FacilitySnapshot &snap, const QString &trigger)
{
    QVector<TransportTask> result;

    for (const auto &rule : rules_) {
        if (!rule.enabled)
            continue;

        // Check if the trigger matches the rule's event
        const QString ruleEventName = auxEventToString(rule.triggerEvent);
        if (!trigger.isEmpty() && trigger != ruleEventName
            && trigger != QStringLiteral("ManualEvaluation")) {
            continue;
        }

        // Find source stations matching the rule
        QVector<const FacilityStation *> sources;
        QVector<const FacilityStation *> dests;

        for (const auto &st : snap.stations) {
            const QString typeStr = FacilityGraph::stationTypeToString(st.type);

            if (rule.sourceStationType.isEmpty()
                || typeStr == rule.sourceStationType) {
                // Only consider stations that have material
                if (snap.stationHasMaterial.value(st.id, false))
                    sources.append(&st);
            }

            if (rule.destStationType.isEmpty()
                || typeStr == rule.destStationType) {
                dests.append(&st);
            }
        }

        // Create tasks for each source/dest pair
        const auto *graph = manager_->facilityGraph();
        for (const auto *src : sources) {
            // Pick closest destination using graph distance when available
            const FacilityStation *bestDest = nullptr;
            double bestDist = std::numeric_limits<double>::max();

            for (const auto *dst : dests) {
                if (dst->id == src->id)
                    continue;

                double dist;
                if (graph) {
                    auto route = graph->shortestRoute(src->id, dst->id);
                    if (!route.isEmpty())
                        dist = graph->routeDistance(route);
                    else
                        dist = QLineF(src->position, dst->position).length();
                } else {
                    dist = QLineF(src->position, dst->position).length();
                }
                if (dist < bestDist) {
                    bestDist = dist;
                    bestDest = dst;
                }
            }

            if (!bestDest)
                continue;

            // Check there isn't already an active task for this route
            bool alreadyActive = false;
            for (const auto &t : snap.activeTasks) {
                if (t.sourceStationId == src->id
                    && t.destStationId == bestDest->id
                    && t.status != TransportTask::Status::Completed
                    && t.status != TransportTask::Status::Failed
                    && t.status != TransportTask::Status::Cancelled) {
                    alreadyActive = true;
                    break;
                }
            }
            if (alreadyActive)
                continue;

            TransportTask task;
            task.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
            task.sourceStationId = src->id;
            task.destStationId   = bestDest->id;
            task.priority        = rule.priority;
            task.createdAt       = QDateTime::currentDateTime();
            task.materialId      = QString::number(rule.preferredUnitType);
            result.append(task);
        }
    }

    // Sort by priority (lower number = higher urgency)
    std::sort(result.begin(), result.end(),
              [](const TransportTask &a, const TransportTask &b) {
                  return a.priority < b.priority;
              });

    return result;
}

// ---------------------------------------------------------------------------
// ONNX-based evaluation
// ---------------------------------------------------------------------------

QVector<TransportTask> AITaskPlanner::evaluateONNX(
    const FacilitySnapshot &snap)
{
#ifdef LASERAPP_USE_ONNXRUNTIME
    if (!decisionSession_) {
        logDecision(QStringLiteral("ONNX model not loaded, skipping inference"),
                    QString(), QStringLiteral("ONNX"), /*automatic=*/true);
        return {};
    }

    try {
        Ort::AllocatorWithDefaultOptions allocator;

        // ---------------------------------------------------------------
        // Build units input tensor: [n_units × 6]
        //   columns: x, y, battery/100, is_idle, is_robot, speed/maxSpeed
        // ---------------------------------------------------------------
        const int nUnits = snap.units.size();
        const int nStations = snap.stations.size();

        if (nUnits == 0 || nStations == 0)
            return {};

        std::vector<float> unitsData(static_cast<size_t>(nUnits) * 6, 0.0f);
        for (int i = 0; i < nUnits; ++i) {
            const auto &u = snap.units[i];
            const int base = i * 6;
            unitsData[base + 0] = static_cast<float>(u.position.x());
            unitsData[base + 1] = static_cast<float>(u.position.y());
            unitsData[base + 2] = (u.batteryPercent >= 0)
                                      ? static_cast<float>(u.batteryPercent) / 100.0f
                                      : 1.0f;
            unitsData[base + 3] = (u.status == TransportUnitInfo::Status::Idle) ? 1.0f : 0.0f;
            unitsData[base + 4] = (u.type == TransportUnitInfo::Type::WheeledRobot) ? 1.0f : 0.0f;
            unitsData[base + 5] = (u.maxSpeedMps > 0.0)
                                      ? static_cast<float>(u.maxSpeedMps / 5.0)
                                      : 0.2f;
        }

        std::array<int64_t, 2> unitsDims = {nUnits, 6};
        auto memInfo = Ort::MemoryInfo::CreateCpu(
                           OrtArenaAllocator, OrtMemTypeDefault);
        auto unitsTensor = Ort::Value::CreateTensor<float>(
            memInfo, unitsData.data(), unitsData.size(),
            unitsDims.data(), unitsDims.size());

        // ---------------------------------------------------------------
        // Build stations input tensor: [n_stations × 4]
        //   columns: x, y, has_material, needs_material
        // ---------------------------------------------------------------
        std::vector<float> stationsData(static_cast<size_t>(nStations) * 4, 0.0f);
        for (int i = 0; i < nStations; ++i) {
            const auto &s = snap.stations[i];
            const int base = i * 4;
            stationsData[base + 0] = static_cast<float>(s.position.x());
            stationsData[base + 1] = static_cast<float>(s.position.y());
            stationsData[base + 2] = snap.stationHasMaterial.value(s.id, false)
                                         ? 1.0f : 0.0f;
            // needs_material: Storage/Inspection stations always "need"
            stationsData[base + 3] =
                (s.type == FacilityStation::Type::Storage
                 || s.type == FacilityStation::Type::Inspection)
                    ? 1.0f : 0.0f;
        }

        std::array<int64_t, 2> stationsDims = {nStations, 4};
        auto stationsTensor = Ort::Value::CreateTensor<float>(
            memInfo, stationsData.data(), stationsData.size(),
            stationsDims.data(), stationsDims.size());

        // ---------------------------------------------------------------
        // Run inference
        // ---------------------------------------------------------------
        const char *inputNames[]  = {"units", "stations"};
        const char *outputNames[] = {"assignments"};
        std::array<Ort::Value, 2> inputs = {
            std::move(unitsTensor),
            std::move(stationsTensor)
        };

        auto outputs = decisionSession_->Run(
            Ort::RunOptions{nullptr},
            inputNames, inputs.data(), inputs.size(),
            outputNames, 1);

        // ---------------------------------------------------------------
        // Parse output: [n_stations × n_units] probability matrix
        // ---------------------------------------------------------------
        const float *outData = outputs[0].GetTensorData<float>();

        QVector<TransportTask> result;
        constexpr float kConfidenceThreshold = 0.3f;

        for (int si = 0; si < nStations; ++si) {
            if (!snap.stationHasMaterial.value(snap.stations[si].id, false))
                continue;

            float bestProb = 0.0f;
            int bestUnit = -1;

            for (int ui = 0; ui < nUnits; ++ui) {
                const float prob = outData[si * nUnits + ui];
                if (prob > bestProb
                    && snap.units[ui].status == TransportUnitInfo::Status::Idle) {
                    bestProb = prob;
                    bestUnit = ui;
                }
            }

            if (bestUnit >= 0 && bestProb >= kConfidenceThreshold) {
                // Find nearest Storage/Inspection destination
                const auto &srcStation = snap.stations[si];
                QString destId;
                double bestDist = std::numeric_limits<double>::max();

                for (const auto &dst : snap.stations) {
                    if (dst.id == srcStation.id)
                        continue;
                    if (dst.type != FacilityStation::Type::Storage
                        && dst.type != FacilityStation::Type::Inspection)
                        continue;

                    const double dx = dst.position.x() - srcStation.position.x();
                    const double dy = dst.position.y() - srcStation.position.y();
                    const double d  = std::sqrt(dx * dx + dy * dy);
                    if (d < bestDist) {
                        bestDist = d;
                        destId = dst.id;
                    }
                }

                if (!destId.isEmpty()) {
                    TransportTask task;
                    task.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
                    task.sourceStationId = srcStation.id;
                    task.destStationId   = destId;
                    task.assignedUnitId  = snap.units[bestUnit].id;
                    task.priority        = static_cast<int>((1.0f - bestProb) * 10.0f);
                    task.createdAt       = QDateTime::currentDateTime();
                    result.append(task);
                }
            }
        }

        return result;

    } catch (const Ort::Exception &e) {
        logDecision(
            QStringLiteral("ONNX inference error: %1")
                .arg(QString::fromStdString(e.what())),
            QString(), QStringLiteral("ONNX"), /*automatic=*/true);
        return {};
    }

#else
    Q_UNUSED(snap)
    logDecision(QStringLiteral("ONNX Runtime not available — skipping model inference"),
                QString(), QStringLiteral("ONNX"), /*automatic=*/true);
    return {};
#endif
}

// ---------------------------------------------------------------------------
// Unit selection
// ---------------------------------------------------------------------------

QString AITaskPlanner::selectBestUnit(const TransportTask &task,
                                      const FacilitySnapshot &snap,
                                      int preferredUnitType) const
{
    // Resolve source station position
    QPointF srcPos;
    for (const auto &st : snap.stations) {
        if (st.id == task.sourceStationId) {
            srcPos = st.position;
            break;
        }
    }

    const auto *graph = manager_->facilityGraph();

    QString bestId;
    double bestDist = std::numeric_limits<double>::max();

    // Lambda to evaluate a single unit
    auto consider = [&](const TransportUnitInfo &u) {
        if (u.status != TransportUnitInfo::Status::Idle)
            return;
        if (u.batteryPercent >= 0 && u.batteryPercent < 20)
            return;

        // Apply unit type preference
        if (preferredUnitType == 1 && u.type != TransportUnitInfo::Type::WheeledRobot)
            return;
        if (preferredUnitType == 2 && u.type != TransportUnitInfo::Type::Drone)
            return;

        // Check the unit isn't in a no-go zone
        if (graph && graph->isInsideNoGoZone(u.position))
            return;

        double dist;
        // Use graph distance when facility graph is available
        if (graph) {
            // Find nearest station to the unit
            auto nearestId = graph->findNearestStation(u.position);
            if (!nearestId.isEmpty()) {
                auto route = graph->shortestRoute(nearestId, task.sourceStationId,
                                                  u.type == TransportUnitInfo::Type::Drone);
                if (!route.isEmpty()) {
                    dist = graph->routeDistance(route);
                } else {
                    // No route found — fall back to straight-line
                    dist = QLineF(u.position, srcPos).length();
                }
            } else {
                dist = QLineF(u.position, srcPos).length();
            }
        } else {
            dist = QLineF(u.position, srcPos).length();
        }
        if (dist < bestDist) {
            bestDist = dist;
            bestId = u.id;
        }
    };

    for (const auto &u : snap.units) {
        consider(u);
    }

    return bestId;
}

// ---------------------------------------------------------------------------
// ONNX model loading
// ---------------------------------------------------------------------------

bool AITaskPlanner::loadDecisionModel(const QString &modelPath, QString *error)
{
#ifdef LASERAPP_USE_ONNXRUNTIME
    try {
        Ort::SessionOptions opts;
        opts.SetIntraOpNumThreads(1);
        opts.SetGraphOptimizationLevel(GraphOptimizationLevel::ORT_ENABLE_BASIC);

#ifdef _WIN32
        const std::wstring wpath = modelPath.toStdWString();
        decisionSession_ = std::make_unique<Ort::Session>(env_, wpath.c_str(), opts);
#else
        const std::string spath = modelPath.toStdString();
        decisionSession_ = std::make_unique<Ort::Session>(env_, spath.c_str(), opts);
#endif
        modelPath_ = modelPath;
        return true;

    } catch (const Ort::Exception &e) {
        if (error)
            *error = QString::fromStdString(e.what());
        decisionSession_.reset();
        return false;
    }

#else
    Q_UNUSED(modelPath)
    if (error)
        *error = QStringLiteral("ONNX Runtime not available");
    return false;
#endif
}

bool AITaskPlanner::isModelLoaded() const
{
#ifdef LASERAPP_USE_ONNXRUNTIME
    return decisionSession_ != nullptr;
#else
    return false;
#endif
}

QString AITaskPlanner::modelPath() const
{
#ifdef LASERAPP_USE_ONNXRUNTIME
    return modelPath_;
#else
    return {};
#endif
}

// ---------------------------------------------------------------------------
// Persistence
// ---------------------------------------------------------------------------

void AITaskPlanner::saveSettings(QSettings &s) const
{
    s.beginGroup(QStringLiteral("AITaskPlanner"));
    s.setValue(QStringLiteral("enabled"), enabled_);
    s.setValue(QStringLiteral("mode"), static_cast<int>(mode_));

    // Serialise rules as JSON blob
    QJsonArray arr;
    for (const auto &r : rules_)
        arr.append(r.toJson());
    s.setValue(QStringLiteral("rules"),
              QString::fromUtf8(QJsonDocument(arr).toJson(QJsonDocument::Compact)));

#ifdef LASERAPP_USE_ONNXRUNTIME
    s.setValue(QStringLiteral("modelPath"), modelPath_);
#endif

    s.endGroup();
}

void AITaskPlanner::loadSettings(QSettings &s)
{
    s.beginGroup(QStringLiteral("AITaskPlanner"));
    setEnabled(s.value(QStringLiteral("enabled"), false).toBool());
    setMode(static_cast<Mode>(s.value(QStringLiteral("mode"), 0).toInt()));

    // Deserialise rules
    rules_.clear();
    const QString json = s.value(QStringLiteral("rules")).toString();
    if (!json.isEmpty()) {
        const QJsonArray arr =
            QJsonDocument::fromJson(json.toUtf8()).array();
        for (const auto &v : arr)
            rules_.append(TransportRule::fromJson(v.toObject()));
    }

#ifdef LASERAPP_USE_ONNXRUNTIME
    const QString mp = s.value(QStringLiteral("modelPath")).toString();
    if (!mp.isEmpty())
        loadDecisionModel(mp);
#endif

    s.endGroup();
}

} // namespace laserapp
