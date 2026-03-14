// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "collaboration_engine.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QUuid>

namespace laserapp {

// ═══════════════════════════════════════════════════════════════
//  VectorClock
// ═══════════════════════════════════════════════════════════════

void VectorClock::increment(const QString &peerId)
{
    clocks[peerId] = clocks.value(peerId, 0) + 1;
}

bool VectorClock::happensBefore(const VectorClock &other) const
{
    bool strictlyLess = false;
    for (auto it = clocks.cbegin(); it != clocks.cend(); ++it) {
        quint64 otherVal = other.clocks.value(it.key(), 0);
        if (it.value() > otherVal) return false;
        if (it.value() < otherVal) strictlyLess = true;
    }
    // Check keys in other that don't exist in this
    for (auto it = other.clocks.cbegin(); it != other.clocks.cend(); ++it) {
        if (!clocks.contains(it.key()) && it.value() > 0)
            strictlyLess = true;
    }
    return strictlyLess;
}

VectorClock VectorClock::merge(const VectorClock &other) const
{
    VectorClock result = *this;
    for (auto it = other.clocks.cbegin(); it != other.clocks.cend(); ++it) {
        result.clocks[it.key()] = std::max(result.clocks.value(it.key(), 0),
                                            it.value());
    }
    return result;
}

QJsonObject VectorClock::toJson() const
{
    QJsonObject obj;
    for (auto it = clocks.cbegin(); it != clocks.cend(); ++it)
        obj[it.key()] = static_cast<qint64>(it.value());
    return obj;
}

VectorClock VectorClock::fromJson(const QJsonObject &obj)
{
    VectorClock vc;
    for (auto it = obj.begin(); it != obj.end(); ++it)
        vc.clocks[it.key()] = static_cast<quint64>(it.value().toInteger());
    return vc;
}

// ═══════════════════════════════════════════════════════════════
//  CrdtOperation
// ═══════════════════════════════════════════════════════════════

QJsonObject CrdtOperation::toJson() const
{
    QJsonObject obj;
    obj[QStringLiteral("id")] = operationId;
    obj[QStringLiteral("peer")] = peerId;
    obj[QStringLiteral("type")] = static_cast<int>(type);
    obj[QStringLiteral("clock")] = timestamp.toJson();
    obj[QStringLiteral("target")] = targetId;
    if (!beforeState.isEmpty())
        obj[QStringLiteral("before")] = beforeState;
    if (!afterState.isEmpty())
        obj[QStringLiteral("after")] = afterState;
    if (!delta.isEmpty())
        obj[QStringLiteral("delta")] = delta;
    return obj;
}

CrdtOperation CrdtOperation::fromJson(const QJsonObject &obj)
{
    CrdtOperation op;
    op.operationId = obj[QStringLiteral("id")].toString();
    op.peerId = obj[QStringLiteral("peer")].toString();
    op.type = static_cast<CrdtOperation::Type>(
        obj[QStringLiteral("type")].toInt());
    op.timestamp = VectorClock::fromJson(
        obj[QStringLiteral("clock")].toObject());
    op.targetId = obj[QStringLiteral("target")].toString();
    op.beforeState = obj[QStringLiteral("before")].toObject();
    op.afterState = obj[QStringLiteral("after")].toObject();
    op.delta = obj[QStringLiteral("delta")].toObject();
    return op;
}

// ═══════════════════════════════════════════════════════════════
//  CollabComment
// ═══════════════════════════════════════════════════════════════

QJsonObject CollabComment::toJson() const
{
    QJsonObject obj;
    obj[QStringLiteral("id")] = commentId;
    obj[QStringLiteral("author")] = authorId;
    obj[QStringLiteral("name")] = authorName;
    obj[QStringLiteral("time")] = timestamp.toString(Qt::ISODate);
    obj[QStringLiteral("text")] = text;
    obj[QStringLiteral("ax")] = anchorPosition.x();
    obj[QStringLiteral("ay")] = anchorPosition.y();
    obj[QStringLiteral("shape")] = anchorShapeIndex;
    obj[QStringLiteral("layer")] = anchorLayerId;
    obj[QStringLiteral("parent")] = parentCommentId;
    obj[QStringLiteral("resolved")] = resolved;
    if (resolved) {
        obj[QStringLiteral("resolvedBy")] = resolvedBy;
        obj[QStringLiteral("resolvedAt")] = resolvedAt.toString(Qt::ISODate);
    }
    return obj;
}

CollabComment CollabComment::fromJson(const QJsonObject &obj)
{
    CollabComment c;
    c.commentId = obj[QStringLiteral("id")].toString();
    c.authorId = obj[QStringLiteral("author")].toString();
    c.authorName = obj[QStringLiteral("name")].toString();
    c.timestamp = QDateTime::fromString(
        obj[QStringLiteral("time")].toString(), Qt::ISODate);
    c.text = obj[QStringLiteral("text")].toString();
    c.anchorPosition = {obj[QStringLiteral("ax")].toDouble(),
                        obj[QStringLiteral("ay")].toDouble()};
    c.anchorShapeIndex = obj[QStringLiteral("shape")].toInt(-1);
    c.anchorLayerId = obj[QStringLiteral("layer")].toString();
    c.parentCommentId = obj[QStringLiteral("parent")].toString();
    c.resolved = obj[QStringLiteral("resolved")].toBool();
    c.resolvedBy = obj[QStringLiteral("resolvedBy")].toString();
    c.resolvedAt = QDateTime::fromString(
        obj[QStringLiteral("resolvedAt")].toString(), Qt::ISODate);
    return c;
}

// ═══════════════════════════════════════════════════════════════
//  ApprovalRequest
// ═══════════════════════════════════════════════════════════════

ApprovalStatus ApprovalRequest::overallStatus() const
{
    if (votes.isEmpty())
        return ApprovalStatus::Pending;

    bool anyChanges = false;
    bool anyReject = false;
    bool allApproved = true;

    for (const auto &v : votes) {
        if (v.status == ApprovalStatus::Rejected)
            anyReject = true;
        if (v.status == ApprovalStatus::ChangesRequested)
            anyChanges = true;
        if (v.status != ApprovalStatus::Approved)
            allApproved = false;
    }
    if (anyReject)
        return ApprovalStatus::Rejected;
    if (anyChanges)
        return ApprovalStatus::ChangesRequested;
    if (allApproved)
        return ApprovalStatus::Approved;
    return ApprovalStatus::Pending;
}

QJsonObject ApprovalRequest::toJson() const
{
    QJsonObject obj;
    obj[QStringLiteral("id")] = requestId;
    obj[QStringLiteral("by")] = requestedBy;
    obj[QStringLiteral("at")] = requestedAt.toString(Qt::ISODate);
    obj[QStringLiteral("desc")] = description;
    QJsonArray va;
    for (const auto &v : votes) {
        QJsonObject vo;
        vo[QStringLiteral("reviewer")] = v.reviewerId;
        vo[QStringLiteral("name")] = v.reviewerName;
        vo[QStringLiteral("status")] = static_cast<int>(v.status);
        vo[QStringLiteral("comment")] = v.comment;
        vo[QStringLiteral("at")] = v.votedAt.toString(Qt::ISODate);
        va.append(vo);
    }
    obj[QStringLiteral("votes")] = va;
    return obj;
}

ApprovalRequest ApprovalRequest::fromJson(const QJsonObject &obj)
{
    ApprovalRequest req;
    req.requestId = obj[QStringLiteral("id")].toString();
    req.requestedBy = obj[QStringLiteral("by")].toString();
    req.requestedAt = QDateTime::fromString(
        obj[QStringLiteral("at")].toString(), Qt::ISODate);
    req.description = obj[QStringLiteral("desc")].toString();
    const auto va = obj[QStringLiteral("votes")].toArray();
    for (const auto &v : va) {
        auto vo = v.toObject();
        ApprovalRequest::Vote vote;
        vote.reviewerId = vo[QStringLiteral("reviewer")].toString();
        vote.reviewerName = vo[QStringLiteral("name")].toString();
        vote.status = static_cast<ApprovalStatus>(
            vo[QStringLiteral("status")].toInt());
        vote.comment = vo[QStringLiteral("comment")].toString();
        vote.votedAt = QDateTime::fromString(
            vo[QStringLiteral("at")].toString(), Qt::ISODate);
        req.votes.append(vote);
    }
    return req;
}

// ═══════════════════════════════════════════════════════════════
//  CollaborationEngine
// ═══════════════════════════════════════════════════════════════

CollaborationEngine::CollaborationEngine(QObject *parent)
    : QObject(parent)
    , peerId_(QUuid::createUuid().toString(QUuid::WithoutBraces))
{
    branches_ = {QStringLiteral("main")};
    currentBranch_ = QStringLiteral("main");
}

CollaborationEngine::~CollaborationEngine()
{
    disconnect();
}

// ── Connection ──────────────────────────────────────────────

void CollaborationEngine::connectToRoom(const QString &serverUrl,
                                         const QString &roomId,
                                         const QString &displayName)
{
    displayName_ = displayName;
    roomId_ = roomId;

#ifdef LASERAPP_USE_QT_WEBSOCKETS
    if (ws_) {
        ws_->close();
        ws_->deleteLater();
    }

    ws_ = new QWebSocket(QString(), QWebSocketProtocol::VersionLatest, this);
    QObject::connect(ws_, &QWebSocket::connected,
                     this, &CollaborationEngine::onWsConnected);
    QObject::connect(ws_, &QWebSocket::disconnected,
                     this, &CollaborationEngine::onWsDisconnected);
    QObject::connect(ws_, &QWebSocket::textMessageReceived,
                     this, &CollaborationEngine::onWsTextReceived);
    // Use errorOccurred for Qt 6
    QObject::connect(ws_, &QWebSocket::errorOccurred,
                     this, &CollaborationEngine::onWsError);

    // Sanitize URL — ensure it ends with the room path
    QString url = serverUrl;
    if (!url.endsWith(QLatin1Char('/')))
        url += QLatin1Char('/');
    url += QStringLiteral("collab/") + roomId;

    ws_->open(QUrl(url));
#else
    Q_UNUSED(serverUrl)
    emit connectionError(QStringLiteral("WebSocket support not available"));
#endif
}

void CollaborationEngine::disconnect()
{
#ifdef LASERAPP_USE_QT_WEBSOCKETS
    if (ws_) {
        ws_->close();
        ws_->deleteLater();
        ws_ = nullptr;
    }
#endif
    connected_ = false;
}

bool CollaborationEngine::isConnected() const { return connected_; }
QString CollaborationEngine::peerId() const { return peerId_; }
QString CollaborationEngine::roomId() const { return roomId_; }

// ── WebSocket Handlers ──────────────────────────────────────

#ifdef LASERAPP_USE_QT_WEBSOCKETS
void CollaborationEngine::onWsConnected()
{
    connected_ = true;
    addAuditEntry(QStringLiteral("connected"),
                  QStringLiteral("Joined room ") + roomId_);

    // Announce presence
    QJsonObject msg;
    msg[QStringLiteral("type")] = QStringLiteral("join");
    msg[QStringLiteral("peer")] = peerId_;
    msg[QStringLiteral("name")] = displayName_;
    sendMessage(msg);

    emit connected();
}

void CollaborationEngine::onWsDisconnected()
{
    connected_ = false;
    addAuditEntry(QStringLiteral("disconnected"), {});
    emit disconnected();
}

void CollaborationEngine::onWsTextReceived(const QString &message)
{
    QJsonParseError err;
    auto doc = QJsonDocument::fromJson(message.toUtf8(), &err);
    if (err.error != QJsonParseError::NoError)
        return;
    handleMessage(doc.object());
}

void CollaborationEngine::onWsError()
{
    if (ws_)
        emit connectionError(ws_->errorString());
}
#endif

// ── Message Routing ─────────────────────────────────────────

void CollaborationEngine::sendMessage(const QJsonObject &msg)
{
#ifdef LASERAPP_USE_QT_WEBSOCKETS
    if (!ws_ || !connected_)
        return;
    ws_->sendTextMessage(
        QString::fromUtf8(QJsonDocument(msg).toJson(QJsonDocument::Compact)));
#else
    Q_UNUSED(msg)
#endif
}

void CollaborationEngine::handleMessage(const QJsonObject &msg)
{
    const auto type = msg[QStringLiteral("type")].toString();

    if (type == QLatin1String("join")) {
        CollabPeer peer;
        peer.peerId = msg[QStringLiteral("peer")].toString();
        peer.displayName = msg[QStringLiteral("name")].toString();
        peer.lastSeen = QDateTime::currentDateTimeUtc();
        // Assign a deterministic color based on peer hash
        const uint hash = qHash(peer.peerId);
        peer.cursorColor = QColor::fromHsv(
            static_cast<int>(hash % 360), 200, 220);
        peers_.append(peer);
        addAuditEntry(QStringLiteral("peer_joined"), peer.displayName);
        emit peerJoined(peer);

    } else if (type == QLatin1String("leave")) {
        const auto pid = msg[QStringLiteral("peer")].toString();
        peers_.erase(std::remove_if(peers_.begin(), peers_.end(),
            [&](const CollabPeer &p) { return p.peerId == pid; }),
            peers_.end());
        addAuditEntry(QStringLiteral("peer_left"), pid);
        emit peerLeft(pid);

    } else if (type == QLatin1String("cursor")) {
        const auto pid = msg[QStringLiteral("peer")].toString();
        QPointF pos(msg[QStringLiteral("x")].toDouble(),
                    msg[QStringLiteral("y")].toDouble());
        for (auto &p : peers_) {
            if (p.peerId == pid) {
                p.cursorPosition = pos;
                p.lastSeen = QDateTime::currentDateTimeUtc();
                break;
            }
        }
        emit peerCursorMoved(pid, pos);

    } else if (type == QLatin1String("selection")) {
        const auto pid = msg[QStringLiteral("peer")].toString();
        QVector<int> indices;
        const auto arr = msg[QStringLiteral("indices")].toArray();
        for (const auto &v : arr)
            indices.append(v.toInt());
        for (auto &p : peers_) {
            if (p.peerId == pid) {
                p.selectedShapeIndices = indices;
                break;
            }
        }
        emit peerSelectionChanged(pid, indices);

    } else if (type == QLatin1String("op")) {
        auto op = CrdtOperation::fromJson(
            msg[QStringLiteral("data")].toObject());
        applyRemoteOperation(op);

    } else if (type == QLatin1String("comment")) {
        auto c = CollabComment::fromJson(
            msg[QStringLiteral("data")].toObject());
        comments_.append(c);
        addAuditEntry(QStringLiteral("comment_added"), c.authorName);
        emit commentAdded(c);

    } else if (type == QLatin1String("comment_resolve")) {
        const auto cid = msg[QStringLiteral("commentId")].toString();
        for (auto &c : comments_) {
            if (c.commentId == cid) {
                c.resolved = true;
                c.resolvedBy = msg[QStringLiteral("peer")].toString();
                c.resolvedAt = QDateTime::currentDateTimeUtc();
                break;
            }
        }
        emit commentResolved(cid);

    } else if (type == QLatin1String("comment_delete")) {
        const auto cid = msg[QStringLiteral("commentId")].toString();
        comments_.erase(std::remove_if(comments_.begin(), comments_.end(),
            [&](const CollabComment &c) { return c.commentId == cid; }),
            comments_.end());
        emit commentDeleted(cid);

    } else if (type == QLatin1String("approval")) {
        auto req = ApprovalRequest::fromJson(
            msg[QStringLiteral("data")].toObject());
        approvals_.append(req);
        emit approvalRequested(req);

    } else if (type == QLatin1String("vote")) {
        const auto rid = msg[QStringLiteral("requestId")].toString();
        const auto reviewerId = msg[QStringLiteral("reviewer")].toString();
        for (auto &a : approvals_) {
            if (a.requestId == rid) {
                ApprovalRequest::Vote vote;
                vote.reviewerId = reviewerId;
                vote.status = static_cast<ApprovalStatus>(
                    msg[QStringLiteral("status")].toInt());
                vote.comment = msg[QStringLiteral("comment")].toString();
                vote.votedAt = QDateTime::currentDateTimeUtc();
                a.votes.append(vote);
                emit approvalVoteReceived(rid, reviewerId);
                break;
            }
        }
    }
}

// ── Operations ──────────────────────────────────────────────

void CollaborationEngine::broadcastOperation(const CrdtOperation &op)
{
    localClock_.increment(peerId_);
    CrdtOperation stamped = op;
    stamped.peerId = peerId_;
    stamped.timestamp = localClock_;
    if (stamped.operationId.isEmpty())
        stamped.operationId = QUuid::createUuid().toString(QUuid::WithoutBraces);
    opLog_.append(stamped);

    QJsonObject msg;
    msg[QStringLiteral("type")] = QStringLiteral("op");
    msg[QStringLiteral("data")] = stamped.toJson();
    sendMessage(msg);

    addAuditEntry(QStringLiteral("op_broadcast"),
                  QString::number(static_cast<int>(op.type))
                  + QStringLiteral(" on ") + op.targetId);
}

void CollaborationEngine::sendCursorPosition(const QPointF &pos)
{
    QJsonObject msg;
    msg[QStringLiteral("type")] = QStringLiteral("cursor");
    msg[QStringLiteral("peer")] = peerId_;
    msg[QStringLiteral("x")] = pos.x();
    msg[QStringLiteral("y")] = pos.y();
    sendMessage(msg);
}

void CollaborationEngine::sendSelection(const QVector<int> &shapeIndices)
{
    QJsonObject msg;
    msg[QStringLiteral("type")] = QStringLiteral("selection");
    msg[QStringLiteral("peer")] = peerId_;
    QJsonArray arr;
    for (int idx : shapeIndices)
        arr.append(idx);
    msg[QStringLiteral("indices")] = arr;
    sendMessage(msg);
}

// ── Comments ────────────────────────────────────────────────

void CollaborationEngine::addComment(const QString &text,
                                      const QPointF &position,
                                      int shapeIndex)
{
    CollabComment c;
    c.commentId = QUuid::createUuid().toString(QUuid::WithoutBraces);
    c.authorId = peerId_;
    c.authorName = displayName_;
    c.timestamp = QDateTime::currentDateTimeUtc();
    c.text = text;
    c.anchorPosition = position;
    c.anchorShapeIndex = shapeIndex;
    comments_.append(c);

    QJsonObject msg;
    msg[QStringLiteral("type")] = QStringLiteral("comment");
    msg[QStringLiteral("data")] = c.toJson();
    sendMessage(msg);

    addAuditEntry(QStringLiteral("comment_add"), text.left(50));
    emit commentAdded(c);
}

void CollaborationEngine::replyToComment(const QString &parentId,
                                          const QString &text)
{
    CollabComment c;
    c.commentId = QUuid::createUuid().toString(QUuid::WithoutBraces);
    c.authorId = peerId_;
    c.authorName = displayName_;
    c.timestamp = QDateTime::currentDateTimeUtc();
    c.text = text;
    c.parentCommentId = parentId;

    // Inherit anchor from parent
    for (const auto &parent : comments_) {
        if (parent.commentId == parentId) {
            c.anchorPosition = parent.anchorPosition;
            c.anchorShapeIndex = parent.anchorShapeIndex;
            c.anchorLayerId = parent.anchorLayerId;
            break;
        }
    }
    comments_.append(c);

    QJsonObject msg;
    msg[QStringLiteral("type")] = QStringLiteral("comment");
    msg[QStringLiteral("data")] = c.toJson();
    sendMessage(msg);

    emit commentAdded(c);
}

void CollaborationEngine::resolveComment(const QString &commentId)
{
    for (auto &c : comments_) {
        if (c.commentId == commentId) {
            c.resolved = true;
            c.resolvedBy = peerId_;
            c.resolvedAt = QDateTime::currentDateTimeUtc();
            break;
        }
    }
    QJsonObject msg;
    msg[QStringLiteral("type")] = QStringLiteral("comment_resolve");
    msg[QStringLiteral("commentId")] = commentId;
    msg[QStringLiteral("peer")] = peerId_;
    sendMessage(msg);
    emit commentResolved(commentId);
}

void CollaborationEngine::deleteComment(const QString &commentId)
{
    comments_.erase(std::remove_if(comments_.begin(), comments_.end(),
        [&](const CollabComment &c) { return c.commentId == commentId; }),
        comments_.end());
    QJsonObject msg;
    msg[QStringLiteral("type")] = QStringLiteral("comment_delete");
    msg[QStringLiteral("commentId")] = commentId;
    sendMessage(msg);
    emit commentDeleted(commentId);
}

const QVector<CollabComment> &CollaborationEngine::comments() const
{
    return comments_;
}

// ── Approvals ───────────────────────────────────────────────

QString CollaborationEngine::requestApproval(const QString &description)
{
    ApprovalRequest req;
    req.requestId = QUuid::createUuid().toString(QUuid::WithoutBraces);
    req.requestedBy = peerId_;
    req.requestedAt = QDateTime::currentDateTimeUtc();
    req.description = description;
    approvals_.append(req);

    QJsonObject msg;
    msg[QStringLiteral("type")] = QStringLiteral("approval");
    msg[QStringLiteral("data")] = req.toJson();
    sendMessage(msg);

    addAuditEntry(QStringLiteral("approval_request"), description);
    emit approvalRequested(req);
    return req.requestId;
}

void CollaborationEngine::submitVote(const QString &requestId,
                                      ApprovalStatus status,
                                      const QString &comment)
{
    for (auto &a : approvals_) {
        if (a.requestId == requestId) {
            ApprovalRequest::Vote vote;
            vote.reviewerId = peerId_;
            vote.reviewerName = displayName_;
            vote.status = status;
            vote.comment = comment;
            vote.votedAt = QDateTime::currentDateTimeUtc();
            a.votes.append(vote);
            break;
        }
    }

    QJsonObject msg;
    msg[QStringLiteral("type")] = QStringLiteral("vote");
    msg[QStringLiteral("requestId")] = requestId;
    msg[QStringLiteral("reviewer")] = peerId_;
    msg[QStringLiteral("status")] = static_cast<int>(status);
    msg[QStringLiteral("comment")] = comment;
    sendMessage(msg);

    addAuditEntry(QStringLiteral("approval_vote"),
                  requestId + QStringLiteral(" → ")
                  + QString::number(static_cast<int>(status)));
    emit approvalVoteReceived(requestId, peerId_);
}

const QVector<ApprovalRequest> &CollaborationEngine::approvalRequests() const
{
    return approvals_;
}

// ── Peers ───────────────────────────────────────────────────

const QVector<CollabPeer> &CollaborationEngine::peers() const
{
    return peers_;
}

CollabPeer CollaborationEngine::localPeer() const
{
    CollabPeer p;
    p.peerId = peerId_;
    p.displayName = displayName_;
    p.isConnected = connected_;
    return p;
}

// ── Permissions ─────────────────────────────────────────────

void CollaborationEngine::setPermission(const QString &peerId,
                                         Permission perm)
{
    permissions_[peerId] = perm;
    addAuditEntry(QStringLiteral("permission_change"),
                  peerId + QStringLiteral(" → ")
                  + QString::number(static_cast<int>(perm)));
}

CollaborationEngine::Permission
CollaborationEngine::peerPermission(const QString &peerId) const
{
    return permissions_.value(peerId, Permission::View);
}

bool CollaborationEngine::canEdit() const
{
    auto perm = permissions_.value(peerId_, Permission::Edit);
    return perm == Permission::Edit || perm == Permission::Admin;
}

// ── Audit Trail ─────────────────────────────────────────────

void CollaborationEngine::addAuditEntry(const QString &action,
                                         const QString &details)
{
    AuditEntry entry;
    entry.timestamp = QDateTime::currentDateTimeUtc();
    entry.peerId = peerId_;
    entry.peerName = displayName_;
    entry.action = action;
    entry.details = details;
    auditTrail_.append(entry);
}

const QVector<CollaborationEngine::AuditEntry> &
CollaborationEngine::auditTrail() const
{
    return auditTrail_;
}

// ── Branches ────────────────────────────────────────────────

void CollaborationEngine::createBranch(const QString &name)
{
    if (!branches_.contains(name)) {
        branches_.append(name);
        addAuditEntry(QStringLiteral("branch_create"), name);
        emit branchCreated(name);
    }
}

void CollaborationEngine::switchBranch(const QString &name)
{
    if (branches_.contains(name) && name != currentBranch_) {
        currentBranch_ = name;
        addAuditEntry(QStringLiteral("branch_switch"), name);
        emit branchSwitched(name);
    }
}

void CollaborationEngine::mergeBranch(const QString &sourceBranch)
{
    addAuditEntry(QStringLiteral("branch_merge"),
                  sourceBranch + QStringLiteral(" → ") + currentBranch_);
}

QString CollaborationEngine::currentBranch() const { return currentBranch_; }
QStringList CollaborationEngine::branchNames() const { return branches_; }

// ── CRDT ────────────────────────────────────────────────────

bool CollaborationEngine::shouldAcceptRemoteOp(const CrdtOperation &op) const
{
    // Check for duplicate
    for (const auto &existing : opLog_) {
        if (existing.operationId == op.operationId)
            return false;
    }

    // Find concurrent local ops on same target
    for (int i = opLog_.size() - 1; i >= 0; --i) {
        const auto &local = opLog_[i];
        if (local.targetId != op.targetId)
            continue;
        if (local.peerId == op.peerId)
            continue;

        // If neither happens-before the other, they're concurrent
        if (!local.timestamp.happensBefore(op.timestamp)
            && !op.timestamp.happensBefore(local.timestamp)) {
            // Last-writer-wins: use peer ID as tiebreaker
            if (op.peerId < local.peerId)
                return false; // Local wins
            // else remote wins — accept
        }
    }
    return true;
}

void CollaborationEngine::applyRemoteOperation(const CrdtOperation &op)
{
    // Merge vector clock
    localClock_ = localClock_.merge(op.timestamp);

    if (!shouldAcceptRemoteOp(op)) {
        // Emit conflict for UI handling
        if (!opLog_.isEmpty()) {
            for (const auto &local : opLog_) {
                if (local.targetId == op.targetId
                    && local.peerId != op.peerId) {
                    emit operationConflict(local, op);
                    break;
                }
            }
        }
        return;
    }

    opLog_.append(op);
    addAuditEntry(QStringLiteral("remote_op"),
                  op.peerId + QStringLiteral(": ")
                  + QString::number(static_cast<int>(op.type))
                  + QStringLiteral(" on ") + op.targetId);
    emit remoteOperationReceived(op);
}

const QVector<CrdtOperation> &CollaborationEngine::operationLog() const
{
    return opLog_;
}

} // namespace laserapp
