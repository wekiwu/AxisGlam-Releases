// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include <QColor>
#include <QDateTime>
#include <QJsonObject>
#include <QObject>
#include <QPointF>
#include <QString>
#include <QVector>

#include "collaboration_engine.h"

namespace laserapp {

// ═══════════════════════════════════════════════════════════════════
// Offline Operation (queued when disconnected)
// ═══════════════════════════════════════════════════════════════════

struct OfflineOperation {
    CrdtOperation op;
    QDateTime queuedAt;
    bool synced = false;
    int retryCount = 0;
};

// ═══════════════════════════════════════════════════════════════════
// Design Diff (version comparison)
// ═══════════════════════════════════════════════════════════════════

struct DesignDiffEntry {
    enum ChangeType { Added, Modified, Deleted, Moved, Reordered };
    ChangeType changeType = Added;
    QString elementType;     // "shape", "layer", "annotation"
    QString elementId;
    QString description;
    QJsonObject beforeState;
    QJsonObject afterState;
    QPointF location;
};

struct DesignDiff {
    QVector<DesignDiffEntry> changes;
    int addedCount = 0;
    int modifiedCount = 0;
    int deletedCount = 0;
    QDateTime baseTimestamp;
    QDateTime compareTimestamp;
    QString baseVersion;
    QString compareVersion;
};

// ═══════════════════════════════════════════════════════════════════
// Follow Mode State
// ═══════════════════════════════════════════════════════════════════

struct FollowState {
    bool following = false;
    QString targetPeerId;
    QPointF viewCenter;
    double viewScale = 1.0;
    QDateTime lastUpdate;
};

// ═══════════════════════════════════════════════════════════════════
// Activity Feed Entry
// ═══════════════════════════════════════════════════════════════════

struct ActivityEntry {
    QDateTime timestamp;
    QString peerId;
    QString peerName;
    QString action;      // "edited shape", "added layer", "commented"
    QString details;
    QPointF location;
    QColor peerColor;
};

// ═══════════════════════════════════════════════════════════════════
// Share Link
// ═══════════════════════════════════════════════════════════════════

struct ShareLink {
    QString linkId;
    QString url;
    int permission = 0;     // maps to CollaborationEngine::Permission
    QDateTime created;
    QDateTime expiresAt;
    QString createdBy;
    int maxUses = 0;         // 0 = unlimited
    int currentUses = 0;
    bool active = true;
    bool hasPassword = false;

    QJsonObject toJson() const;
    static ShareLink fromJson(const QJsonObject &obj);
};

// ═══════════════════════════════════════════════════════════════════
// Offline Sync Manager
// ═══════════════════════════════════════════════════════════════════

class OfflineSyncManager : public QObject {
    Q_OBJECT
public:
    explicit OfflineSyncManager(CollaborationEngine *engine,
                                QObject *parent = nullptr);

    // ── Offline operation buffer ────────────────────────────────
    void queueOperation(const CrdtOperation &op);
    int pendingCount() const;
    QVector<OfflineOperation> pendingOperations() const;
    void clearPending();

    // ── Sync ────────────────────────────────────────────────────
    void syncPending();
    bool isSyncing() const;

    // ── Follow mode ─────────────────────────────────────────────
    void startFollowing(const QString &peerId);
    void stopFollowing();
    FollowState followState() const;

    // ── Design diff ─────────────────────────────────────────────
    static DesignDiff computeDiff(const QJsonObject &baseDoc,
                                  const QJsonObject &compareDoc);
    static QString diffSummary(const DesignDiff &diff);

    // ── Activity feed ───────────────────────────────────────────
    void logActivity(const QString &action, const QString &details,
                     const QPointF &location = {});
    QVector<ActivityEntry> recentActivity(int count = 50) const;
    QVector<ActivityEntry> activitySince(const QDateTime &since) const;

    // ── Share links ─────────────────────────────────────────────
    ShareLink createShareLink(int permission, int maxUses = 0);
    bool revokeShareLink(const QString &linkId);
    QVector<ShareLink> activeShareLinks() const;

    // ── Serialization ───────────────────────────────────────────
    QJsonObject toJson() const;
    void loadFromJson(const QJsonObject &obj);

signals:
    void syncStarted();
    void syncCompleted(int syncedCount, int failedCount);
    void syncFailed(const QString &error);
    void followViewChanged(const QPointF &center, double scale);
    void activityLogged(const ActivityEntry &entry);
    void shareLinkCreated(const ShareLink &link);

private slots:
    void onPeerCursorMoved(const QString &peerId, const QPointF &pos);

private:
    CollaborationEngine *engine_ = nullptr;
    QVector<OfflineOperation> pending_;
    QVector<ActivityEntry> activityLog_;
    QVector<ShareLink> shareLinks_;
    FollowState followState_;
    bool syncing_ = false;
    int nextLinkId_ = 1;
};

} // namespace laserapp
