// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "in_context_editor.h"

#include <QJsonArray>
#include <cmath>

namespace laserapp {

// ═══════════════════════════════════════════════════════════════
//  Serialization helpers
// ═══════════════════════════════════════════════════════════════

static QJsonObject vec3ToJson(const QVector3D &v) {
    QJsonObject obj;
    obj[QStringLiteral("x")] = static_cast<double>(v.x());
    obj[QStringLiteral("y")] = static_cast<double>(v.y());
    obj[QStringLiteral("z")] = static_cast<double>(v.z());
    return obj;
}

static QVector3D vec3FromJson(const QJsonObject &obj) {
    return {static_cast<float>(obj[QStringLiteral("x")].toDouble()),
            static_cast<float>(obj[QStringLiteral("y")].toDouble()),
            static_cast<float>(obj[QStringLiteral("z")].toDouble())};
}

QJsonObject ExternalReference::toJson() const {
    QJsonObject obj;
    obj[QStringLiteral("id")]        = id;
    obj[QStringLiteral("srcComp")]   = sourceComponentId;
    obj[QStringLiteral("srcGeom")]   = sourceGeometryId;
    obj[QStringLiteral("desc")]      = description;
    obj[QStringLiteral("pos")]       = vec3ToJson(cachedPosition);
    obj[QStringLiteral("normal")]    = vec3ToJson(cachedNormal);
    obj[QStringLiteral("broken")]    = broken;
    return obj;
}

ExternalReference ExternalReference::fromJson(const QJsonObject &obj) {
    ExternalReference r;
    r.id                = obj[QStringLiteral("id")].toInt(-1);
    r.sourceComponentId = obj[QStringLiteral("srcComp")].toInt(-1);
    r.sourceGeometryId  = obj[QStringLiteral("srcGeom")].toString();
    r.description       = obj[QStringLiteral("desc")].toString();
    r.cachedPosition    = vec3FromJson(obj[QStringLiteral("pos")].toObject());
    r.cachedNormal      = vec3FromJson(obj[QStringLiteral("normal")].toObject());
    r.broken            = obj[QStringLiteral("broken")].toBool();
    return r;
}

QJsonObject InContextSession::toJson() const {
    QJsonObject obj;
    obj[QStringLiteral("assemblyId")]   = assemblyId;
    obj[QStringLiteral("editedComp")]   = editedComponentId;
    obj[QStringLiteral("targetType")]   = static_cast<int>(targetType);
    obj[QStringLiteral("contextDisp")]  = static_cast<int>(contextDisplay);
    obj[QStringLiteral("modified")]     = modified;
    obj[QStringLiteral("active")]       = active;
    obj[QStringLiteral("origPos")]      = vec3ToJson(originalPosition);
    obj[QStringLiteral("origRot")]      = vec3ToJson(originalRotation);

    QJsonArray visArr;
    for (int id : visibleContextIds)
        visArr.append(id);
    obj[QStringLiteral("visibleCtx")] = visArr;

    QJsonArray refsArr;
    for (const auto &r : externalRefs)
        refsArr.append(r.toJson());
    obj[QStringLiteral("extRefs")] = refsArr;

    return obj;
}

InContextSession InContextSession::fromJson(const QJsonObject &obj) {
    InContextSession s;
    s.assemblyId        = obj[QStringLiteral("assemblyId")].toInt(-1);
    s.editedComponentId = obj[QStringLiteral("editedComp")].toInt(-1);
    s.targetType  = static_cast<InContextTarget>(obj[QStringLiteral("targetType")].toInt());
    s.contextDisplay = static_cast<ContextDisplayMode>(obj[QStringLiteral("contextDisp")].toInt());
    s.modified    = obj[QStringLiteral("modified")].toBool();
    s.active      = obj[QStringLiteral("active")].toBool();
    s.originalPosition = vec3FromJson(obj[QStringLiteral("origPos")].toObject());
    s.originalRotation = vec3FromJson(obj[QStringLiteral("origRot")].toObject());

    for (const auto &v : obj[QStringLiteral("visibleCtx")].toArray())
        s.visibleContextIds.append(v.toInt());
    for (const auto &v : obj[QStringLiteral("extRefs")].toArray())
        s.externalRefs.append(ExternalReference::fromJson(v.toObject()));

    return s;
}

// ═══════════════════════════════════════════════════════════════
//  InContextEditor implementation
// ═══════════════════════════════════════════════════════════════

InContextEditor::InContextEditor(QObject *parent) : QObject(parent) {}
InContextEditor::~InContextEditor() = default;

int InContextEditor::nextRefId() { return nextRefId_++; }

// ── Session lifecycle ─────────────────────────────────────────

bool InContextEditor::beginSession(int assemblyId, int componentId,
                                    InContextTarget target) {
    if (session_.active)
        return false; // Already editing

    session_ = {};
    session_.assemblyId = assemblyId;
    session_.editedComponentId = componentId;
    session_.targetType = target;
    session_.contextDisplay = ContextDisplayMode::Transparent;
    session_.active = true;
    session_.modified = false;

    emit sessionStarted(assemblyId, componentId);
    return true;
}

bool InContextEditor::commitSession() {
    if (!session_.active)
        return false;

    session_.active = false;
    emit sessionCommitted();
    return true;
}

bool InContextEditor::cancelSession() {
    if (!session_.active)
        return false;

    session_.active = false;
    session_.modified = false;
    emit sessionCancelled();
    return true;
}

bool InContextEditor::isActive() const {
    return session_.active;
}

const InContextSession &InContextEditor::session() const {
    return session_;
}

// ── Context display ───────────────────────────────────────────

void InContextEditor::setContextDisplayMode(ContextDisplayMode mode) {
    session_.contextDisplay = mode;
    emit contextDisplayChanged(static_cast<int>(mode));
}

ContextDisplayMode InContextEditor::contextDisplayMode() const {
    return session_.contextDisplay;
}

void InContextEditor::setComponentVisible(int componentId, bool visible) {
    if (visible) {
        if (!session_.visibleContextIds.contains(componentId))
            session_.visibleContextIds.append(componentId);
    } else {
        session_.visibleContextIds.removeAll(componentId);
    }
}

bool InContextEditor::isComponentVisible(int componentId) const {
    return session_.visibleContextIds.contains(componentId);
}

void InContextEditor::showAllContext() {
    // Caller must populate visibleContextIds with all sibling component IDs.
    // This is a convenience that marks the flag; the actual IDs come from
    // the assembly document traversal in the UI layer.
}

void InContextEditor::hideAllContext() {
    session_.visibleContextIds.clear();
}

// ── External references ───────────────────────────────────────

int InContextEditor::addExternalReference(int sourceComponentId,
                                           const QString &sourceGeometryId,
                                           const QVector3D &position,
                                           const QVector3D &normal,
                                           const QString &description) {
    ExternalReference ref;
    ref.id = nextRefId();
    ref.sourceComponentId = sourceComponentId;
    ref.sourceGeometryId = sourceGeometryId;
    ref.cachedPosition = position;
    ref.cachedNormal = normal;
    ref.description = description;
    ref.broken = false;

    session_.externalRefs.append(ref);
    session_.modified = true;
    emit externalReferenceAdded(ref.id);
    return ref.id;
}

bool InContextEditor::removeExternalReference(int refId) {
    for (int i = 0; i < session_.externalRefs.size(); ++i) {
        if (session_.externalRefs[i].id == refId) {
            session_.externalRefs.removeAt(i);
            session_.modified = true;
            emit externalReferenceRemoved(refId);
            return true;
        }
    }
    return false;
}

QVector<ExternalReference> InContextEditor::externalReferences() const {
    return session_.externalRefs;
}

void InContextEditor::refreshExternalReferences(
    const QVector<ContextReference> &assemblyRefs)
{
    // Build a lookup from (componentId, geometryId) → ContextReference
    QHash<QPair<int, QString>, const ContextReference *> lookup;
    for (const auto &ar : assemblyRefs) {
        lookup[{ar.sourceComponentId, ar.referenceId}] = &ar;
    }

    for (auto &ref : session_.externalRefs) {
        auto key = qMakePair(ref.sourceComponentId, ref.sourceGeometryId);
        auto it = lookup.find(key);
        if (it != lookup.end()) {
            const auto *ar = it.value();
            // Update cached position/normal
            const float moveDist = (ref.cachedPosition - ar->position).length();
            ref.cachedPosition = ar->position;
            ref.cachedNormal = ar->normal;

            // Mark as broken if the source moved beyond a tolerance
            if (ref.broken) {
                // Was already broken — check if it's been fixed
                if (moveDist < 0.01f)
                    ref.broken = false;
            }
        } else {
            // Source geometry no longer exists
            if (!ref.broken) {
                ref.broken = true;
                emit externalReferenceBroken(ref.id);
            }
        }
    }
}

QVector<ExternalReference> InContextEditor::brokenReferences() const {
    QVector<ExternalReference> result;
    for (const auto &ref : session_.externalRefs)
        if (ref.broken)
            result.append(ref);
    return result;
}

// ── Context queries ───────────────────────────────────────────

QVector<ContextReference> InContextEditor::availableReferences() const {
    // Filter to only references from visible context components
    QVector<ContextReference> result;
    for (const auto &cr : availableRefs_) {
        if (session_.visibleContextIds.contains(cr.sourceComponentId))
            result.append(cr);
    }
    return result;
}

void InContextEditor::setAvailableReferences(
    const QVector<ContextReference> &refs)
{
    availableRefs_ = refs;
}

// ── Notifications ─────────────────────────────────────────────

void InContextEditor::onContextChanged(const ContextChangeEvent &event) {
    if (!session_.active)
        return;

    emit contextChanged(event.componentId, static_cast<int>(event.kind));

    switch (event.kind) {
    case ContextChangeEvent::ComponentDeleted:
        // Remove all external refs from this component
        for (int i = session_.externalRefs.size() - 1; i >= 0; --i) {
            if (session_.externalRefs[i].sourceComponentId == event.componentId) {
                int refId = session_.externalRefs[i].id;
                session_.externalRefs[i].broken = true;
                emit externalReferenceBroken(refId);
            }
        }
        // Remove from visible context
        session_.visibleContextIds.removeAll(event.componentId);
        break;

    case ContextChangeEvent::ComponentMoved:
    case ContextChangeEvent::ComponentModified:
        // Mark that context has changed; UI should call refreshExternalReferences
        session_.modified = true;
        break;

    case ContextChangeEvent::MateChanged:
    case ContextChangeEvent::ReferenceInvalidated:
        // Check if any external refs are affected
        for (auto &ref : session_.externalRefs) {
            if (ref.sourceComponentId == event.componentId && !ref.broken) {
                ref.broken = true;
                emit externalReferenceBroken(ref.id);
            }
        }
        break;
    }
}

// ── Persistence ───────────────────────────────────────────────

QJsonObject InContextEditor::toJson() const {
    QJsonObject obj;
    obj[QStringLiteral("session")]   = session_.toJson();
    obj[QStringLiteral("nextRefId")] = nextRefId_;
    return obj;
}

InContextEditor *InContextEditor::fromJson(const QJsonObject &obj,
                                            QObject *parent) {
    auto *editor = new InContextEditor(parent);
    editor->session_ = InContextSession::fromJson(
        obj[QStringLiteral("session")].toObject());
    editor->nextRefId_ = obj[QStringLiteral("nextRefId")].toInt(1);
    return editor;
}

} // namespace laserapp
