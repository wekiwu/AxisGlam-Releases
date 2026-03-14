// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include <QDateTime>
#include <QHash>
#include <QJsonObject>
#include <QObject>
#include <QPointF>
#include <QString>
#include <QVector>
#include <QColor>

#ifdef LASERAPP_USE_QT_WEBSOCKETS
#include <QWebSocket>
#endif

namespace laserapp {

// ═══════════════════════════════════════════════════════════════
//  CRDT Operations for Conflict-Free Concurrent Editing
// ═══════════════════════════════════════════════════════════════

/// Lamport timestamp for causal ordering of operations.
struct VectorClock {
    QHash<QString, quint64> clocks; ///< peerId → counter

    void increment(const QString &peerId);
    bool happensBefore(const VectorClock &other) const;
    VectorClock merge(const VectorClock &other) const;
    QJsonObject toJson() const;
    static VectorClock fromJson(const QJsonObject &obj);
};

/// A single operation (insert/modify/delete) on the shared document.
struct CrdtOperation {
    enum Type {
        InsertShape,
        ModifyShape,
        DeleteShape,
        InsertLayer,
        ModifyLayer,
        DeleteLayer,
        MoveShape,
        ReorderLayers,
        ModifyDocument   ///< Global document properties
    };

    QString operationId;     ///< Globally unique
    QString peerId;          ///< Who created this op
    Type type = InsertShape;
    VectorClock timestamp;

    // Payload
    QString targetId;        ///< Shape/layer ID being affected
    QJsonObject beforeState; ///< For undo
    QJsonObject afterState;  ///< New state
    QJsonObject delta;       ///< Incremental changes only

    QJsonObject toJson() const;
    static CrdtOperation fromJson(const QJsonObject &obj);
};

// ═══════════════════════════════════════════════════════════════
//  Peer Presence
// ═══════════════════════════════════════════════════════════════

struct CollabPeer {
    QString peerId;
    QString displayName;
    QColor cursorColor;
    QPointF cursorPosition;
    QVector<int> selectedShapeIndices;
    QDateTime lastSeen;
    bool isConnected = true;
    QString role;    ///< "owner", "editor", "viewer", "commenter"
};

// ═══════════════════════════════════════════════════════════════
//  Annotations & Comments
// ═══════════════════════════════════════════════════════════════

struct CollabComment {
    QString commentId;
    QString authorId;
    QString authorName;
    QDateTime timestamp;
    QString text;

    // Anchoring
    QPointF anchorPosition;          ///< Where on canvas
    int anchorShapeIndex = -1;       ///< Attached to shape (-1 = floating)
    QString anchorLayerId;

    // Thread
    QString parentCommentId;         ///< For replies
    bool resolved = false;
    QString resolvedBy;
    QDateTime resolvedAt;

    QJsonObject toJson() const;
    static CollabComment fromJson(const QJsonObject &obj);
};

// ═══════════════════════════════════════════════════════════════
//  Approval Workflow
// ═══════════════════════════════════════════════════════════════

enum class ApprovalStatus { Pending, Approved, ChangesRequested, Rejected };

struct ApprovalRequest {
    QString requestId;
    QString requestedBy;
    QDateTime requestedAt;
    QString description;

    struct Vote {
        QString reviewerId;
        QString reviewerName;
        ApprovalStatus status = ApprovalStatus::Pending;
        QString comment;
        QDateTime votedAt;
    };
    QVector<Vote> votes;

    ApprovalStatus overallStatus() const;
    QJsonObject toJson() const;
    static ApprovalRequest fromJson(const QJsonObject &obj);
};

// ═══════════════════════════════════════════════════════════════
//  Collaboration Engine
// ═══════════════════════════════════════════════════════════════

class CollaborationEngine : public QObject {
    Q_OBJECT
public:
    explicit CollaborationEngine(QObject *parent = nullptr);
    ~CollaborationEngine() override;

