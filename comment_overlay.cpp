// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "comment_overlay.h"
#include "collab_offline_sync.h"

#include <QPainter>
#include <QGraphicsScene>
#include <QStyleOptionGraphicsItem>
#include <cmath>

// ══════════════════════════════════════════════════════════════
//  CommentPinItem
// ══════════════════════════════════════════════════════════════

CommentPinItem::CommentPinItem(const QString &commentId, QGraphicsItem *parent)
    : QGraphicsItem(parent)
    , commentId_(commentId)
{
    setFlag(QGraphicsItem::ItemIsMovable, true);
    setFlag(QGraphicsItem::ItemSendsGeometryChanges, true);
    setZValue(10000); // always on top
    pinColor_ = QColor(0x42, 0x85, 0xF4); // Google blue
}

void CommentPinItem::setAuthorName(const QString &name) { authorName_ = name; }
void CommentPinItem::setPreviewText(const QString &text) { previewText_ = text; }
void CommentPinItem::setResolved(bool r) { resolved_ = r; update(); }
void CommentPinItem::setReplyCount(int c) { replyCount_ = c; update(); }
void CommentPinItem::setSelected(bool s) { highlighted_ = s; update(); }
void CommentPinItem::setPinColor(const QColor &c) { pinColor_ = c; update(); }

QRectF CommentPinItem::boundingRect() const
{
    double r = kPinRadius;
    // Pin circle + tail (inverted teardrop shape)
    return QRectF(-r, -r * 2.5, r * 2, r * 3.5);
}

void CommentPinItem::paint(QPainter *painter,
                            const QStyleOptionGraphicsItem * /*option*/,
                            QWidget * /*widget*/)
{
    painter->setRenderHint(QPainter::Antialiasing, true);

    double r = kPinRadius;
    QColor color = resolved_ ? QColor(0x9E, 0x9E, 0x9E) : pinColor_;

    if (highlighted_) {
        // Draw selection ring
        painter->setPen(QPen(Qt::white, 2.5));
        painter->setBrush(Qt::NoBrush);
        painter->drawEllipse(QPointF(0, -r), r + 2, r + 2);
    }

    // Pin tail (triangle pointing down)
    QPainterPath tail;
    tail.moveTo(-r * 0.3, 0);
    tail.lineTo(0, r * 0.8);
    tail.lineTo(r * 0.3, 0);
    tail.closeSubpath();
    painter->setPen(Qt::NoPen);
    painter->setBrush(color);
    painter->drawPath(tail);

    // Pin circle
    painter->setPen(QPen(Qt::white, 1.5));
    painter->setBrush(color);
    painter->drawEllipse(QPointF(0, -r), r, r);

    // Author initial or reply count badge
    painter->setPen(Qt::white);
    QFont font;
    font.setPixelSize(static_cast<int>(r * 1.0));
    font.setBold(true);
    painter->setFont(font);

    QString label;
    if (replyCount_ > 0)
        label = QString::number(replyCount_);
    else if (!authorName_.isEmpty())
        label = authorName_.left(1).toUpper();
    else
        label = QStringLiteral("?");

    painter->drawText(QRectF(-r, -r * 2, r * 2, r * 2),
                      Qt::AlignCenter, label);

    // Resolved checkmark overlay
    if (resolved_) {
        painter->setPen(QPen(Qt::white, 2.0));
        painter->drawLine(QPointF(-r * 0.3, -r), QPointF(-r * 0.05, -r * 0.7));
        painter->drawLine(QPointF(-r * 0.05, -r * 0.7), QPointF(r * 0.35, -r * 1.3));
    }
}

// ══════════════════════════════════════════════════════════════
//  CommentOverlayManager
// ══════════════════════════════════════════════════════════════

CommentOverlayManager::CommentOverlayManager(QObject *parent)
    : QObject(parent)
{
}

CommentOverlayManager::~CommentOverlayManager()
{
    // Pins are owned by the scene — don't double-delete
    pins_.clear();
}

void CommentOverlayManager::setScene(QGraphicsScene *scene)
{
    if (scene_ == scene) return;

    // Remove existing pins from old scene
    for (auto *pin : pins_) {
        if (scene_ && pin->scene() == scene_)
            scene_->removeItem(pin);
        delete pin;
    }
    pins_.clear();

    scene_ = scene;
    rebuildPins();
}

