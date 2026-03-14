// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "main_parts/offset_helpers.h"

#include <cmath>
#include "main_helpers.h"
#include "geometry_helpers.h"

namespace main_parts::offset_helpers {

int64_t mmToInt(double mm, double scale) {
    return (int64_t)std::llround(mm * scale);
}

double intToMm(int64_t v, double scale) {
    return double(v) / scale;
}

Clipper2Lib::JoinType joinTypeForCorner(CornerStyle cs) {
    switch (cs) {
        case CornerStyle::Bevel: return Clipper2Lib::JoinType::Square;
        case CornerStyle::Round: return Clipper2Lib::JoinType::Round;
        default: return Clipper2Lib::JoinType::Miter;
    }
}

Clipper2Lib::Paths64 polygonsToPaths64(const QVector<QPolygonF> &polys, double kScale) {
    using namespace Clipper2Lib;
    Paths64 out;
    out.reserve(size_t(polys.size()));
    for (const QPolygonF &p : polys) {
        // Copy and drop explicit closing point if present.
        QPolygonF base = p;
        if (base.size() >= 2 && base.first() == base.last()) base.removeLast();
        if (base.size() < 3) continue;
        Path64 path;
        path.reserve(size_t(base.size()));
        Point64 lastPt;
        bool hasLast = false;
        for (const QPointF &pt : base) {
            Point64 cur(mmToInt(pt.x(), kScale), mmToInt(pt.y(), kScale));
            if (hasLast && cur == lastPt) continue;
            path.push_back(cur);
            lastPt = cur;
            hasLast = true;
        }
        if (path.size() >= 3) out.push_back(std::move(path));
    }
    return out;
}

QVector<QPolygonF> paths64ToPolygonsMm(const Paths64 &paths, double kScale) {
    QVector<QPolygonF> out;
    out.reserve(int(paths.size()));
    for (const auto &pp : paths) {
        QPolygonF poly;
        poly.reserve(int(pp.size()) + 1);
        for (const auto &pt : pp) {
            poly.push_back(QPointF(intToMm(pt.x, kScale), intToMm(pt.y, kScale)));
        }
        // Ensure closed
        if (!poly.isEmpty() && poly.first() != poly.last()) poly.push_back(poly.first());
        out.push_back(std::move(poly));
    }
    return out;
}

Clipper2Lib::Paths64 inflateAndUnion(const Clipper2Lib::Paths64 &input, double delta, Clipper2Lib::JoinType jt, double miterLimit, Clipper2Lib::FillRule fillRule) {
    using namespace Clipper2Lib;
    if (input.empty()) return Paths64();
    Paths64 inflated = InflatePaths(input, delta, jt, EndType::Polygon, miterLimit);
    if (inflated.empty()) return Paths64();
    Paths64 uni = Union(inflated, fillRule);
    return uni;
}

QVector<QPolygonF> simplifyPolygons(const QVector<QPolygonF> &polys, double simplifyMm) {
    QVector<QPolygonF> out;
    out.reserve(polys.size());
    for (const QPolygonF &p : polys) {
        if (p.size() < 4) continue;
        // rdpSimplify expects a closed polygon (first==last)
        QPolygonF closed = p;
        if (closed.first() != closed.last()) closed.push_back(closed.first());
        if (simplifyMm > 0.0) {
            QPolygonF simp = main_helpers::rdpSimplify(closed, simplifyMm);
            if (simp.size() >= 4) out.push_back(simp);
        } else {
            out.push_back(closed);
        }
    }
    return out;
}

QVector<QPainterPath> polygonsToPainterPaths(const QVector<QPolygonF> &polys) {
    QVector<QPainterPath> out;
    out.reserve(polys.size());
    for (const QPolygonF &poly : polys) {
        if (poly.size() < 4) continue;
        QPainterPath p;
        p.setFillRule(Qt::WindingFill);
        p.addPolygon(poly);
        out.push_back(std::move(p));
    }
    return out;
}

QPainterPath computeOffsetFromClosedPolygons(const QVector<QPolygonF> &closedPolys, double deltaMm, CornerStyle cornerStyle, double miterLimit, double simplifyMm, Qt::FillRule fillRule, double kScale) {
    using namespace Clipper2Lib;
    QPainterPath outPath;
    if (closedPolys.empty()) return outPath;
    const JoinType jt = joinTypeForCorner(cornerStyle);
    const double deltaScaled = deltaMm * kScale;
    // Convert polygons to integer Clipper paths
    Paths64 input = polygonsToPaths64(closedPolys, kScale);
    if (input.empty()) return outPath;
    // Inflate and union
    Paths64 uni = inflateAndUnion(input, deltaScaled, jt, miterLimit, (fillRule == Qt::OddEvenFill) ? FillRule::EvenOdd : FillRule::NonZero);
    if (uni.empty()) return outPath;
    // Convert back to mm polygons, simplify, and build painter paths
    QVector<QPolygonF> mmPolys = paths64ToPolygonsMm(uni, kScale);
    QVector<QPolygonF> simp = simplifyPolygons(mmPolys, simplifyMm);
    QVector<QPainterPath> paths = polygonsToPainterPaths(simp);
    outPath.setFillRule(fillRule);
    for (const QPainterPath &p : paths) outPath.addPath(p);
    return outPath;
}

QVector<bool> computeIsHoleForPolygons(const QVector<QVector<QPolygonF>> &perShapePolys) {
    QVector<bool> out;
    out.resize(perShapePolys.size());
    // Build QPainterPath for each shape and choose a test point per shape.
    struct Info { QPainterPath path; QPointF testPt; bool valid = false; };
    QVector<Info> infos;
    infos.resize(perShapePolys.size());
    for (int i = 0; i < perShapePolys.size(); ++i) {
        const auto &polys = perShapePolys[i];
        QPainterPath closed;
        closed.setFillRule(Qt::WindingFill);
        QPointF fallback;
        bool hasFallback = false;
        for (const QPolygonF &polyIn : polys) {
            if (polyIn.size() < 3) continue;
            QPolygonF poly = polyIn;
            if (poly.first() != poly.last()) poly.push_back(poly.first());
            if (poly.size() < 4) continue;
            closed.addPolygon(poly);
            if (!hasFallback) { fallback = poly.first(); hasFallback = true; }
        }
        if (closed.isEmpty() || !hasFallback) { infos[i].valid = false; continue; }
        QPointF tp = closed.boundingRect().center();
        if (!closed.contains(tp)) tp = fallback;
        infos[i].path = std::move(closed);
        infos[i].testPt = tp;
        infos[i].valid = true;
    }

    for (int i = 0; i < infos.size(); ++i) {
        if (!infos[i].valid) { out[i] = false; continue; }
        int containerCount = 0;
        const QPointF &tp = infos[i].testPt;
        for (int j = 0; j < infos.size(); ++j) {
            if (i == j) continue;
            if (!infos[j].valid) continue;
            if (infos[j].path.contains(tp)) ++containerCount;
        }
        out[i] = ((containerCount % 2) == 1);
    }
    return out;
}

} // namespace main_parts::offset_helpers
