// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

// fill_algorithms.cpp — Advanced fill/hatch algorithm implementations.
//
// Provides eulerian-circuit and spiral-contour fills beyond the basic
// scanline already embedded in gcode_export.cpp.

#include "fill_algorithms.h"
#include "main_helpers.h"

#include <QTransform>
#include <QtMath>
#include <algorithm>
#include <cmath>
#include <limits>
#include <map>
#include <set>
#include <vector>

namespace laserapp {

// ── Helpers ─────────────────────────────────────────────────────────────

static QVector<QPolygonF> toPolygonsMm(const QPainterPath &shape)
{
    QList<QPolygonF> list = shape.toFillPolygons();
    QVector<QPolygonF> out;
    out.reserve(list.size());
    for (const QPolygonF &p : list)
        if (p.size() >= 3) out.push_back(p);
    return out;
}

static void collectIntersections(const QPolygonF &poly, double y, QVector<double> &xs)
{
    for (int i = 0; i < poly.size(); ++i) {
        const QPointF &a = poly[i];
        const QPointF &b = poly[(i + 1) % poly.size()];
        if ((a.y() <= y && b.y() > y) || (b.y() <= y && a.y() > y)) {
            double t = (y - a.y()) / (b.y() - a.y());
            xs.push_back(a.x() + t * (b.x() - a.x()));
        }
    }
}

struct ScanSegment {
    double x0, x1, y;
};

static QVector<ScanSegment> generateScanlines(const QVector<QPolygonF> &polys,
                                               double spacing, double angle,
                                               bool /*bidirectional*/)
{
    if (polys.isEmpty()) return {};

    // Compute bounding rect
    QRectF bounds;
    bool first = true;
    for (const QPolygonF &p : polys) {
        QRectF b = p.boundingRect();
        bounds = first ? b : bounds.united(b);
        first = false;
    }
    if (!bounds.isValid()) return {};

    QPointF center = bounds.center();
    double angleRad = qDegreesToRadians(angle);
    bool rotated = std::abs(angle) > 1e-6;

    // Transform polygons into scan space (rotated so angle becomes horizontal)
    QVector<QPolygonF> scanPolys;
    if (rotated) {
        QTransform rot;
        rot.translate(center.x(), center.y());
        rot.rotate(-angle);
        rot.translate(-center.x(), -center.y());
        for (const QPolygonF &p : polys)
            scanPolys.push_back(rot.map(p));
    } else {
        scanPolys = polys;
    }

    // Compute scan bounds
    QRectF scanBounds;
    first = true;
    for (const QPolygonF &p : scanPolys) {
        QRectF b = p.boundingRect();
        scanBounds = first ? b : scanBounds.united(b);
        first = false;
    }

    double step = std::max(0.01, spacing);
    QVector<ScanSegment> segs;

    for (double y = scanBounds.top() + step * 0.5;
         y <= scanBounds.bottom() - step * 0.5 + 1e-9; y += step) {
        QVector<double> xs;
        for (const QPolygonF &p : scanPolys)
            collectIntersections(p, y, xs);

        if (xs.size() < 2) continue;
        std::sort(xs.begin(), xs.end());
        if (xs.size() % 2 == 1) xs.pop_back();

        for (int i = 0; i + 1 < xs.size(); i += 2) {
            segs.push_back({xs[i], xs[i + 1], y});
        }
    }

    // Rotate segments back to original space
    if (rotated) {
        QTransform invRot;
        invRot.translate(center.x(), center.y());
        invRot.rotate(angle);
        invRot.translate(-center.x(), -center.y());
        for (ScanSegment &s : segs) {
            QPointF a = invRot.map(QPointF(s.x0, s.y));
            QPointF b = invRot.map(QPointF(s.x1, s.y));
            s.x0 = a.x(); s.x1 = b.x(); s.y = a.y();
            // Store y from point a; both should be same in rotated space
        }
    }

    return segs;
}

// ── Scanline fill ───────────────────────────────────────────────────────

FillToolpath fillScanline(const QPainterPath &shape, const FillParams &params)
{
    auto polys = toPolygonsMm(shape);
    auto segs = generateScanlines(polys, params.spacingMm, params.angleDeg, params.bidirectional);

    FillToolpath tp;
    tp.reserve(segs.size() * 2);

    QPointF cur(0, 0);
    bool hasCur = false;

    for (int i = 0; i < segs.size(); ++i) {
        const auto &s = segs[i];
        bool rev = params.bidirectional && (i % 2 == 1);
        QPointF a(s.x0, s.y);
        QPointF b(s.x1, s.y);
        if (rev) std::swap(a, b);

        if (hasCur) {
            tp.push_back({cur, a, true}); // travel
        }
        tp.push_back({a, b, false}); // cut
        cur = b;
        hasCur = true;
    }

    return tp;
}

// ── Cross-hatch fill ────────────────────────────────────────────────────

FillToolpath fillCrossHatch(const QPainterPath &shape, const FillParams &params)
{
    FillToolpath tp = fillScanline(shape, params);

    FillParams pass2 = params;
    pass2.angleDeg = params.angleDeg + params.crossAngle2;
    FillToolpath tp2 = fillScanline(shape, pass2);

    // Connect the two passes with a travel
    if (!tp.empty() && !tp2.empty()) {
        tp.push_back({tp.back().end, tp2.front().start, true});
    }
    tp.append(tp2);
    return tp;
}

// ── Eulerian fill ───────────────────────────────────────────────────────
//
// Builds a graph from scanline segment endpoints, then finds an
// Euler-circuit (or set of paths with minimal lifts) to connect all
// segments with minimal travel moves.

FillToolpath fillEulerian(const QPainterPath &shape, const FillParams &params)
{
    auto polys = toPolygonsMm(shape);
    auto segs = generateScanlines(polys, params.spacingMm, params.angleDeg, params.bidirectional);
    if (segs.isEmpty()) return {};

    // Build a graph where each segment is an edge.
    // We want to traverse all edges with minimal "travel" edges added.
    // Strategy: greedily connect closest endpoints.

    struct Seg { QPointF a, b; bool used; };
    QVector<Seg> graph;
    graph.reserve(segs.size());
    for (const auto &s : segs) {
        graph.push_back({QPointF(s.x0, s.y), QPointF(s.x1, s.y), false});
    }

    FillToolpath tp;
    tp.reserve(segs.size() * 2);

    // Greedy nearest-neighbor with endpoint matching for euler-like traversal
    QPointF cur(0, 0);
    int remaining = graph.size();

    while (remaining > 0) {
        // Find nearest unused segment (check both endpoints)
        int bestIdx = -1;
        bool bestReverse = false;
        double bestDist = std::numeric_limits<double>::max();

        for (int i = 0; i < graph.size(); ++i) {
            if (graph[i].used) continue;
            double dA = QLineF(cur, graph[i].a).length();
            double dB = QLineF(cur, graph[i].b).length();
            if (dA < bestDist) { bestDist = dA; bestIdx = i; bestReverse = false; }
            if (dB < bestDist) { bestDist = dB; bestIdx = i; bestReverse = true; }
        }

        if (bestIdx < 0) break;

        graph[bestIdx].used = true;
        --remaining;

        QPointF a = bestReverse ? graph[bestIdx].b : graph[bestIdx].a;
        QPointF b = bestReverse ? graph[bestIdx].a : graph[bestIdx].b;

        if (bestDist > 1e-4) {
            tp.push_back({cur, a, true}); // travel
        }
        tp.push_back({a, b, false}); // cut
        cur = b;
    }

    return tp;
}

// ── Spiral / Contour fill ───────────────────────────────────────────────
//
// Inward-offset the shape boundary progressively until nothing remains.
// Uses QPainterPathStroker to approximate offsets.

FillToolpath fillSpiral(const QPainterPath &shape, const FillParams &params)
{
    FillToolpath tp;
    double offset = params.spacingMm;
    if (offset < 0.01) offset = 0.1;

    int maxPasses = params.spiralPasses > 0 ? params.spiralPasses : 500;

    QPainterPath current = shape;
    QPointF cur(0, 0);
    bool hasCur = false;

    for (int pass = 0; pass < maxPasses; ++pass) {
        // Convert to polylines and add to toolpath
        QList<QPolygonF> contours = current.toSubpathPolygons();
        if (contours.isEmpty()) break;

        bool anyValid = false;
        for (const QPolygonF &contour : contours) {
            if (contour.size() < 3) continue;

            QPointF first = contour.first();
            if (hasCur) {
                tp.push_back({cur, first, true}); // travel to start
            }

            for (int i = 0; i + 1 < contour.size(); ++i) {
                tp.push_back({contour[i], contour[i + 1], false}); // cut
            }
            // Close the loop
            if (contour.first() != contour.last()) {
                tp.push_back({contour.last(), contour.first(), false});
            }

            cur = contour.first();
            hasCur = true;
            anyValid = true;
        }

        if (!anyValid) break;

        // Shrink the shape inward by offset
        QPainterPathStroker stroker;
        stroker.setWidth(offset * 2.0); // full width = 2*inset
        stroker.setJoinStyle(Qt::MiterJoin);

        QPainterPath stroked = stroker.createStroke(current);
        QPainterPath inner = main_helpers::safeDiff(current, stroked);

        // If inner area is trivially small, stop
        if (inner.isEmpty() || inner.boundingRect().width() < offset * 0.5
            || inner.boundingRect().height() < offset * 0.5) {
            break;
        }

        current = inner;
    }

    return tp;
}

// ── Dispatcher ──────────────────────────────────────────────────────────

FillToolpath generateFill(const QPainterPath &shape,
                          FillStrategy strategy,
                          const FillParams &params)
{
    switch (strategy) {
    case FillStrategy::Scanline:   return fillScanline(shape, params);
    case FillStrategy::CrossHatch: return fillCrossHatch(shape, params);
    case FillStrategy::Eulerian:   return fillEulerian(shape, params);
    case FillStrategy::Spiral:     return fillSpiral(shape, params);
    }
    return fillScanline(shape, params);
}

} // namespace laserapp
