// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "collab_offline_sync.h"
#include "collaboration_engine.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QUuid>
#include <algorithm>

namespace laserapp {

// ═══════════════════════════════════════════════════════════════════
// ShareLink serialization
// ═══════════════════════════════════════════════════════════════════

QJsonObject ShareLink::toJson() const
{
    QJsonObject obj;
    obj[QStringLiteral("linkId")] = linkId;
    obj[QStringLiteral("url")] = url;
    obj[QStringLiteral("permission")] = permission;
    obj[QStringLiteral("created")] = created.toString(Qt::ISODate);
    obj[QStringLiteral("expiresAt")] = expiresAt.toString(Qt::ISODate);
    obj[QStringLiteral("createdBy")] = createdBy;
    obj[QStringLiteral("maxUses")] = maxUses;
    obj[QStringLiteral("currentUses")] = currentUses;
    obj[QStringLiteral("active")] = active;
    obj[QStringLiteral("hasPassword")] = hasPassword;
    return obj;
}

ShareLink ShareLink::fromJson(const QJsonObject &obj)
{
    ShareLink link;
    link.linkId = obj[QStringLiteral("linkId")].toString();
    link.url = obj[QStringLiteral("url")].toString();
    link.permission = obj[QStringLiteral("permission")].toInt();
    link.created = QDateTime::fromString(
        obj[QStringLiteral("created")].toString(), Qt::ISODate);
    link.expiresAt = QDateTime::fromString(
        obj[QStringLiteral("expiresAt")].toString(), Qt::ISODate);
    link.createdBy = obj[QStringLiteral("createdBy")].toString();
    link.maxUses = obj[QStringLiteral("maxUses")].toInt();
    link.currentUses = obj[QStringLiteral("currentUses")].toInt();
    link.active = obj[QStringLiteral("active")].toBool(true);
    link.hasPassword = obj[QStringLiteral("hasPassword")].toBool();
    return link;
}

// ═══════════════════════════════════════════════════════════════════
// OfflineSyncManager
// ═══════════════════════════════════════════════════════════════════

OfflineSyncManager::OfflineSyncManager(CollaborationEngine *engine,
                                       QObject *parent)
    : QObject(parent), engine_(engine)
{
    if (engine_) {
        connect(engine_, &CollaborationEngine::peerCursorMoved,
                this, &OfflineSyncManager::onPeerCursorMoved);
    }
}

// ── Offline operation buffer ────────────────────────────────────

void OfflineSyncManager::queueOperation(const CrdtOperation &op)
{
    OfflineOperation offOp;
    offOp.op = op;
    offOp.queuedAt = QDateTime::currentDateTimeUtc();
    offOp.synced = false;
    offOp.retryCount = 0;
    pending_.append(offOp);
}

int OfflineSyncManager::pendingCount() const
{
    int count = 0;
    for (const auto &op : pending_) {
        if (!op.synced) ++count;
    }
    return count;
}

QVector<OfflineOperation> OfflineSyncManager::pendingOperations() const
{
    QVector<OfflineOperation> result;
    for (const auto &op : pending_) {
        if (!op.synced) result.append(op);
    }
    return result;
}

void OfflineSyncManager::clearPending()
{
    pending_.clear();
}

// ── Sync ────────────────────────────────────────────────────────

void OfflineSyncManager::syncPending()
{
    if (syncing_ || !engine_) return;
    syncing_ = true;
    emit syncStarted();

    int syncedCount = 0;
    int failedCount = 0;

    for (auto &offOp : pending_) {
        if (offOp.synced) continue;

        // Broadcast through the collaboration engine
        engine_->broadcastOperation(offOp.op);
        offOp.synced = true;
        ++syncedCount;
    }

    // Remove synced operations
    pending_.erase(std::remove_if(pending_.begin(), pending_.end(),
                                  [](const OfflineOperation &op) {
                                      return op.synced;
                                  }),
                   pending_.end());

    syncing_ = false;
    emit syncCompleted(syncedCount, failedCount);
}

bool OfflineSyncManager::isSyncing() const
{
    return syncing_;
}

// ── Follow mode ─────────────────────────────────────────────────

void OfflineSyncManager::startFollowing(const QString &peerId)
{
    followState_.following = true;
    followState_.targetPeerId = peerId;
    followState_.lastUpdate = QDateTime::currentDateTimeUtc();
}

void OfflineSyncManager::stopFollowing()
{
    followState_.following = false;
    followState_.targetPeerId.clear();
}

FollowState OfflineSyncManager::followState() const
{
    return followState_;
}

void OfflineSyncManager::onPeerCursorMoved(const QString &peerId,
                                            const QPointF &pos)
{
    if (!followState_.following || peerId != followState_.targetPeerId)
        return;

    followState_.viewCenter = pos;
    followState_.lastUpdate = QDateTime::currentDateTimeUtc();
    emit followViewChanged(pos, followState_.viewScale);
}

// ── Design diff ─────────────────────────────────────────────────

DesignDiff OfflineSyncManager::computeDiff(const QJsonObject &baseDoc,
                                            const QJsonObject &compareDoc)
{
    DesignDiff diff;
    diff.baseTimestamp = QDateTime::currentDateTimeUtc();
    diff.compareTimestamp = QDateTime::currentDateTimeUtc();

    // Compare shapes arrays
    const auto baseShapes = baseDoc[QStringLiteral("shapes")].toArray();
    const auto compShapes = compareDoc[QStringLiteral("shapes")].toArray();

    // Index base shapes by id
    QHash<QString, QJsonObject> baseById;
    for (const auto &val : baseShapes) {
        const auto obj = val.toObject();
        baseById[obj[QStringLiteral("id")].toString()] = obj;
    }

    // Find added and modified shapes
    QSet<QString> seenIds;
    for (const auto &val : compShapes) {
        const auto obj = val.toObject();
        const auto id = obj[QStringLiteral("id")].toString();
        seenIds.insert(id);

        if (!baseById.contains(id)) {
            // Added
            DesignDiffEntry entry;
            entry.changeType = DesignDiffEntry::Added;
            entry.elementType = QStringLiteral("shape");
            entry.elementId = id;
            entry.afterState = obj;
            entry.description = QStringLiteral("Added shape ") + id;
            diff.changes.append(entry);
            diff.addedCount++;
        } else {
            // Check if modified (compare JSON documents)
            const auto &baseObj = baseById[id];
            if (QJsonDocument(baseObj) != QJsonDocument(obj)) {
                DesignDiffEntry entry;
                entry.changeType = DesignDiffEntry::Modified;
                entry.elementType = QStringLiteral("shape");
                entry.elementId = id;
                entry.beforeState = baseObj;
                entry.afterState = obj;
                entry.description = QStringLiteral("Modified shape ") + id;
                diff.changes.append(entry);
                diff.modifiedCount++;
            }
        }
    }

    // Find deleted shapes
    for (auto it = baseById.constBegin(); it != baseById.constEnd(); ++it) {
        if (!seenIds.contains(it.key())) {
            DesignDiffEntry entry;
            entry.changeType = DesignDiffEntry::Deleted;
            entry.elementType = QStringLiteral("shape");
            entry.elementId = it.key();
            entry.beforeState = it.value();
            entry.description = QStringLiteral("Deleted shape ") + it.key();
            diff.changes.append(entry);
            diff.deletedCount++;
        }
    }

    // Compare layers
    const auto baseLayers = baseDoc[QStringLiteral("layers")].toArray();
    const auto compLayers = compareDoc[QStringLiteral("layers")].toArray();

    QHash<QString, QJsonObject> baseLayersById;
    for (const auto &val : baseLayers) {
        const auto obj = val.toObject();
        baseLayersById[obj[QStringLiteral("name")].toString()] = obj;
    }

    QSet<QString> seenLayerNames;
    for (const auto &val : compLayers) {
        const auto obj = val.toObject();
        const auto name = obj[QStringLiteral("name")].toString();
        seenLayerNames.insert(name);

        if (!baseLayersById.contains(name)) {
            DesignDiffEntry entry;
            entry.changeType = DesignDiffEntry::Added;
            entry.elementType = QStringLiteral("layer");
            entry.elementId = name;
            entry.afterState = obj;
            entry.description = QStringLiteral("Added layer ") + name;
            diff.changes.append(entry);
            diff.addedCount++;
        } else if (QJsonDocument(baseLayersById[name]) != QJsonDocument(obj)) {
            DesignDiffEntry entry;
            entry.changeType = DesignDiffEntry::Modified;
            entry.elementType = QStringLiteral("layer");
            entry.elementId = name;
            entry.beforeState = baseLayersById[name];
            entry.afterState = obj;
            entry.description = QStringLiteral("Modified layer ") + name;
            diff.changes.append(entry);
            diff.modifiedCount++;
        }
    }

    for (auto it = baseLayersById.constBegin(); it != baseLayersById.constEnd(); ++it) {
        if (!seenLayerNames.contains(it.key())) {
            DesignDiffEntry entry;
            entry.changeType = DesignDiffEntry::Deleted;
            entry.elementType = QStringLiteral("layer");
            entry.elementId = it.key();
            entry.beforeState = it.value();
            entry.description = QStringLiteral("Deleted layer ") + it.key();
            diff.changes.append(entry);
            diff.deletedCount++;
        }
    }

    return diff;
}

QString OfflineSyncManager::diffSummary(const DesignDiff &diff)
{
    return QStringLiteral("%1 added, %2 modified, %3 deleted (%4 total changes)")
        .arg(diff.addedCount)
        .arg(diff.modifiedCount)
        .arg(diff.deletedCount)
        .arg(diff.changes.size());
}

// ── Activity feed ───────────────────────────────────────────────

void OfflineSyncManager::logActivity(const QString &action,
                                      const QString &details,
                                      const QPointF &location)
{
    ActivityEntry entry;
    entry.timestamp = QDateTime::currentDateTimeUtc();
    if (engine_) {
        entry.peerId = engine_->peerId();
        entry.peerName = engine_->localPeer().displayName;
    }
    entry.action = action;
    entry.details = details;
    entry.location = location;
    activityLog_.append(entry);
    emit activityLogged(entry);
}

QVector<ActivityEntry> OfflineSyncManager::recentActivity(int count) const
{
    const int start = static_cast<int>(std::max(qsizetype{0}, activityLog_.size() - count));
    return activityLog_.mid(start);
}

QVector<ActivityEntry> OfflineSyncManager::activitySince(
    const QDateTime &since) const
{
    QVector<ActivityEntry> result;
    for (const auto &entry : activityLog_) {
        if (entry.timestamp >= since)
            result.append(entry);
    }
    return result;
}

// ── Share links ─────────────────────────────────────────────────

ShareLink OfflineSyncManager::createShareLink(int permission, int maxUses)
{
    ShareLink link;
    link.linkId = QStringLiteral("link_%1").arg(nextLinkId_++);
    link.permission = permission;
    link.maxUses = maxUses;
    link.created = QDateTime::currentDateTimeUtc();
    link.active = true;
    link.url = QStringLiteral("axisglam://share/") + link.linkId;
    if (engine_)
        link.createdBy = engine_->peerId();

    shareLinks_.append(link);
    emit shareLinkCreated(link);
    return link;
}

bool OfflineSyncManager::revokeShareLink(const QString &linkId)
{
    for (auto &link : shareLinks_) {
        if (link.linkId == linkId) {
            link.active = false;
            return true;
        }
    }
    return false;
}

QVector<ShareLink> OfflineSyncManager::activeShareLinks() const
{
    QVector<ShareLink> result;
    for (const auto &link : shareLinks_) {
        if (link.active) result.append(link);
    }
    return result;
}

// ── Serialization ───────────────────────────────────────────────

QJsonObject OfflineSyncManager::toJson() const
{
    QJsonObject obj;

    QJsonArray pendingArr;
    for (const auto &offOp : pending_) {
        QJsonObject opObj;
        opObj[QStringLiteral("op")] = offOp.op.toJson();
        opObj[QStringLiteral("queuedAt")] = offOp.queuedAt.toString(Qt::ISODate);
        opObj[QStringLiteral("synced")] = offOp.synced;
        opObj[QStringLiteral("retryCount")] = offOp.retryCount;
        pendingArr.append(opObj);
    }
    obj[QStringLiteral("pending")] = pendingArr;

    QJsonArray linksArr;
    for (const auto &link : shareLinks_)
        linksArr.append(link.toJson());
    obj[QStringLiteral("shareLinks")] = linksArr;

    QJsonArray actArr;
    for (const auto &entry : activityLog_) {
        QJsonObject eObj;
        eObj[QStringLiteral("timestamp")] = entry.timestamp.toString(Qt::ISODate);
        eObj[QStringLiteral("peerId")] = entry.peerId;
        eObj[QStringLiteral("peerName")] = entry.peerName;
        eObj[QStringLiteral("action")] = entry.action;
        eObj[QStringLiteral("details")] = entry.details;
        actArr.append(eObj);
    }
    obj[QStringLiteral("activity")] = actArr;

    obj[QStringLiteral("nextLinkId")] = nextLinkId_;
    return obj;
}

void OfflineSyncManager::loadFromJson(const QJsonObject &obj)
{
    pending_.clear();
    const auto pendingArr = obj[QStringLiteral("pending")].toArray();
    for (const auto &val : pendingArr) {
        const auto opObj = val.toObject();
        OfflineOperation offOp;
        offOp.op = CrdtOperation::fromJson(
            opObj[QStringLiteral("op")].toObject());
        offOp.queuedAt = QDateTime::fromString(
            opObj[QStringLiteral("queuedAt")].toString(), Qt::ISODate);
        offOp.synced = opObj[QStringLiteral("synced")].toBool();
        offOp.retryCount = opObj[QStringLiteral("retryCount")].toInt();
        pending_.append(offOp);
    }

    shareLinks_.clear();
    const auto linksArr = obj[QStringLiteral("shareLinks")].toArray();
    for (const auto &val : linksArr)
        shareLinks_.append(ShareLink::fromJson(val.toObject()));

    activityLog_.clear();
    const auto actArr = obj[QStringLiteral("activity")].toArray();
    for (const auto &val : actArr) {
        const auto eObj = val.toObject();
        ActivityEntry entry;
        entry.timestamp = QDateTime::fromString(
            eObj[QStringLiteral("timestamp")].toString(), Qt::ISODate);
        entry.peerId = eObj[QStringLiteral("peerId")].toString();
        entry.peerName = eObj[QStringLiteral("peerName")].toString();
        entry.action = eObj[QStringLiteral("action")].toString();
        entry.details = eObj[QStringLiteral("details")].toString();
        activityLog_.append(entry);
    }

    nextLinkId_ = obj[QStringLiteral("nextLinkId")].toInt(1);
}

} // namespace laserapp
