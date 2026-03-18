// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include "pcb_design_types.h"
#include "pcb_autorouter.h"

#include <QGraphicsItem>
#include <QGraphicsObject>
#include <QGraphicsView>
#include <QVector>
#include <QMap>
#include <QPair>
#include <QString>

namespace laserapp {

// ── Forward declarations ──────────────────────────────────────────────────────

class PcbComponentItem;

// ── Constants ─────────────────────────────────────────────────────────────────

/// Scene units per millimetre.  1 scene unit = 0.25 mm → kScale 4.0.
constexpr double kPcbScalePixPerMm = 4.0;

// ── Layer colours ─────────────────────────────────────────────────────────────

inline QColor pcbLayerColor(PcbLayer layer) {
    switch (layer) {
    case PcbLayer::TopCopper:     return QColor(210, 50,  50,  200);
    case PcbLayer::BottomCopper:  return QColor(50,  100, 210, 200);
    case PcbLayer::TopSilkscreen: return QColor(240, 220, 60,  220);
    case PcbLayer::BoardOutline:  return QColor(200, 200, 200, 255);
    default:                      return QColor(160, 160, 160, 180);
    }
}

// ── PcbComponentItem ──────────────────────────────────────────────────────────

/**
 * Visual representation of a single placed PCB component.
 * Movable; emits componentMoved(ref, newScenePos) when dragged.
 */
class PcbComponentItem : public QGraphicsObject
{
    Q_OBJECT
public:
    explicit PcbComponentItem(const PcbPlacedComponent &comp,
                              double scalePixPerMm = kPcbScalePixPerMm,
                              QGraphicsItem *parent = nullptr);

    QRectF  boundingRect() const override;
    void    paint(QPainter *, const QStyleOptionGraphicsItem *, QWidget *) override;

    const QString &componentRef() const { return comp_.reference; }
    QPointF        boardPos() const;    ///< position in board mm

signals:
    void componentMoved(const QString &reference, QPointF newBoardPosMm);

protected:
    QVariant itemChange(GraphicsItemChange change, const QVariant &value) override;

private:
    PcbPlacedComponent comp_;
    double             scale_  = kPcbScalePixPerMm;
    QRectF             bounds_;
};

// ── PcbLayoutCanvas ───────────────────────────────────────────────────────────

/**
 * Interactive PCB layout view.
 *
 * Features:
 *  - Renders components, traces, vias, pads, board outline
 *  - Ratsnest (unrouted connections shown as thin dashed lines)
 *  - DRC overlay (red circles with tooltips at violation sites)
 *  - Drag-and-drop component repositioning
 *  - One-click autoroute + DRC buttons (caller wires signal/slots or
 *    calls autoRoute() / runDrc() directly)
 *  - Layer visibility toggle via setLayerVisible()
 *  - Active layer selection for trace placement
 */
class PcbLayoutCanvas : public QGraphicsView
{
    Q_OBJECT
public:
    explicit PcbLayoutCanvas(PcbBoard *board, QWidget *parent = nullptr);

    // ── Board management ──
    void setBoard(PcbBoard *board);
    void refreshAll();                ///< Full rebuild of scene from board data

    // ── Layer control ──
    void setLayerVisible(PcbLayer layer, bool visible);
    void setActiveLayer(PcbLayer layer);
    PcbLayer activeLayer() const { return activeLayer_; }

    // ── Operations ──
    void autoRoute();                 ///< PcbAutoRouter::routeAll + refresh
    void runDrc();                    ///< PcbDrc::checkAll + overlay
    void clearDrcOverlay();

    // ── Export ──
    bool exportGerber(const QString &outputDir, const QString &stem);

    // ── Read-only board access (for external toolbar buttons) ──
    const PcbBoard *board() const { return board_; }
    PcbBoard       *board()       { return board_; }

    /// Most recent DRC violations (empty until runDrc() is called)
    const QVector<DrcViolation> &lastViolations() const { return violations_; }

signals:
    void boardChanged();              ///< Emitted after any board mutation
    void drcCompleted(int errorCount);
    void routeCompleted(int unroutedNets);
    void statusMessage(const QString &msg);

protected:
    void wheelEvent(QWheelEvent *)   override;
    void keyPressEvent(QKeyEvent *)  override;
    void contextMenuEvent(QContextMenuEvent *) override;

private:
    // ── Scene builders ──
    void buildScene();
    void addBoardOutline();
    void addComponents();
    void addTraces();
    void addVias();
    void addRatsnest();
    void addDrcOverlay();

    // ── Helpers ──
    QPointF mmToScene(const QPointF &mm) const;
    QPointF sceneToMm(const QPointF &scene) const;

    // ── Data ──
    PcbBoard                               *board_       = nullptr;
    QGraphicsScene                         *scene_       = nullptr;
    PcbLayer                                activeLayer_ = PcbLayer::TopCopper;
    QMap<PcbLayer, bool>                    layerVisible_;
    QVector<DrcViolation>                   violations_;
    QMap<PcbComponentItem *, QString>       itemToRef_;
    double                                  scale_       = kPcbScalePixPerMm;
};

} // namespace laserapp
