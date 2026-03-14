// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include "pcb_design_types.h"
#include <QHash>
#include <QPointF>
#include <QRectF>
#include <QVector>

namespace laserapp {

// ═══════════════════════════════════════════════════════════════
//  PCB Layout Data Model
// ═══════════════════════════════════════════════════════════════

enum class PcbLayer {
    TopCopper,
    InnerCopper1,
    InnerCopper2,
    InnerCopper3,
    InnerCopper4,
    BottomCopper,
    TopSilkscreen,
    BottomSilkscreen,
    TopSolderMask,
    BottomSolderMask,
    TopPaste,
    BottomPaste,
    BoardOutline
};

struct PcbPad {
    int id = -1;
    QString componentRef;
    QString pinName;
    QString netName;
    QPointF position;
    double width = 1.6;
    double height = 1.6;
    double drillDiameter = 0.8; ///< 0 = SMD pad
    bool isThrough = true;
    int layer = 0; // PcbLayer enum value
};

struct PcbTrace {
    int id = -1;
    QString netName;
    QVector<QPointF> points;
    double width = 0.25;
    PcbLayer layer = PcbLayer::TopCopper;
};

struct PcbVia {
    int id = -1;
    QString netName;
    QPointF position;
    double outerDiameter = 0.6;
    double drillDiameter = 0.3;
    PcbLayer startLayer = PcbLayer::TopCopper;
    PcbLayer endLayer = PcbLayer::BottomCopper;
};

struct PcbPlacedComponent {
    int id = -1;
    QString reference;   ///< e.g. "U1", "R3", "C5"
    QString footprint;   ///< e.g. "QFP-44", "0805", "SOT-23"
    QString value;       ///< e.g. "10k", "100nF", "ATmega328P"
    QPointF position;
    double rotation = 0.0;
    bool onBottom = false;
    QVector<PcbPad> pads;
};

struct PcbBoard {
    double width = 100.0;
    double height = 80.0;
    int layerCount = 2;
    QVector<PcbPlacedComponent> components;
    QVector<PcbTrace> traces;
    QVector<PcbVia> vias;
    QVector<PcbPad> allPads; ///< Flattened pad list for routing
    QVector<PcbNet> nets;
    PcbRuleSet rules;
};

// ═══════════════════════════════════════════════════════════════
//  A* Maze Router
// ═══════════════════════════════════════════════════════════════

class PcbAutoRouter {
public:
    struct RouteResult {
        int totalNets = 0;
        int routedNets = 0;
        int failedNets = 0;
        QStringList failedNetNames;
        QVector<PcbTrace> traces;
        QVector<PcbVia> vias;
    };

    /// Route all nets on the board using A* maze routing.
    static RouteResult routeAll(PcbBoard &board);

    /// Route a single net between its pads.
    static QVector<PcbTrace> routeNet(const PcbBoard &board,
                                       const QString &netName,
                                       const QVector<PcbPad> &pads,
                                       const QVector<PcbTrace> &existingTraces);

    /// Configuration
    struct Config {
        double gridResolution = 0.1;  ///< mm per grid cell
        int maxSearchNodes = 500000;
        double viaCost = 5.0;         ///< Extra cost for via placement
        bool allow45Degree = true;
        bool preferShortest = true;
    };
    static Config &config();

private:
    struct GridCell {
        int x = 0, y = 0;
        int layer = 0;
    };

    struct AStarNode {
        GridCell cell;
        double gCost = 0.0;
        double fCost = 0.0;
        int parentIdx = -1;
    };

    /// A* pathfinding between two grid cells.
    static QVector<GridCell> aStarRoute(
        const GridCell &start, const GridCell &end,
        const QVector<QVector<QVector<bool>>> &blocked, // [layer][y][x]
        int gridW, int gridH, int layers);

    /// Build obstacle grid from existing traces and pads.
    static QVector<QVector<QVector<bool>>> buildObstacleGrid(
        const PcbBoard &board, double gridRes,
        int gridW, int gridH, int layers,
        const QVector<PcbTrace> &extraTraces,
        const QString &excludeNet);

    /// Convert world coords to grid coords.
    static GridCell worldToGrid(const QPointF &pt, int layer, double gridRes);
    static QPointF gridToWorld(const GridCell &cell, double gridRes);

    /// Simplify path by removing collinear points.
    static QVector<QPointF> simplifyPath(const QVector<QPointF> &path);
};

// ═══════════════════════════════════════════════════════════════
//  Design Rule Check (DRC)
// ═══════════════════════════════════════════════════════════════

struct DrcViolation {
    enum Type {
        TraceWidth,
        TraceClearance,
        ViaDrill,
        ViaAnnularRing,
        PadClearance,
        CopperToEdge,
        UnroutedNet,
        ShortCircuit,
        AcidTrap,
        ThermalRelief,
        SilkOverPad
    };
    Type type = TraceWidth;
    QString description;
    QPointF location;
    double actualValue = 0.0;
    double requiredValue = 0.0;
    PcbIssueSeverity severity = PcbIssueSeverity::Error;
    QString netName;
    QString componentRef;
};

class PcbDrc {
public:
    /// Run all design rule checks on the board.
    static QVector<DrcViolation> checkAll(const PcbBoard &board);

    /// Individual checks
    static QVector<DrcViolation> checkTraceWidth(const PcbBoard &board);
    static QVector<DrcViolation> checkClearance(const PcbBoard &board);
    static QVector<DrcViolation> checkViaDrill(const PcbBoard &board);
    static QVector<DrcViolation> checkAnnularRing(const PcbBoard &board);
    static QVector<DrcViolation> checkCopperToEdge(const PcbBoard &board);
    static QVector<DrcViolation> checkUnroutedNets(const PcbBoard &board);
    static QVector<DrcViolation> checkShortCircuits(const PcbBoard &board);
};

// ═══════════════════════════════════════════════════════════════
//  Gerber RS-274X Export
// ═══════════════════════════════════════════════════════════════

class GerberExporter {
public:
    struct GerberFileSet {
        QHash<PcbLayer, QByteArray> layerFiles;
        QByteArray drillFile;   ///< Excellon drill format
    };

    /// Export all PCB layers to Gerber RS-274X + Excellon drill file.
    static GerberFileSet exportAll(const PcbBoard &board);

    /// Export a single copper layer.
    static QByteArray exportLayer(const PcbBoard &board, PcbLayer layer);

    /// Export drill file in Excellon format.
    static QByteArray exportDrillFile(const PcbBoard &board);

    /// Export board outline.
    static QByteArray exportBoardOutline(const PcbBoard &board);
};

} // namespace laserapp
