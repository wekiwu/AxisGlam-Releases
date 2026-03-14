// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include <QPointF>
#include <QPolygonF>
#include <QString>
#include <QVector>

namespace laserapp {

struct PcbBoard;
struct PcbTrace;
struct PcbPad;
enum class PcbLayer;
class SchematicModel;

// ═══════════════════════════════════════════════════════════════════
// Copper Pour Zone
// ═══════════════════════════════════════════════════════════════════

struct PcbZone {
    int id = -1;
    QString netName;
    int layer = 0; // cast to PcbLayer
    QPolygonF outline;
    double clearance = 0.3;    // mm to other nets
    double minWidth = 0.2;     // mm minimum copper width
    bool isFilled = false;
    QVector<QPolygonF> filledPolygons;

    // Thermal relief
    bool thermalRelief = true;
    double thermalGap = 0.3;
    double thermalSpokeWidth = 0.5;
    int thermalSpokes = 4;

    // Hatched fill (vs solid)
    bool hatchFill = false;
    double hatchWidth = 0.5;
    double hatchGap = 0.5;
    double hatchAngle = 45.0;

    int priority = 0; // higher = fills over lower priority zones
};

// ═══════════════════════════════════════════════════════════════════
// Differential Pair Definition
// ═══════════════════════════════════════════════════════════════════

struct DifferentialPair {
    QString netPositive;
    QString netNegative;
    double spacing = 0.15;      // mm gap between traces
    double traceWidth = 0.1;    // mm trace width
    double impedance = 100.0;   // ohm target impedance
    bool lengthMatched = true;
    double maxSkew = 0.5;       // mm max length difference
};

// ═══════════════════════════════════════════════════════════════════
// Schematic BOM Entry
// ═══════════════════════════════════════════════════════════════════

struct SchematicBomEntry {
    QString reference;
    QString value;
    QString footprint;
    QString description;
    int quantity = 1;
};

// ═══════════════════════════════════════════════════════════════════
// Zone Filler + Diff Pair Router + Schematic BOM
// ═══════════════════════════════════════════════════════════════════

class PcbZoneFiller {
public:
    // ── Zone fill ───────────────────────────────────────────────
    /// Fill a copper zone by subtracting clearances around pads/traces of other nets
    static void fillZone(PcbZone &zone, const PcbBoard &board);
    static void fillAllZones(QVector<PcbZone> &zones, const PcbBoard &board);
    static void unfillZone(PcbZone &zone);

    // ── Differential pair routing ───────────────────────────────
    static QVector<QPointF> routeDifferentialPair(
        const QVector<QPointF> &centerPath, double spacing);

    /// Microstrip impedance: Z₀ = 87/√(εr+1.41) × ln(5.98h/(0.8w+t))
    static double computeTraceImpedance(double traceWidth, double dielectricHeight,
                                        double dielectricK, double copperThickness = 0.035,
                                        bool microstrip = true);

    // ── Length matching ─────────────────────────────────────────
    static double traceLength(const QVector<QPointF> &points);
    static QVector<QPointF> addMeander(const QVector<QPointF> &points,
                                        double targetLength,
                                        double amplitude = 0.5,
                                        double spacing = 0.3);

    // ── BOM from schematic ──────────────────────────────────────
    static QVector<SchematicBomEntry> generateBomFromSchematic(
        const SchematicModel &schematic);
    static QString exportBomCsv(const QVector<SchematicBomEntry> &bom);

private:
    PcbZoneFiller() = delete;

    static QVector<QPolygonF> subtractClearances(
        const QPolygonF &zoneOutline, const PcbBoard &board,
        const QString &netName, double clearance);
    static QPolygonF padClearancePolygon(const QPointF &center, double width,
                                         double height, double clearance);
    static QPolygonF traceClearancePolygon(const QVector<QPointF> &points,
                                           double traceWidth, double clearance);
};

} // namespace laserapp
