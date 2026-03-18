// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include "pcb_schematic.h"
#include <QGraphicsObject>
#include <QGraphicsView>
#include <QHash>
#include <QString>

class QGraphicsScene;
class QGraphicsPathItem;
class QGraphicsLineItem;

namespace laserapp {

// ═══════════════════════════════════════════════════════════════
//  SchematicInstanceItem — renderable, movable symbol on canvas
// ═══════════════════════════════════════════════════════════════

class SchematicInstanceItem final : public QGraphicsObject {
    Q_OBJECT
public:
    SchematicInstanceItem(const SchematicInstance &inst,
                          const SchematicSymbol *sym,
                          QGraphicsItem *parent = nullptr);

    QRectF boundingRect() const override;
    void paint(QPainter *painter, const QStyleOptionGraphicsItem *option,
               QWidget *widget) override;

    const QString &instanceId() const { return inst_.id; }
    QPointF pinScenePos(const QString &pinName) const;
    QVector<QPair<QString, QPointF>> allPinScenePositions() const;

signals:
    void instanceMoved(const QString &id, QPointF newScenePos);

protected:
    QVariant itemChange(GraphicsItemChange change, const QVariant &value) override;

private:
    SchematicInstance inst_;
    const SchematicSymbol *sym_ = nullptr; // non-owning
    QRectF bounds_;
    bool moveSuppressed_ = false;
};

// ═══════════════════════════════════════════════════════════════
//  SchematicCanvas — interactive schematic editor (QGraphicsView)
//
//  Supports:
//    Tool::Select     – click/drag to move components; Del to delete;
//                       R to rotate; double-click to edit value
//    Tool::PlaceComponent – ghost follows cursor; click to place;
//                           call beginPlacement(symbolName) first;
//                           Esc to cancel
//    Tool::Wire       – click pin to start; click endpoint to finish;
//                       Esc to cancel; shown as green polyline rubber-band
// ═══════════════════════════════════════════════════════════════

class SchematicCanvas final : public QGraphicsView {
    Q_OBJECT
public:
    enum class Tool { Select, PlaceComponent, Wire };

    explicit SchematicCanvas(SchematicModel *model, QWidget *parent = nullptr);

    // Tool control
    void setTool(Tool t);
    Tool currentTool() const { return tool_; }

    // Call before setTool(PlaceComponent)
    void beginPlacement(const QString &symbolName);

    // Full scene rebuild from model
    void refreshAll();

signals:
    /// Emitted after any edit to the model so the parent can refresh tables.
    void modelChanged();

protected:
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void contextMenuEvent(QContextMenuEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;

private:
    // Scene builders
    void buildScene();
    SchematicInstanceItem *addInstanceToScene(const SchematicInstance &inst);
    void addWireToScene(const SchematicWire &wire);
    void addPowerSymbolToScene(const SchematicPowerSymbol &pwr);

    // Wire tool helpers
    void wireToolPress(const QPointF &scenePos);
    void wireToolMove(const QPointF &scenePos);
    void wireToolCommit(const QPointF &scenePos);
    void cancelActiveTool();

    // Placement ghost
    void updateGhost(const QPointF &scenePos);
    void destroyGhost();
    void commitPlacement(const QPointF &scenePos);

    // Actions on selection
    void deleteSelected();
    void rotateSelected();

    // Snap scene point to grid
    QPointF snapToGrid(const QPointF &pt) const;

    SchematicModel *model_ = nullptr;       // non-owning; lives in MainWindow
    QGraphicsScene *scene_ = nullptr;

    Tool tool_ = Tool::Select;
    double gridMm_ = 2.5;

    // PlaceComponent state
    QString pendingSymbol_;
    QGraphicsItem *ghostItem_ = nullptr;

    // Wire state
    bool wiringActive_ = false;
    QPointF wireStartScene_;
    QVector<QPointF> wirePoints_;           // accumulated polyline
    QGraphicsPathItem *wireGhostItem_ = nullptr;

    // Item ↔ id lookups (populated by buildScene / addXxxToScene)
    QHash<SchematicInstanceItem *, QString> itemToInstanceId_;
    QHash<QGraphicsItem *, QString>         itemToWireId_;
};

} // namespace laserapp
