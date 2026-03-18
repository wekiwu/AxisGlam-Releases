// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "pcb_zone_fill.h"
#include "main_helpers.h"
#include "pcb_autorouter.h"
#include "pcb_schematic.h"

#include <QJsonArray>
#include <algorithm>
#include <cmath>

namespace laserapp {

// ═══════════════════════════════════════════════════════════════════
// Clearance polygon for a pad (rounded rect approximation)
// ═══════════════════════════════════════════════════════════════════

QPolygonF PcbZoneFiller::padClearancePolygon(const QPointF &center, double width,
                                              double height, double clearance)
{
    // Create a rectangular clearance region around a pad
    const double hw = (width + 2.0 * clearance) / 2.0;
    const double hh = (height + 2.0 * clearance) / 2.0;
    QPolygonF poly;
    poly << QPointF(center.x() - hw, center.y() - hh)
         << QPointF(center.x() + hw, center.y() - hh)
         << QPointF(center.x() + hw, center.y() + hh)
         << QPointF(center.x() - hw, center.y() + hh);
    return poly;
}

// ═══════════════════════════════════════════════════════════════════
// Clearance polygon for a trace (thickened polyline)
// ═══════════════════════════════════════════════════════════════════

QPolygonF PcbZoneFiller::traceClearancePolygon(const QVector<QPointF> &points,
                                                double traceWidth, double clearance)
{
    if (points.size() < 2) return {};

    // Build a thick-line outline by offsetting each segment
    const double halfW = (traceWidth + 2.0 * clearance) / 2.0;
    QPolygonF outline;

    // Forward pass (left side of each segment)
    for (int i = 0; i < points.size() - 1; ++i) {
        const double dx = points[i + 1].x() - points[i].x();
        const double dy = points[i + 1].y() - points[i].y();
        const double len = std::sqrt(dx * dx + dy * dy);
        if (len < 1e-10) continue;
        const double nx = -dy / len * halfW;
        const double ny = dx / len * halfW;
        outline << QPointF(points[i].x() + nx, points[i].y() + ny);
        outline << QPointF(points[i + 1].x() + nx, points[i + 1].y() + ny);
    }

    // Backward pass (right side of each segment)
    for (int i = points.size() - 1; i > 0; --i) {
        const double dx = points[i - 1].x() - points[i].x();
        const double dy = points[i - 1].y() - points[i].y();
        const double len = std::sqrt(dx * dx + dy * dy);
        if (len < 1e-10) continue;
        const double nx = -dy / len * halfW;
        const double ny = dx / len * halfW;
        outline << QPointF(points[i].x() + nx, points[i].y() + ny);
        outline << QPointF(points[i - 1].x() + nx, points[i - 1].y() + ny);
    }

    return outline;
}

// ═══════════════════════════════════════════════════════════════════
// Subtract clearances from zone outline
// ═══════════════════════════════════════════════════════════════════

QVector<QPolygonF> PcbZoneFiller::subtractClearances(
    const QPolygonF &zoneOutline, const PcbBoard &board,
    const QString &netName, double clearance)
{
    // Start with the zone outline as a QPainterPath, then subtract clearance regions
    QPainterPath zonePath;
    zonePath.addPolygon(zoneOutline);
    zonePath.closeSubpath();

    // Subtract pad clearances for pads NOT on the same net
    for (const auto &pad : board.allPads) {
        if (pad.netName == netName) continue; // same net, no clearance needed
        const auto clrPoly = padClearancePolygon(pad.position, pad.width,
                                                  pad.height, clearance);
        QPainterPath padPath;
        padPath.addPolygon(clrPoly);
        padPath.closeSubpath();
        zonePath = main_helpers::safeDiff(zonePath, padPath);
    }

    // Subtract trace clearances for traces NOT on the same net
    for (const auto &trace : board.traces) {
        if (trace.netName == netName) continue;
        const auto clrPoly = traceClearancePolygon(trace.points, trace.width, clearance);
        if (clrPoly.isEmpty()) continue;
        QPainterPath tracePath;
        tracePath.addPolygon(clrPoly);
        tracePath.closeSubpath();
        zonePath = main_helpers::safeDiff(zonePath, tracePath);
    }

    // Subtract via clearances for vias NOT on the same net
    for (const auto &via : board.vias) {
        if (via.netName == netName) continue;
        QPainterPath viaPath;
        viaPath.addEllipse(via.position, via.outerDiameter / 2.0 + clearance,
                           via.outerDiameter / 2.0 + clearance);
        zonePath = main_helpers::safeDiff(zonePath, viaPath);
    }

    // Convert result path back to polygons
    QVector<QPolygonF> result;
    const auto polys = zonePath.toSubpathPolygons();
    for (const auto &p : polys) {
        if (p.size() >= 3)
            result.append(p);
    }

    return result;
}

// ═══════════════════════════════════════════════════════════════════
// Fill a single zone
// ═══════════════════════════════════════════════════════════════════

void PcbZoneFiller::fillZone(PcbZone &zone, const PcbBoard &board)
{
    if (zone.outline.size() < 3) return;

    zone.filledPolygons = subtractClearances(zone.outline, board,
                                             zone.netName, zone.clearance);
    zone.isFilled = !zone.filledPolygons.isEmpty();
}

void PcbZoneFiller::fillAllZones(QVector<PcbZone> &zones, const PcbBoard &board)
{
    // Sort by priority (lower priority fills first, higher overwrites)
    std::sort(zones.begin(), zones.end(),
              [](const PcbZone &a, const PcbZone &b) {
                  return a.priority < b.priority;
              });

    for (auto &zone : zones)
        fillZone(zone, board);
}

void PcbZoneFiller::unfillZone(PcbZone &zone)
{
    zone.filledPolygons.clear();
    zone.isFilled = false;
}

// ═══════════════════════════════════════════════════════════════════
// Differential Pair Routing
// ═══════════════════════════════════════════════════════════════════

QVector<QPointF> PcbZoneFiller::routeDifferentialPair(
    const QVector<QPointF> &centerPath, double spacing)
{
    // Generate two parallel traces offset by ±spacing/2 from center path
    // Returns interleaved points: [pos0, neg0, pos1, neg1, ...]
    QVector<QPointF> result;
    if (centerPath.size() < 2) return result;

    const double halfSpacing = spacing / 2.0;

    for (int i = 0; i < centerPath.size(); ++i) {
        QPointF normal;
        if (i == 0) {
            // Use direction from first to second point
            const double dx = centerPath[1].x() - centerPath[0].x();
            const double dy = centerPath[1].y() - centerPath[0].y();
            const double len = std::sqrt(dx * dx + dy * dy);
            if (len > 1e-10) normal = QPointF(-dy / len, dx / len);
        } else if (i == centerPath.size() - 1) {
            // Use direction from second-to-last to last point
            const double dx = centerPath[i].x() - centerPath[i - 1].x();
            const double dy = centerPath[i].y() - centerPath[i - 1].y();
            const double len = std::sqrt(dx * dx + dy * dy);
            if (len > 1e-10) normal = QPointF(-dy / len, dx / len);
        } else {
            // Average normals of adjacent segments for smooth corners
            const double dx1 = centerPath[i].x() - centerPath[i - 1].x();
            const double dy1 = centerPath[i].y() - centerPath[i - 1].y();
            const double dx2 = centerPath[i + 1].x() - centerPath[i].x();
            const double dy2 = centerPath[i + 1].y() - centerPath[i].y();
            const double len1 = std::sqrt(dx1 * dx1 + dy1 * dy1);
            const double len2 = std::sqrt(dx2 * dx2 + dy2 * dy2);
            double nx = 0, ny = 0;
            if (len1 > 1e-10) { nx += -dy1 / len1; ny += dx1 / len1; }
            if (len2 > 1e-10) { nx += -dy2 / len2; ny += dx2 / len2; }
            const double nlen = std::sqrt(nx * nx + ny * ny);
            if (nlen > 1e-10) normal = QPointF(nx / nlen, ny / nlen);
        }

        result << QPointF(centerPath[i].x() + normal.x() * halfSpacing,
                          centerPath[i].y() + normal.y() * halfSpacing);
        result << QPointF(centerPath[i].x() - normal.x() * halfSpacing,
                          centerPath[i].y() - normal.y() * halfSpacing);
    }

    return result;
}

double PcbZoneFiller::computeTraceImpedance(double traceWidth, double dielectricHeight,
                                             double dielectricK, double copperThickness,
                                             bool microstrip)
{
    if (traceWidth <= 0 || dielectricHeight <= 0 || dielectricK <= 0)
        return 0.0;

    if (microstrip) {
        // Microstrip impedance formula (IPC-2141)
        // Z₀ = 87 / √(εr + 1.41) × ln(5.98h / (0.8w + t))
        const double arg = 5.98 * dielectricHeight / (0.8 * traceWidth + copperThickness);
        if (arg <= 1.0) return 0.0;
        return 87.0 / std::sqrt(dielectricK + 1.41) * std::log(arg);
    } else {
        // Stripline impedance formula
        // Z₀ = 60 / √εr × ln(4b / (0.67π(0.8w + t)))
        const double b = 2.0 * dielectricHeight + copperThickness;
        const double denom = 0.67 * M_PI * (0.8 * traceWidth + copperThickness);
        if (denom <= 0) return 0.0;
        const double arg = 4.0 * b / denom;
        if (arg <= 1.0) return 0.0;
        return 60.0 / std::sqrt(dielectricK) * std::log(arg);
    }
}

// ═══════════════════════════════════════════════════════════════════
// Length Matching
// ═══════════════════════════════════════════════════════════════════

double PcbZoneFiller::traceLength(const QVector<QPointF> &points)
{
    double len = 0;
    for (int i = 1; i < points.size(); ++i) {
        const double dx = points[i].x() - points[i - 1].x();
        const double dy = points[i].y() - points[i - 1].y();
        len += std::sqrt(dx * dx + dy * dy);
    }
    return len;
}

QVector<QPointF> PcbZoneFiller::addMeander(const QVector<QPointF> &points,
                                            double targetLength,
                                            double amplitude, double spacing)
{
    const double currentLength = traceLength(points);
    if (currentLength >= targetLength || points.size() < 2)
        return points; // already long enough

    const double extraLength = targetLength - currentLength;

    // Add serpentine meander on the longest segment
    int longestIdx = 0;
    double longestLen = 0;
    for (int i = 1; i < points.size(); ++i) {
        const double dx = points[i].x() - points[i - 1].x();
        const double dy = points[i].y() - points[i - 1].y();
        const double segLen = std::sqrt(dx * dx + dy * dy);
        if (segLen > longestLen) {
            longestLen = segLen;
            longestIdx = i;
        }
    }

    if (longestLen < spacing * 2) return points; // segment too short for meander

    // Compute meander parameters
    // Each meander period adds ~4*amplitude of extra length
    const double periodExtraLen = 4.0 * amplitude;
    const int periods = std::max(1, static_cast<int>(extraLength / periodExtraLen));
    const double actualSpacing = longestLen / (periods * 2 + 1);

    // Direction and normal of the segment
    const QPointF &pA = points[longestIdx - 1];
    const QPointF &pB = points[longestIdx];
    const double dx = pB.x() - pA.x();
    const double dy = pB.y() - pA.y();
    const double len = std::sqrt(dx * dx + dy * dy);
    const QPointF dir(dx / len, dy / len);
    const QPointF normal(-dir.y(), dir.x());

    // Generate meander points
    QVector<QPointF> result;
    for (int i = 0; i < longestIdx; ++i)
        result.append(points[i]);

    for (int p = 0; p < periods; ++p) {
        const double t0 = (p * 2 + 1) * actualSpacing;
        const double t1 = (p * 2 + 2) * actualSpacing;
        const double sign = (p % 2 == 0) ? 1.0 : -1.0;

        result << QPointF(pA.x() + dir.x() * t0, pA.y() + dir.y() * t0);
        result << QPointF(pA.x() + dir.x() * t0 + normal.x() * amplitude * sign,
                          pA.y() + dir.y() * t0 + normal.y() * amplitude * sign);
        result << QPointF(pA.x() + dir.x() * t1 + normal.x() * amplitude * sign,
                          pA.y() + dir.y() * t1 + normal.y() * amplitude * sign);
        result << QPointF(pA.x() + dir.x() * t1, pA.y() + dir.y() * t1);
    }

    for (int i = longestIdx; i < points.size(); ++i)
        result.append(points[i]);

    return result;
}

// ═══════════════════════════════════════════════════════════════════
// BOM from Schematic
// ═══════════════════════════════════════════════════════════════════

QVector<SchematicBomEntry> PcbZoneFiller::generateBomFromSchematic(
    const SchematicModel &schematic)
{
    // Netlist extraction gathers all component instances across all sheets
    QHash<QString, SchematicBomEntry> byValue; // key = value|symbolName
    const auto netlist = schematic.extractNetlist();
    for (const auto &inst : netlist.components) {
        const QString key = inst.value + QStringLiteral("|") +
                            inst.symbolName;
        if (byValue.contains(key)) {
            byValue[key].quantity++;
            byValue[key].reference += QStringLiteral(", ") + inst.reference;
        } else {
            SchematicBomEntry entry;
            entry.reference = inst.reference;
            entry.value = inst.value;
            // Look up footprint from the symbol's pins
            // (footprint field is on SchematicSymbol, not instance directly)
            entry.footprint = inst.symbolName;
            entry.description = inst.symbolName;
            entry.quantity = 1;
            byValue[key] = entry;
        }
    }

    return byValue.values().toVector();
}

QString PcbZoneFiller::exportBomCsv(const QVector<SchematicBomEntry> &bom)
{
    QString csv;
    csv += QStringLiteral("Reference,Value,Footprint,Description,Quantity\n");

    for (const auto &entry : bom) {
        csv += QStringLiteral("\"%1\",\"%2\",\"%3\",\"%4\",%5\n")
                   .arg(entry.reference, entry.value, entry.footprint,
                        entry.description)
                   .arg(entry.quantity);
    }

    return csv;
}

} // namespace laserapp
