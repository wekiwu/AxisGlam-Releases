// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "schematic_canvas.h"

#include <QApplication>
#include <QContextMenuEvent>
#include <QGraphicsPathItem>
#include <QGraphicsScene>
#include <QGraphicsSimpleTextItem>
#include <QInputDialog>
#include <QKeyEvent>
#include <QMenu>
#include <QMouseEvent>
#include <QScrollBar>
#include <QTimer>
#include <QWheelEvent>
#include <cmath>

namespace laserapp {

// ══════════════════════════════════════════════════════════════
//  SchematicInstanceItem
// ══════════════════════════════════════════════════════════════

SchematicInstanceItem::SchematicInstanceItem(const SchematicInstance &inst,
                                             const SchematicSymbol *sym,
                                             QGraphicsItem *parent)
    : QGraphicsObject(parent), inst_(inst), sym_(sym)
{
    setFlag(QGraphicsItem::ItemIsMovable, true);
    setFlag(QGraphicsItem::ItemIsSelectable, true);
    setFlag(QGraphicsItem::ItemSendsGeometryChanges, true);
    setRotation(inst_.rotation);
    setPos(inst_.position);

    // Bounding box: symbol body + extra margin for pins
    if (sym_) {
        const QRectF r = sym_->bodyRect;
        bounds_ = r.adjusted(-8, -8, 8, 8); // room for pin lines and text
    } else {
        bounds_ = QRectF(-12, -12, 24, 24);
    }
    setZValue(1.0);
}

QRectF SchematicInstanceItem::boundingRect() const
{
    return bounds_;
}

void SchematicInstanceItem::paint(QPainter *painter,
                                  const QStyleOptionGraphicsItem *option,
                                  QWidget *)
{
    Q_UNUSED(option)

    const bool sel = isSelected();
    const QColor bodyFill  = sel ? QColor(220, 235, 255) : QColor(245, 245, 230);
    const QColor bodyPen   = sel ? QColor(0, 80, 180)    : QColor(30, 30, 30);
    const QColor pinPen    = QColor(60, 60, 180);
    const QColor textColor = QColor(20, 20, 20);

    painter->setRenderHint(QPainter::Antialiasing, true);

    if (!sym_) {
        // Fallback: simple box
        painter->setBrush(bodyFill);
        painter->setPen(QPen(bodyPen, 1.2));
        painter->drawRect(QRectF(-10, -8, 20, 16));
        painter->setPen(textColor);
        painter->setFont(QFont(QStringLiteral("Arial"), 3));
        painter->drawText(QRectF(-9, -4, 18, 8),
                          Qt::AlignCenter, inst_.reference);
        return;
    }

    // ── Draw commands (body geometry) ──
    painter->setPen(QPen(bodyPen, 1.2));
    painter->setBrush(bodyFill);
    for (const auto &cmd : sym_->drawCommands) {
        switch (cmd.type) {
        case SchematicSymbol::DrawCommand::Rect:
            painter->drawRect(QRectF(cmd.p1, cmd.p2));
            break;
        case SchematicSymbol::DrawCommand::Circle:
            if (cmd.radius > 0)
                painter->drawEllipse(cmd.p1, cmd.radius, cmd.radius);
            break;
        case SchematicSymbol::DrawCommand::Line:
            painter->setBrush(Qt::NoBrush);
            painter->drawLine(cmd.p1, cmd.p2);
            painter->setBrush(bodyFill);
            break;
        case SchematicSymbol::DrawCommand::Arc: {
            QRectF arc(cmd.p1.x() - cmd.radius, cmd.p1.y() - cmd.radius,
                       cmd.radius * 2, cmd.radius * 2);
            painter->setBrush(Qt::NoBrush);
            painter->drawArc(arc, static_cast<int>(cmd.startAngle * 16),
                             static_cast<int>(cmd.spanAngle * 16));
            painter->setBrush(bodyFill);
            break;
        }
        case SchematicSymbol::DrawCommand::Text:
            painter->setPen(textColor);
            painter->setFont(QFont(QStringLiteral("Arial"), 3));
            painter->drawText(cmd.p1, cmd.text);
            painter->setPen(QPen(bodyPen, 1.2));
            break;
        }
    }

    // ── Pin stubs ──
    painter->setPen(QPen(pinPen, 1.0));
    painter->setBrush(Qt::NoBrush);
    painter->setFont(QFont(QStringLiteral("Arial"), 2));
    for (const auto &pin : sym_->pins) {
        const QPointF rel = pin.relativePos;
        // Stub line from body edge to pin endpoint
        QPointF bodyEdge = rel * 0.5; // midpoint approximation
        painter->drawLine(bodyEdge, rel);
        painter->drawEllipse(rel, 1.0, 1.0);

        // Pin name (tiny)
        const QPointF textOff(pin.side == SchematicPinSide::Left  ?  2.0 :
                              pin.side == SchematicPinSide::Right ? -6.0 : -3.0,
                              pin.side == SchematicPinSide::Top   ?  2.5 :
                              pin.side == SchematicPinSide::Bottom ? -3.5 : -1.5);
        painter->setPen(QColor(80, 80, 80));
        painter->drawText(rel + textOff, pin.name);
        painter->setPen(QPen(pinPen, 1.0));
    }

    // ── Reference and value labels ──
    painter->setFont(QFont(QStringLiteral("Arial"), 3, QFont::Bold));
    painter->setPen(textColor);
    const QRectF &br = sym_->bodyRect;
    painter->drawText(QRectF(br.left(), br.top() - 5.5, br.width(), 5),
                      Qt::AlignCenter, inst_.reference);
    painter->setFont(QFont(QStringLiteral("Arial"), 2.5));
    painter->setPen(QColor(80, 80, 80));
    painter->drawText(QRectF(br.left(), br.bottom() + 0.5, br.width(), 4.5),
                      Qt::AlignCenter, inst_.value);
}

QPointF SchematicInstanceItem::pinScenePos(const QString &pinName) const
{
    if (!sym_) return scenePos();
    for (const auto &pin : sym_->pins) {
        if (pin.name == pinName) {
            return mapToScene(pin.relativePos);
        }
    }
    return scenePos();
}

QVector<QPair<QString, QPointF>> SchematicInstanceItem::allPinScenePositions() const
{
    QVector<QPair<QString, QPointF>> result;
    if (!sym_) return result;
    for (const auto &pin : sym_->pins)
        result.append({pin.name, mapToScene(pin.relativePos)});
    return result;
}

QVariant SchematicInstanceItem::itemChange(GraphicsItemChange change,
                                           const QVariant &value)
{
    if (change == ItemPositionHasChanged && !moveSuppressed_) {
        emit instanceMoved(inst_.id, value.toPointF());
    }
    return QGraphicsObject::itemChange(change, value);
}

// ══════════════════════════════════════════════════════════════
//  SchematicCanvas
// ══════════════════════════════════════════════════════════════

SchematicCanvas::SchematicCanvas(SchematicModel *model, QWidget *parent)
    : QGraphicsView(parent), model_(model)
{
    scene_ = new QGraphicsScene(this);
    scene_->setSceneRect(0, 0, 297, 210); // A4 landscape in mm
    setScene(scene_);

    setRenderHint(QPainter::Antialiasing, true);
    setDragMode(QGraphicsView::RubberBandDrag);
    setTransformationAnchor(QGraphicsView::AnchorUnderMouse);
    setBackgroundBrush(QColor(250, 250, 245));

    // Coordinate system: 1 scene unit = 1 mm, scale view to fill widget
    fitInView(scene_->sceneRect(), Qt::KeepAspectRatio);

    // Grid background
    setViewportUpdateMode(QGraphicsView::FullViewportUpdate);

    if (model_)
        buildScene();
}

void SchematicCanvas::setTool(Tool t)
{
    cancelActiveTool();
    tool_ = t;
    switch (tool_) {
    case Tool::Select:
        setDragMode(QGraphicsView::RubberBandDrag);
        setCursor(Qt::ArrowCursor);
        break;
    case Tool::PlaceComponent:
        setDragMode(QGraphicsView::NoDrag);
        setCursor(Qt::CrossCursor);
        break;
    case Tool::Wire:
        setDragMode(QGraphicsView::NoDrag);
        setCursor(Qt::CrossCursor);
        break;
    }
}

void SchematicCanvas::beginPlacement(const QString &symbolName)
{
    pendingSymbol_ = symbolName;
    setTool(Tool::PlaceComponent);
}

void SchematicCanvas::refreshAll()
{
    buildScene();
}

// ── Scene builders ─────────────────────────────────────────────

void SchematicCanvas::buildScene()
{
    scene_->clear();
    itemToInstanceId_.clear();
    itemToWireId_.clear();
    ghostItem_ = nullptr;
    wireGhostItem_ = nullptr;

    if (!model_) return;

    const auto &sheet = model_->activeSheet();

    for (const auto &inst : sheet.instances)
        addInstanceToScene(inst);
    for (const auto &wire : sheet.wires)
        addWireToScene(wire);
    for (const auto &pwr : sheet.powerSymbols)
        addPowerSymbolToScene(pwr);

    // Sheet border
    auto *border = scene_->addRect(sheet.sheetSize,
                                   QPen(QColor(100, 100, 180, 128), 0.5),
                                   Qt::NoBrush);
    border->setZValue(-10);
}

SchematicInstanceItem *SchematicCanvas::addInstanceToScene(
    const SchematicInstance &inst)
{
    const SchematicSymbol *sym = model_->findSymbol(inst.symbolName);
    auto *item = new SchematicInstanceItem(inst, sym);

    connect(item, &SchematicInstanceItem::instanceMoved,
            this, [this](const QString &id, QPointF newPos) {
                // Defer model update to avoid re-entrant scene changes
                QTimer::singleShot(0, this, [this, id, newPos]() {
                    model_->moveComponent(id, newPos);
                    // Don't rebuild — just accept current visual state
                    emit modelChanged();
                });
            });

    scene_->addItem(item);
    itemToInstanceId_[item] = inst.id;
    return item;
}

void SchematicCanvas::addWireToScene(const SchematicWire &wire)
{
    if (wire.points.size() < 2) return;

    QPainterPath pp;
    pp.moveTo(wire.points.first());
    for (int i = 1; i < wire.points.size(); ++i)
        pp.lineTo(wire.points[i]);

    auto *item = scene_->addPath(pp, QPen(QColor(30, 120, 30), 0.7));
    item->setFlag(QGraphicsItem::ItemIsSelectable, true);
    item->setZValue(0.5);
    item->setToolTip(wire.netName.isEmpty() ? QStringLiteral("Wire")
                                            : QStringLiteral("Net: ") + wire.netName);
    itemToWireId_[item] = wire.id;
}

void SchematicCanvas::addPowerSymbolToScene(const SchematicPowerSymbol &pwr)
{
    const QPointF p = pwr.position;
    QPen pen(QColor(180, 0, 0), 0.8);

    if (pwr.isGround) {
        // GND: vertical line + three horizontal bars
        scene_->addLine(QLineF(p, p + QPointF(0, 4)), pen);
        scene_->addLine(QLineF(p + QPointF(-4, 4),  p + QPointF(4, 4)),  pen);
        scene_->addLine(QLineF(p + QPointF(-2.5, 6), p + QPointF(2.5, 6)), pen);
        scene_->addLine(QLineF(p + QPointF(-1, 8),   p + QPointF(1, 8)),   pen);
    } else {
        // Power (VCC): vertical line + arrow tip
        scene_->addLine(QLineF(p, p + QPointF(0, -4)), pen);
        scene_->addLine(QLineF(p + QPointF(-3, -4),
                               p + QPointF(0, -7)), pen);
        scene_->addLine(QLineF(p + QPointF(3, -4),
                               p + QPointF(0, -7)), pen);
    }

    auto *label = scene_->addSimpleText(pwr.netName);
    label->setBrush(QColor(180, 0, 0));
    label->setFont(QFont(QStringLiteral("Arial"), 2.5));
    label->setPos(p + QPointF(-label->boundingRect().width() / 2.0,
                              pwr.isGround ? 9 : -12));
}

// ── Mouse events ───────────────────────────────────────────────

QPointF SchematicCanvas::snapToGrid(const QPointF &pt) const
{
    return {std::round(pt.x() / gridMm_) * gridMm_,
            std::round(pt.y() / gridMm_) * gridMm_};
}

void SchematicCanvas::mousePressEvent(QMouseEvent *event)
{
    const QPointF scenePos = mapToScene(event->pos());
    const QPointF snapped  = snapToGrid(scenePos);

    if (event->button() == Qt::LeftButton) {
        switch (tool_) {
        case Tool::PlaceComponent:
            commitPlacement(snapped);
            return;
        case Tool::Wire:
            wireToolPress(snapped);
            return;
        case Tool::Select:
            break; // fall through to default QGraphicsView handling
        }
    } else if (event->button() == Qt::RightButton) {
        if (tool_ != Tool::Select) {
            cancelActiveTool();
            return;
        }
    }

    QGraphicsView::mousePressEvent(event);
}

void SchematicCanvas::mouseMoveEvent(QMouseEvent *event)
{
    const QPointF scenePos = mapToScene(event->pos());
    const QPointF snapped  = snapToGrid(scenePos);

    switch (tool_) {
    case Tool::PlaceComponent:
        updateGhost(snapped);
        return;
    case Tool::Wire:
        wireToolMove(snapped);
        return;
    case Tool::Select:
        break;
    }

    QGraphicsView::mouseMoveEvent(event);
}

void SchematicCanvas::mouseReleaseEvent(QMouseEvent *event)
{
    QGraphicsView::mouseReleaseEvent(event);
}

// ── Wire tool ──────────────────────────────────────────────────

void SchematicCanvas::wireToolPress(const QPointF &scenePos)
{
    if (!wiringActive_) {
        wiringActive_ = true;
        wireStartScene_ = scenePos;
        wirePoints_ = {scenePos};

        wireGhostItem_ = scene_->addPath(
            QPainterPath(), QPen(QColor(30, 150, 30), 0.8, Qt::DashLine));
        wireGhostItem_->setZValue(10);
    } else {
        wireToolCommit(scenePos);
    }
}

void SchematicCanvas::wireToolMove(const QPointF &scenePos)
{
    if (!wiringActive_ || !wireGhostItem_) return;

    QPainterPath pp;
    pp.moveTo(wireStartScene_);
    for (int i = 1; i < wirePoints_.size(); ++i)
        pp.lineTo(wirePoints_[i]);
    // Rubber band: route with one corner
    const QPointF last = wirePoints_.isEmpty() ? wireStartScene_ : wirePoints_.last();
    pp.lineTo(QPointF(scenePos.x(), last.y()));
    pp.lineTo(scenePos);
    wireGhostItem_->setPath(pp);
}

void SchematicCanvas::wireToolCommit(const QPointF &scenePos)
{
    if (!wiringActive_) return;

    const QPointF last = wirePoints_.isEmpty() ? wireStartScene_ : wirePoints_.last();
    // Ignore zero-length segments
    const QPointF d = scenePos - last;
    if (d.x() * d.x() + d.y() * d.y() < 0.01) return;

    // Two-segment L-route: right-angle corner
    wirePoints_.append(QPointF(scenePos.x(), last.y()));
    wirePoints_.append(scenePos);

    if (!model_) { cancelActiveTool(); return; }

    model_->addWire(wirePoints_);
    buildScene();
    emit modelChanged();

    // Start next wire from end point
    wiringActive_ = true;
    wireStartScene_ = scenePos;
    wirePoints_ = {scenePos};
    wireGhostItem_ = scene_->addPath(
        QPainterPath(), QPen(QColor(30, 150, 30), 0.8, Qt::DashLine));
    wireGhostItem_->setZValue(10);
}

// ── Placement ghost ────────────────────────────────────────────

void SchematicCanvas::updateGhost(const QPointF &scenePos)
{
    destroyGhost();
    if (pendingSymbol_.isEmpty() || !model_) return;

    const SchematicSymbol *sym = model_->findSymbol(pendingSymbol_);
    SchematicInstance ghost;
    ghost.id = QStringLiteral("__ghost__");
    ghost.symbolName = pendingSymbol_;
    ghost.reference  = QStringLiteral("?");
    ghost.position   = scenePos;

    auto *item = new SchematicInstanceItem(ghost, sym);
    item->setOpacity(0.5);
    item->setFlag(QGraphicsItem::ItemIsMovable, false);
    item->setFlag(QGraphicsItem::ItemIsSelectable, false);
    item->setPos(scenePos);
    scene_->addItem(item);
    ghostItem_ = item;
}

void SchematicCanvas::destroyGhost()
{
    if (ghostItem_) {
        scene_->removeItem(ghostItem_);
        delete ghostItem_;
        ghostItem_ = nullptr;
    }
}

void SchematicCanvas::commitPlacement(const QPointF &scenePos)
{
    destroyGhost();
    if (pendingSymbol_.isEmpty() || !model_) return;

    bool ok = false;
    const QString value = QInputDialog::getText(
        this, tr("Component Value"),
        tr("Value for %1 (e.g. 10k, 100nF):").arg(pendingSymbol_),
        QLineEdit::Normal, {}, &ok);
    if (!ok) return;

    model_->placeComponent(pendingSymbol_, scenePos, value);
    buildScene();
    emit modelChanged();

    // Stay in placement mode for rapid multi-placement
    updateGhost(scenePos);
}

// ── Cancel / delete / rotate ───────────────────────────────────

void SchematicCanvas::cancelActiveTool()
{
    destroyGhost();
    if (wireGhostItem_) {
        scene_->removeItem(wireGhostItem_);
        delete wireGhostItem_;
        wireGhostItem_ = nullptr;
    }
    wiringActive_ = false;
    wirePoints_.clear();
    pendingSymbol_.clear();
}

void SchematicCanvas::deleteSelected()
{
    if (!model_) return;
    bool changed = false;
    for (auto *item : scene_->selectedItems()) {
        auto instIt = itemToInstanceId_.find(
            qgraphicsitem_cast<SchematicInstanceItem *>(item));
        if (instIt != itemToInstanceId_.end()) {
            model_->removeComponent(instIt.value());
            changed = true;
            continue;
        }
        auto wireIt = itemToWireId_.find(item);
        if (wireIt != itemToWireId_.end()) {
            model_->removeWire(wireIt.value());
            changed = true;
        }
    }
    if (changed) {
        buildScene();
        emit modelChanged();
    }
}

void SchematicCanvas::rotateSelected()
{
    if (!model_) return;
    bool changed = false;
    for (auto *item : scene_->selectedItems()) {
        auto *instItem = qgraphicsitem_cast<SchematicInstanceItem *>(item);
        if (instItem) {
            model_->rotateComponent(instItem->instanceId(), 90.0);
            changed = true;
        }
    }
    if (changed) {
        buildScene();
        emit modelChanged();
    }
}

// ── Key / wheel events ─────────────────────────────────────────

void SchematicCanvas::keyPressEvent(QKeyEvent *event)
{
    switch (event->key()) {
    case Qt::Key_Escape:
        cancelActiveTool();
        setTool(Tool::Select);
        return;
    case Qt::Key_Delete:
    case Qt::Key_Backspace:
        if (tool_ == Tool::Select)
            deleteSelected();
        return;
    case Qt::Key_R:
        if (tool_ == Tool::Select)
            rotateSelected();
        return;
    case Qt::Key_W:
        setTool(Tool::Wire);
        return;
    case Qt::Key_Return:
    case Qt::Key_Enter:
        if (wiringActive_ && !wirePoints_.isEmpty())
            wireToolCommit(wirePoints_.last());
        return;
    default:
        break;
    }
    QGraphicsView::keyPressEvent(event);
}

void SchematicCanvas::wheelEvent(QWheelEvent *event)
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

void SchematicCanvas::contextMenuEvent(QContextMenuEvent *event)
{
    if (tool_ != Tool::Select) {
        cancelActiveTool();
        setTool(Tool::Select);
        return;
    }

    const QList<QGraphicsItem *> items = scene_->selectedItems();
    if (items.isEmpty()) {
        QGraphicsView::contextMenuEvent(event);
        return;
    }

    QMenu menu(this);
    auto *rotateAct = menu.addAction(tr("Rotate 90°"));
    auto *deleteAct = menu.addAction(tr("Delete"));

    // Edit value only for single component selections
    SchematicInstanceItem *singleInst = nullptr;
    if (items.size() == 1)
        singleInst = qgraphicsitem_cast<SchematicInstanceItem *>(items.first());
    QAction *valueAct = nullptr;
    if (singleInst)
        valueAct = menu.addAction(tr("Edit Value…"));

    const QAction *chosen = menu.exec(event->globalPos());
    if (!chosen) return;

    if (chosen == rotateAct) {
        rotateSelected();
    } else if (chosen == deleteAct) {
        deleteSelected();
    } else if (chosen == valueAct && singleInst && model_) {
        auto *inst = model_->findInstance(singleInst->instanceId());
        if (inst) {
            bool ok = false;
            const QString v = QInputDialog::getText(
                this, tr("Edit Value"), tr("Value:"),
                QLineEdit::Normal, inst->value, &ok);
            if (ok) {
                inst->value = v;
                buildScene();
                emit modelChanged();
            }
        }
    }
}

} // namespace laserapp