void CommentOverlayManager::setVisible(bool visible)
{
    visible_ = visible;
    for (auto *pin : pins_)
        pin->setVisible(visible);
}

void CommentOverlayManager::setShowResolved(bool show)
{
    showResolved_ = show;
    rebuildPins();
}

// ── Author color palette ───────────────────────────────────

const QVector<QColor> &CommentOverlayManager::palette()
{
    static const QVector<QColor> colors = {
        QColor(0x42, 0x85, 0xF4), // blue
        QColor(0xEA, 0x43, 0x35), // red
        QColor(0xFB, 0xBC, 0x05), // yellow
        QColor(0x34, 0xA8, 0x53), // green
        QColor(0xFF, 0x63, 0x47), // coral
        QColor(0xAB, 0x47, 0xBC), // purple
        QColor(0x00, 0xBC, 0xD4), // cyan
        QColor(0xFF, 0x98, 0x00), // orange
    };
    return colors;
}

QColor CommentOverlayManager::authorColor(const QString &authorId) const
{
    if (authorColors_.contains(authorId))
        return authorColors_[authorId];

    // Assign next color from palette
    int idx = authorColors_.size() % palette().size();
    QColor c = palette()[idx];
    const_cast<CommentOverlayManager *>(this)->authorColors_[authorId] = c;
    return c;
}

// ── Sync ───────────────────────────────────────────────────

void CommentOverlayManager::syncComments(
    const QVector<laserapp::CollabComment> &comments)
{
    comments_ = comments;
    rebuildPins();
}

void CommentOverlayManager::addComment(const laserapp::CollabComment &comment)
{
    comments_.append(comment);
    rebuildPins();
}

void CommentOverlayManager::removeComment(const QString &commentId)
{
    comments_.removeIf([&](const laserapp::CollabComment &c) {
        return c.commentId == commentId;
    });
    rebuildPins();
}

void CommentOverlayManager::updateComment(const laserapp::CollabComment &comment)
{
    for (auto &c : comments_) {
        if (c.commentId == comment.commentId) {
            c = comment;
            break;
        }
    }
    rebuildPins();
}

// ── Selection ──────────────────────────────────────────────

void CommentOverlayManager::selectComment(const QString &commentId)
{
    selectedId_ = commentId;
    for (auto *pin : pins_)
        pin->setSelected(pin->commentId() == commentId);
}

void CommentOverlayManager::clearSelection()
{
    selectedId_.clear();
    for (auto *pin : pins_)
        pin->setSelected(false);
}

CommentPinItem *CommentOverlayManager::findPin(const QString &commentId) const
{
    for (auto *pin : pins_)
        if (pin->commentId() == commentId) return pin;
    return nullptr;
}

// ── Rebuild all pins ───────────────────────────────────────

void CommentOverlayManager::rebuildPins()
{
    // Remove old pins
    for (auto *pin : pins_) {
        if (scene_ && pin->scene() == scene_)
            scene_->removeItem(pin);
        delete pin;
    }
    pins_.clear();
    if (!scene_) return;

    // Count replies per root comment
    QMap<QString, int> replyCounts;
    for (const auto &c : comments_) {
        if (!c.parentCommentId.isEmpty())
            replyCounts[c.parentCommentId]++;
    }

    for (const auto &c : comments_) {
        // Skip replies (only show root pins)
        if (!c.parentCommentId.isEmpty()) continue;

        // Skip resolved if filtered
        if (!showResolved_ && c.resolved) continue;

        auto *pin = new CommentPinItem(c.commentId);
        pin->setAuthorName(c.authorName);
        pin->setPreviewText(c.text);
        pin->setResolved(c.resolved);
        pin->setReplyCount(replyCounts.value(c.commentId, 0));
        pin->setPinColor(authorColor(c.authorId));
        pin->setPos(c.anchorPosition);
        pin->setVisible(visible_);
        pin->setSelected(c.commentId == selectedId_);

        scene_->addItem(pin);
        pins_.append(pin);
    }
}