    // ── Connection ──
    void connectToRoom(const QString &serverUrl, const QString &roomId,
                       const QString &displayName);
    void disconnect();
    bool isConnected() const;
    QString peerId() const;
    QString roomId() const;

    // ── Operations (outgoing) ──
    void broadcastOperation(const CrdtOperation &op);
    void sendCursorPosition(const QPointF &pos);
    void sendSelection(const QVector<int> &shapeIndices);

    // ── Comments ──
    void addComment(const QString &text, const QPointF &position,
                    int shapeIndex = -1);
    void replyToComment(const QString &parentId, const QString &text);
    void resolveComment(const QString &commentId);
    void deleteComment(const QString &commentId);
    const QVector<CollabComment> &comments() const;

    // ── Approvals ──
    QString requestApproval(const QString &description);
    void submitVote(const QString &requestId, ApprovalStatus status,
                    const QString &comment = {});
    const QVector<ApprovalRequest> &approvalRequests() const;

    // ── Peer Awareness ──
    const QVector<CollabPeer> &peers() const;
    CollabPeer localPeer() const;

    // ── Permissions ──
    enum class Permission { View, Comment, Edit, Admin };
    void setPermission(const QString &peerId, Permission perm);
    Permission peerPermission(const QString &peerId) const;
    bool canEdit() const;

    // ── History / Audit Trail ──
    struct AuditEntry {
        QDateTime timestamp;
        QString peerId;
        QString peerName;
        QString action;
        QString details;
    };
    const QVector<AuditEntry> &auditTrail() const;

    // ── Version Branches ──
    void createBranch(const QString &name);
    void switchBranch(const QString &name);
    void mergeBranch(const QString &sourceBranch);
    QString currentBranch() const;
    QStringList branchNames() const;

    // ── CRDT ──
    /// Apply a remote operation, resolving conflicts via vector clocks.
    void applyRemoteOperation(const CrdtOperation &op);
    const QVector<CrdtOperation> &operationLog() const;

signals:
    void connected();
    void disconnected();
    void connectionError(const QString &error);

    void peerJoined(const CollabPeer &peer);
    void peerLeft(const QString &peerId);
    void peerCursorMoved(const QString &peerId, const QPointF &pos);
    void peerSelectionChanged(const QString &peerId,
                               const QVector<int> &indices);

    void remoteOperationReceived(const CrdtOperation &op);
    void operationConflict(const CrdtOperation &local,
                            const CrdtOperation &remote);

    void commentAdded(const CollabComment &comment);
    void commentResolved(const QString &commentId);
    void commentDeleted(const QString &commentId);

    void approvalRequested(const ApprovalRequest &request);
    void approvalVoteReceived(const QString &requestId, const QString &reviewerId);

    void branchCreated(const QString &name);
    void branchSwitched(const QString &name);

private slots:
#ifdef LASERAPP_USE_QT_WEBSOCKETS
    void onWsConnected();
    void onWsDisconnected();
    void onWsTextReceived(const QString &message);
    void onWsError();
#endif

private:
    void sendMessage(const QJsonObject &msg);
    void handleMessage(const QJsonObject &msg);
    void addAuditEntry(const QString &action, const QString &details);

    /// Conflict resolution: last-writer-wins using vector clocks.
    bool shouldAcceptRemoteOp(const CrdtOperation &op) const;

    QString peerId_;
    QString displayName_;
    QString roomId_;
    bool connected_ = false;

    QVector<CollabPeer> peers_;
    QVector<CollabComment> comments_;
    QVector<ApprovalRequest> approvals_;
    QVector<CrdtOperation> opLog_;
    QVector<AuditEntry> auditTrail_;
    VectorClock localClock_;

    QHash<QString, Permission> permissions_;
    QString currentBranch_ = QStringLiteral("main");
    QStringList branches_ = {QStringLiteral("main")};

#ifdef LASERAPP_USE_QT_WEBSOCKETS
    QWebSocket *ws_ = nullptr;
#endif
};

} // namespace laserapp
