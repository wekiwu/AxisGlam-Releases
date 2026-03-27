// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "pcb_layout_canvas.h"
#include "gerber_exporter.h"
#include <QGraphicsEllipseItem>
#include <QGraphicsLineItem>
#include <QGraphicsPathItem>
#include <QGraphicsRectItem>
#include <QGraphicsScene>
#include <QGraphicsSimpleTextItem>
#include <QKeyEvent>
#include <QMenu>
#include <QTimer>
#include <QToolTip>
#include <QWheelEvent>
#include <cmath>

namespace laserapp {

// ══════════════════════════════════════════════════════════════
//  PcbComponentItem
// ══════════════════════════════════════════════════════════════

PcbComponentItem::PcbComponentItem(const PcbPlacedComponent &comp,
                                   double scalePixPerMm,
                                   QGraphicsItem *parent)
    : QGraphicsObject(parent), comp_(comp), scale_(scalePixPerMm)
{
    setFlag(QGraphicsItem::ItemIsMovable, true);
    setFlag(QGraphicsItem::ItemIsSelectable, true);
    setFlag(QGraphicsItem::ItemSendsGeometryChanges, true);
    setRotation(comp_.rotation);
    setPos(comp_.position * scale_);
    setZValue(3.0);
    setToolTip(QStringLiteral("%1 (%2)").arg(comp_.reference, comp_.value));

    // Bounding box: union of all pad positions
    QRectF r;
    for (const auto &pad : comp_.pads) {
        const QPointF p = pad.position * scale_;
        const double hw = pad.width  * scale_ * 0.5;
        const double hh = pad.height * scale_ * 0.5;
        r = r.united(QRectF(p.x() - hw, p.y() - hh, hw * 2, hh * 2));
    }
    if (r.isNull()) r = QRectF(-5 * scale_, -3 * scale_, 10 * scale_, 6 * scale_);
    bounds_ = r.adjusted(-1, -1, 1, 1);
}

QRectF PcbComponentItem::boundingRect() const { return bounds_; }

void PcbComponentItem::paint(QPainter *painter,
                             const QStyleOptionGraphicsItem *,
                             QWidget *)
{
    const bool sel = isSelected();
    painter->setRenderHint(QPainter::Antialiasing, true);

    // ── Courtyard / body outline ──
    painter->setPen(QPen(sel ? QColor(0, 150, 255) : QColor(240, 200, 30, 180),
                         sel ? 1.2 : 0.8, Qt::DashLine));
    painter->setBrush(sel ? QColor(200, 220, 255, 40) : Qt::NoBrush);
    painter->drawRect(bounds_.adjusted(0.5, 0.5, -0.5, -0.5));

    // ── Pads ──
    for (const auto &pad : comp_.pads) {
        const QPointF p = pad.position * scale_;
        const double  w = pad.width  * scale_;
        const double  h = pad.height * scale_;
        const bool    smd = pad.drillDiameter < 0.01;

        if (smd) {
            painter->setBrush(QColor(200, 100, 30, 200));
            painter->setPen(QPen(QColor(100, 50, 0), 0.3));
            painter->drawRect(QRectF(p.x() - w * 0.5, p.y() - h * 0.5, w, h));
        } else {
            // Through-hole: copper annular ring + drill hole
            const double drill = pad.drillDiameter * scale_;
            painter->setBrush(QColor(200, 100, 30, 200));
            painter->setPen(QPen(QColor(100, 50, 0), 0.3));
            painter->drawEllipse(p, w * 0.5, h * 0.5);
            painter->setBrush(QColor(40, 40, 40));
            painter->setPen(Qt::NoPen);
            painter->drawEllipse(p, drill * 0.5, drill * 0.5);
        }

        // Pin number (tiny)
        painter->setFont(QFont(QStringLiteral("Arial"), 1.5 * scale_ / 4.0));
        painter->setPen(QColor(255, 255, 255));
        painter->drawText(QRectF(p.x() - w * 0.45, p.y() - h * 0.45, w * 0.9, h * 0.9),
                          Qt::AlignCenter, pad.pinName);
    }

    // ── Reference label ──
    painter->setFont(QFont(QStringLiteral("Arial"),
                           std::max(1.5, 2.0 * scale_ / 4.0), QFont::Bold));
    painter->setPen(QColor(240, 220, 60));
    painter->drawText(bounds_, Qt::AlignTop | Qt::AlignHCenter, comp_.reference);
}

QPointF PcbComponentItem::boardPos() const
{
    return pos() / scale_;
}

QVariant PcbComponentItem::itemChange(GraphicsItemChange change,
                                      const QVariant &value)
{
    if (change == ItemPositionHasChanged) {
        const QPointF boardPosNow = value.toPointF() / scale_;
        // Defer to avoid re-entrant scene operations
        QTimer::singleShot(0, this, [this, boardPosNow]() {
            emit componentMoved(comp_.reference, boardPosNow);
        });
    }
    return QGraphicsObject::itemChange(change, value);
}

// ══════════════════════════════════════════════════════════════
//  PcbLayoutCanvas
// ══════════════════════════════════════════════════════════════

PcbLayoutCanvas::PcbLayoutCanvas(PcbBoard *board, QWidget *parent)
    : QGraphicsView(parent), board_(board)
{
    scene_ = new QGraphicsScene(this);
    setScene(scene_);

    setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
    setDragMode(QGraphicsView::RubberBandDrag);
    setTransformationAnchor(QGraphicsView::AnchorUnderMouse);
    setBackgroundBrush(QColor(20, 20, 28));
    setViewportUpdateMode(QGraphicsView::FullViewportUpdate);

    // Default: all layers visible
    layerVisible_[PcbLayer::TopCopper]     = true;
    layerVisible_[PcbLayer::BottomCopper]  = true;
    layerVisible_[PcbLayer::TopSilkscreen] = true;
    layerVisible_[PcbLayer::BoardOutline]  = true;

    if (board_) {
        buildScene();
        const QRectF bb = scene_->itemsBoundingRect();
        if (!bb.isNull())
            fitInView(bb.adjusted(-5, -5, 5, 5), Qt::KeepAspectRatio);
    }
}

void PcbLayoutCanvas::setBoard(PcbBoard *board)
{
    board_ = board;
    refreshAll();
}

void PcbLayoutCanvas::refreshAll()
{
    buildScene();
}

void PcbLayoutCanvas::setLayerVisible(PcbLayer layer, bool visible)
{
    layerVisible_[layer] = visible;
    buildScene();
}

void PcbLayoutCanvas::setActiveLayer(PcbLayer layer)
{
    activeLayer_ = layer;
}

// ── Scene builder ──────────────────────────────────────────────

void PcbLayoutCanvas::buildScene()
{
    scene_->clear();
    itemToRef_.clear();

    if (!board_) return;

    addBoardOutline();
    addTraces();
    addVias();
    addComponents();
    addRatsnest();
    if (!violations_.isEmpty())
        addDrcOverlay();
}

QPointF PcbLayoutCanvas::mmToScene(const QPointF &mm) const
{
    return mm * scale_;
}

QPointF PcbLayoutCanvas::sceneToMm(const QPointF &scene) const
{
    return scene / scale_;
}

void PcbLayoutCanvas::addBoardOutline()
{
    if (!layerVisible_.value(PcbLayer::BoardOutline, true)) return;
    const QRectF boardRect(0, 0,
                           board_->width  * scale_,
                           board_->height * scale_);
    QPen pen(pcbLayerColor(PcbLayer::BoardOutline), 1.5);
    auto *outline = scene_->addRect(boardRect, pen, Qt::NoBrush);
    outline->setZValue(-5);
}

void PcbLayoutCanvas::addTraces()
{
    for (const auto &trace : board_->traces) {
        if (!layerVisible_.value(trace.layer, true)) continue;
        if (trace.points.size() < 2) continue;

        QPainterPath pp;
        pp.moveTo(mmToScene(trace.points.first()));
        for (int i = 1; i < trace.points.size(); ++i)
            pp.lineTo(mmToScene(trace.points[i]));

        QPen pen(pcbLayerColor(trace.layer),
                 std::max(1.0, trace.width * scale_));
        pen.setCapStyle(Qt::RoundCap);
        pen.setJoinStyle(Qt::RoundJoin);

        auto *item = scene_->addPath(pp, pen);
        item->setZValue(1.0);
        item->setToolTip(QStringLiteral("Net: %1 | Layer: %2 | Width: %3 mm")
                         .arg(trace.netName)
                         .arg(trace.layer == PcbLayer::TopCopper ? QStringLiteral("Top") : QStringLiteral("Bot"))
                         .arg(trace.width, 0, 'f', 2));
    }
}

void PcbLayoutCanvas::addVias()
{
    for (const auto &via : board_->vias) {
        const QPointF p = mmToScene(via.position);
        const double  r = via.outerDiameter * scale_ * 0.5;
        const double  d = via.drillDiameter * scale_ * 0.5;

        auto *ring = scene_->addEllipse(
            QRectF(p.x() - r, p.y() - r, r * 2, r * 2),
            QPen(QColor(180, 180, 50), 0.5),
            QBrush(QColor(180, 180, 50, 160)));
        ring->setZValue(2.0);
        ring->setToolTip(QStringLiteral("Via: %1 | Drill: %2 mm | Net: %3")
                         .arg(via.netName)
                         .arg(via.drillDiameter, 0, 'f', 2)
                         .arg(via.netName));

        auto *hole = scene_->addEllipse(
            QRectF(p.x() - d, p.y() - d, d * 2, d * 2),
            Qt::NoPen, QBrush(QColor(20, 20, 28)));
        hole->setZValue(2.1);
    }
}

void PcbLayoutCanvas::addComponents()
{
    for (const auto &comp : board_->components) {
        auto *item = new PcbComponentItem(comp, scale_);
        connect(item, &PcbComponentItem::componentMoved,
                this, [this](const QString &ref, QPointF newPos) {
                    // Update component position and compute delta for pad sync
                    QPointF oldPos;
                    for (auto &c : board_->components) {
                        if (c.reference == ref) {
                            oldPos = c.position;
                            c.position = newPos;
                            break;
                        }
                    }
                    // Translate all board-absolute pad positions by the same delta
                    const QPointF delta = newPos - oldPos;
                    for (auto &pad : board_->allPads) {
                        if (pad.componentRef == ref)
                            pad.position += delta;
                    }
                    emit boardChanged();
                });
        scene_->addItem(item);
        itemToRef_[item] = comp.reference;
    }
}

void PcbLayoutCanvas::addRatsnest()
{
    // Group all pads by net name
    QMap<QString, QVector<QPointF>> netPads;
    for (const auto &pad : board_->allPads) {
        if (!pad.netName.isEmpty())
            netPads[pad.netName].append(pad.position);
    }

    // For each net: find which pads are already connected by traces
    // Simplified ratsnest: connect all pads with a minimum spanning approach
    for (auto it = netPads.cbegin(); it != netPads.cend(); ++it) {
        const QVector<QPointF> &pads = it.value();
        if (pads.size() < 2) continue;

        // Check if net is fully routed
        const bool routed = std::any_of(board_->traces.cbegin(), board_->traces.cend(),
            [&](const PcbTrace &t) { return t.netName == it.key(); });
        if (routed) continue;

        // Draw ratsnest as thin dashed lines (nearest-neighbour)
        QPen ratPen(QColor(200, 200, 60, 120), 0.3, Qt::DashLine);
        QVector<bool> used(pads.size(), false);
        used[0] = true;
        int lastIdx = 0;
        for (int step = 1; step < pads.size(); ++step) {
            double bestDist = std::numeric_limits<double>::max();
            int    bestNext = -1;
            for (int j = 0; j < pads.size(); ++j) {
                if (used[j]) continue;
                const QPointF d = pads[j] - pads[lastIdx];
                double dist = d.x() * d.x() + d.y() * d.y();
                if (dist < bestDist) { bestDist = dist; bestNext = j; }
            }
            if (bestNext < 0) break;
            auto *line = scene_->addLine(
                QLineF(mmToScene(pads[lastIdx]), mmToScene(pads[bestNext])),
                ratPen);
            line->setZValue(0.5);
            line->setToolTip(QStringLiteral("Ratsnest: %1").arg(it.key()));
            used[bestNext] = true;
            lastIdx = bestNext;
        }
    }
}

void PcbLayoutCanvas::addDrcOverlay()
{
    for (const auto &v : violations_) {
        const QPointF sp = mmToScene(v.location);
        const double  r  = 2.0 * scale_;

        auto *circle = scene_->addEllipse(
            QRectF(sp.x() - r, sp.y() - r, r * 2, r * 2),
            QPen(QColor(255, 50, 50, 200), 0.8),
            QBrush(QColor(255, 50, 50, 40)));
        circle->setZValue(10.0);
        circle->setToolTip(v.description);
        circle->setFlag(QGraphicsItem::ItemIsSelectable, false);
    }
}

// ── Operations ─────────────────────────────────────────────────

void PcbLayoutCanvas::autoRoute()
{
    if (!board_) return;
    emit statusMessage(tr("Autorouting… (please wait)"));
    PcbBoard boardCopy = *board_;
    QPointer<PcbLayoutCanvas> self(this);
    auto *thread = QThread::create([self, boardCopy]() mutable {
        const auto result = PcbAutoRouter::routeAll(boardCopy);
        QMetaObject::invokeMethod(qApp, [self, boardCopy, result]() {
            if (!self) return;
            *self->board_ = boardCopy;
            self->buildScene();
            emit self->boardChanged();
            const int unrouted = result.failedNets;
            emit self->routeCompleted(unrouted);
            if (unrouted == 0) {
                emit self->statusMessage(QStringLiteral("Autoroute complete \u2014 all nets routed."));
            } else {
                const QStringList &failed = result.failedNetNames;
                const QString netList = failed.size() <= 5
                    ? failed.join(QStringLiteral(", "))
                    : QStringList(failed.mid(0, 5)).join(QStringLiteral(", "))
                          + QStringLiteral("\u2026");
                emit self->statusMessage(
                    QStringLiteral("Autoroute: %1 net(s) failed (%2). Check for isolated pads or blocked paths.")
                        .arg(unrouted).arg(netList));
            }
        }, Qt::QueuedConnection);
    });
    thread->setParent(this);
    connect(thread, &QThread::finished, thread, &QObject::deleteLater);
    thread->start();
}

void PcbLayoutCanvas::runDrc()
{
    if (!board_) return;
    emit statusMessage(tr("Running DRC… (please wait)"));
    const PcbBoard boardCopy = *board_;
    QPointer<PcbLayoutCanvas> self(this);
    auto *thread = QThread::create([self, boardCopy]() {
        const auto violations = PcbDrc::checkAll(boardCopy);
        QMetaObject::invokeMethod(qApp, [self, violations]() {
            if (!self) return;
            self->violations_ = violations;
            self->buildScene();
            emit self->drcCompleted(self->violations_.size());
            if (self->violations_.isEmpty())
                emit self->statusMessage(QStringLiteral("DRC passed \u2014 no violations."));
            else
                emit self->statusMessage(
                    QStringLiteral("DRC found %1 violation(s). See red markers on canvas.")
                        .arg(self->violations_.size()));
        }, Qt::QueuedConnection);
    });
    thread->setParent(this);
    connect(thread, &QThread::finished, thread, &QObject::deleteLater);
    thread->start();
}

void PcbLayoutCanvas::clearDrcOverlay()
{
    violations_.clear();
    buildScene();
}

bool PcbLayoutCanvas::exportGerber(const QString &outputDir, const QString &stem)
{
    if (!board_) return false;
    return GerberFileWriter::exportBoard(*board_, outputDir, stem);
}

// ── Input events ───────────────────────────────────────────────

void PcbLayoutCanvas::wheelEvent(QWheelEvent *event)
{
    const double steps = event->angleDelta().y() / 120.0;
    if (std::abs(steps) < 1e-6) { event->accept(); return; }
    const double factor = std::pow(1.15, steps);
    // Anchor zoom to cursor position
    const QPoint vp = event->position().toPoint();
    const QPointF sceneBefore = mapToScene(vp);
    scale(factor, factor);
    const QPointF sceneAfter = mapToScene(vp);
    const QPointF delta = sceneAfter - sceneBefore;
    translate(delta.x(), delta.y());
    event->accept();
}

void PcbLayoutCanvas::keyPressEvent(QKeyEvent *event)
{
    if (event->key() == Qt::Key_F) {
        fitInView(scene_->itemsBoundingRect().adjusted(-5, -5, 5, 5),
                  Qt::KeepAspectRatio);
        return;
    }
    QGraphicsView::keyPressEvent(event);
}

void PcbLayoutCanvas::contextMenuEvent(QContextMenuEvent *event)
{
    const QList<QGraphicsItem *> sel = scene_->selectedItems();

    QMenu menu(this);
    auto *routeAct    = menu.addAction(tr("Autoroute Board"));
    auto *drcAct      = menu.addAction(tr("Run DRC"));
    auto *clearDrcAct = menu.addAction(tr("Clear DRC Markers"));

    menu.addSeparator();
    auto *fitAct      = menu.addAction(tr("Fit Board to View"));
    menu.addSeparator();
    QAction *flipAct  = nullptr;
    if (!sel.isEmpty())
        flipAct = menu.addAction(tr("Flip Component to Bottom"));

    const QAction *chosen = menu.exec(event->globalPos());
    if (!chosen) return;

    if      (chosen == routeAct)    autoRoute();
    else if (chosen == drcAct)      runDrc();
    else if (chosen == clearDrcAct) clearDrcOverlay();
    else if (chosen == fitAct) {
        const QRectF bb = scene_->itemsBoundingRect();
        if (!bb.isNull())
            fitInView(bb.adjusted(-5, -5, 5, 5), Qt::KeepAspectRatio);
    } else if (chosen == flipAct) {
        for (auto *item : sel) {
            auto *compItem = qgraphicsitem_cast<PcbComponentItem *>(item);
            if (compItem && board_) {
                for (auto &c : board_->components) {
                    if (c.reference == compItem->componentRef()) {
                        c.onBottom = !c.onBottom;
                        break;
                    }
                }
            }
        }
        buildScene();
        emit boardChanged();
    }
}

} // namespace laserapp
