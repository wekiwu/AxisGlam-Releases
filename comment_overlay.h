// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include <QGraphicsItem>
#include <QVector>
#include <QPointF>
#include <QColor>
#include <QString>

namespace laserapp {
struct CollabComment;
}

// ══════════════════════════════════════════════════════════════
//  Comment Pin Item — individual pin on the canvas
// ══════════════════════════════════════════════════════════════

class CommentPinItem : public QGraphicsItem {
public:
    explicit CommentPinItem(const QString &commentId, QGraphicsItem *parent = nullptr);

    void setAuthorName(const QString &name);
    void setPreviewText(const QString &text);
    void setResolved(bool resolved);
    void setReplyCount(int count);
    void setSelected(bool selected);  // visual highlight, not Qt selection
    void setPinColor(const QColor &color);

    const QString &commentId() const { return commentId_; }
    bool isResolved() const { return resolved_; }
    bool isHighlighted() const { return highlighted_; }

    QRectF boundingRect() const override;
    void paint(QPainter *painter, const QStyleOptionGraphicsItem *option,
               QWidget *widget) override;

    static constexpr double kPinRadius = 12.0;

private:
    QString commentId_;
    QString authorName_;
    QString previewText_;
    QColor  pinColor_{0x42, 0x85, 0xF4}; // Google blue default
    bool    resolved_    = false;
    bool    highlighted_ = false;
    int     replyCount_  = 0;
};

// ══════════════════════════════════════════════════════════════
//  Comment Overlay — manages all pins on the canvas
// ══════════════════════════════════════════════════════════════

class CommentOverlayManager : public QObject {
    Q_OBJECT
public:
    explicit CommentOverlayManager(QObject *parent = nullptr);
    ~CommentOverlayManager() override;

    void setScene(QGraphicsScene *scene);
    void setVisible(bool visible);
    bool isVisible() const { return visible_; }

    // ── Sync with CollaborationEngine data ─────────────────
    void syncComments(const QVector<laserapp::CollabComment> &comments);
    void addComment(const laserapp::CollabComment &comment);
    void removeComment(const QString &commentId);
    void updateComment(const laserapp::CollabComment &comment);

    // ── Filter ─────────────────────────────────────────────
    void setShowResolved(bool show);
    bool showResolved() const { return showResolved_; }

    // ── Author color assignment ────────────────────────────
    QColor authorColor(const QString &authorId) const;

    // ── Selection ──────────────────────────────────────────
    void selectComment(const QString &commentId);
    void clearSelection();
    QString selectedCommentId() const { return selectedId_; }

signals:
    void commentClicked(const QString &commentId);
    void commentPositionChanged(const QString &commentId, const QPointF &newPos);
    void addCommentRequested(const QPointF &scenePos);

private:
    CommentPinItem *findPin(const QString &commentId) const;
    void rebuildPins();

    QGraphicsScene *scene_ = nullptr;
    QVector<laserapp::CollabComment> comments_;
    QVector<CommentPinItem *> pins_;
    QMap<QString, QColor> authorColors_;
    QString selectedId_;
    bool visible_ = true;
    bool showResolved_ = false;

    static const QVector<QColor> &palette();
};
