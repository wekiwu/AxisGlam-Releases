// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "canvas_2d_advanced_ops.h"
#include "main_helpers.h"

#include <QtMath>
#include <QLineF>
#include <QRectF>
#include <QTransform>
#include <algorithm>
#include <cmath>

namespace laserapp {
namespace canvas_2d_ops {

// ═══════════════════════════════════════════════════════════════
//  Internal helpers
// ═══════════════════════════════════════════════════════════════

static QVector<QPointF> extractVertices(const QPainterPath &path)
{
    QVector<QPointF> pts;
    for (int i = 0; i < path.elementCount(); ++i) {
        const auto &e = path.elementAt(i);
        if (e.type == QPainterPath::MoveToElement
            || e.type == QPainterPath::LineToElement) {
            pts.append(QPointF(e.x, e.y));
        }
    }
    return pts;
}

static bool isClosed(const QPainterPath &path)
{
    if (path.elementCount() < 2) return false;
    const auto &first = path.elementAt(0);
    const auto &last = path.elementAt(path.elementCount() - 1);
    return QPointF(first.x, first.y) == QPointF(last.x, last.y)
           || (last.type == QPainterPath::MoveToElement);
}

static double cross2D(const QPointF &a, const QPointF &b)
{
    return a.x() * b.y() - a.y() * b.x();
}

static double dot2D(const QPointF &a, const QPointF &b)
{
    return a.x() * b.x() + a.y() * b.y();
}

static double vecLength(const QPointF &v)
{
    return std::sqrt(v.x() * v.x() + v.y() * v.y());
}

static QPointF normalized(const QPointF &v)
{
    double len = vecLength(v);
    if (len < 1e-12) return QPointF(0, 0);
    return v / len;
}

// ═══════════════════════════════════════════════════════════════
//  Fillet
// ═══════════════════════════════════════════════════════════════

bool filletCorner(const QPointF &p0, const QPointF &corner,
                  const QPointF &p1, double radius,
                  QPointF &arcStart, QPointF &arcEnd,
                  QPointF &arcCenter, double &startAngle,
                  double &sweepAngle)
{
    QPointF d0 = normalized(p0 - corner);
    QPointF d1 = normalized(p1 - corner);

    double cosA = dot2D(d0, d1);
    cosA = std::clamp(cosA, -1.0, 1.0);
    double halfAngle = std::acos(cosA) / 2.0;
    if (halfAngle < 1e-6) return false; // Collinear

    double tanHalf = std::tan(halfAngle);
    if (tanHalf < 1e-12) return false; // Degenerate

    double dist = radius / tanHalf; // Distance from corner along each edge

    // Check edges are long enough
    double len0 = vecLength(p0 - corner);
    double len1 = vecLength(p1 - corner);
    if (dist > len0 * 0.999 || dist > len1 * 0.999) return false;

    arcStart = corner + d0 * dist;
    arcEnd = corner + d1 * dist;

    // Arc center: offset from corner along the angle bisector
    QPointF bisector = normalized(d0 + d1);
    double centerDist = radius / std::sin(halfAngle);
    arcCenter = corner + bisector * centerDist;

    // Compute arc angles for QPainterPath::arcTo
    QPointF toStart = arcStart - arcCenter;
    QPointF toEnd = arcEnd - arcCenter;
    startAngle = std::atan2(-toStart.y(), toStart.x()); // Qt uses CW-positive Y
    double endAngle = std::atan2(-toEnd.y(), toEnd.x());

    sweepAngle = endAngle - startAngle;
    // Normalize sweep to pick shorter arc
    if (sweepAngle > M_PI) sweepAngle -= 2.0 * M_PI;
    if (sweepAngle < -M_PI) sweepAngle += 2.0 * M_PI;

    // Convert to degrees for Qt
    startAngle = qRadiansToDegrees(startAngle);
    sweepAngle = qRadiansToDegrees(sweepAngle);

    return true;
}

QPainterPath filletPath(const QPainterPath &path, double radius,
                        const QVector<int> &indices,
                        int *outSkippedCorners)
{
    if (outSkippedCorners) *outSkippedCorners = 0;
    if (radius <= 0.0) return path;

    auto pts = extractVertices(path);
    if (pts.size() < 3) return path;

    bool closed = isClosed(path);
    if (closed && pts.size() > 1
        && pts.first() == pts.last()) {
        pts.removeLast();
    }

    int n = pts.size();
    QPainterPath result;
    int skippedCount = 0;

    auto shouldFillet = [&](int idx) {
        if (indices.isEmpty()) return true;
        return indices.contains(idx);
    };

    for (int i = 0; i < n; ++i) {
        int prev = (i - 1 + n) % n;
        int next = (i + 1) % n;

        if (!closed && (i == 0 || i == n - 1)) {
            // Open path endpoints — no fillet
            if (i == 0)
                result.moveTo(pts[i]);
            else
                result.lineTo(pts[i]);
            continue;
        }

        if (!shouldFillet(i)) {
            if (result.elementCount() == 0)
                result.moveTo(pts[i]);
            else
                result.lineTo(pts[i]);
            continue;
        }

        QPointF arcS, arcE, arcC;
        double startA, sweepA;
        if (filletCorner(pts[prev], pts[i], pts[next], radius,
                         arcS, arcE, arcC, startA, sweepA)) {
            if (result.elementCount() == 0)
                result.moveTo(arcS);
            else
                result.lineTo(arcS);
            // Draw arc: use arcTo with bounding rect
            QRectF arcRect(arcC.x() - radius, arcC.y() - radius,
                           radius * 2.0, radius * 2.0);
            result.arcTo(arcRect, startA, sweepA);
        } else {
            // Radius too large for this corner's adjacent edges — skip fillet,
            // draw to the sharp vertex and record the miss.
            ++skippedCount;
            if (result.elementCount() == 0)
                result.moveTo(pts[i]);
            else
                result.lineTo(pts[i]);
        }
    }

    if (closed)
        result.closeSubpath();

    if (outSkippedCorners) *outSkippedCorners = skippedCount;
    return result;
}

// ═══════════════════════════════════════════════════════════════
//  Chamfer
// ═══════════════════════════════════════════════════════════════

QPainterPath chamferPath(const QPainterPath &path, double distance,
                         const QVector<int> &indices)
{
    if (distance <= 0.0) return path;

    auto pts = extractVertices(path);
    if (pts.size() < 3) return path;

    bool closed = isClosed(path);
    if (closed && pts.size() > 1
        && pts.first() == pts.last()) {
        pts.removeLast();
    }

    int n = pts.size();
    QPainterPath result;

    auto shouldChamfer = [&](int idx) {
        if (indices.isEmpty()) return true;
        return indices.contains(idx);
    };

    for (int i = 0; i < n; ++i) {
        int prev = (i - 1 + n) % n;
        int next = (i + 1) % n;

        if (!closed && (i == 0 || i == n - 1)) {
            if (i == 0) result.moveTo(pts[i]);
            else result.lineTo(pts[i]);
            continue;
        }

        if (!shouldChamfer(i)) {
            if (result.elementCount() == 0)
                result.moveTo(pts[i]);
            else
                result.lineTo(pts[i]);
            continue;
        }

        QPointF d0 = normalized(pts[prev] - pts[i]);
        QPointF d1 = normalized(pts[next] - pts[i]);
        double len0 = vecLength(pts[prev] - pts[i]);
        double len1 = vecLength(pts[next] - pts[i]);

        double clampDist = std::min({distance, len0 * 0.499, len1 * 0.499});
        if (clampDist < 1e-6) {
            if (result.elementCount() == 0)
                result.moveTo(pts[i]);
            else
                result.lineTo(pts[i]);
            continue;
        }

        QPointF cs = pts[i] + d0 * clampDist; // Chamfer start
        QPointF ce = pts[i] + d1 * clampDist; // Chamfer end

        if (result.elementCount() == 0)
            result.moveTo(cs);
        else
            result.lineTo(cs);
        result.lineTo(ce);
    }

    if (closed)
        result.closeSubpath();

    return result;
}

// ═══════════════════════════════════════════════════════════════
//  Offset — using QPainterPathStroker (Clipper2 bridge optional)
// ═══════════════════════════════════════════════════════════════

QVector<QPainterPath> offsetPath(const QPainterPath &path, double distance,
                                  int precision)
{
    Q_UNUSED(precision)
    if (qFuzzyIsNull(distance)) return {path};

    QPainterPathStroker stroker;
    stroker.setWidth(std::abs(distance) * 2.0);
    stroker.setJoinStyle(Qt::MiterJoin);
    stroker.setCapStyle(Qt::FlatCap);

    QPainterPath stroked = stroker.createStroke(path);

    QPainterPath result;
    if (distance > 0)
        result = main_helpers::safeUnite(path, stroked);
    else
        result = main_helpers::safeDiff(path, stroked);

    // Decompose into separate sub-paths
    QVector<QPainterPath> paths;
    const auto subPolys = result.toSubpathPolygons(QTransform());
    for (const auto &poly : subPolys) {
        if (poly.size() < 3) continue;
        QPainterPath sp;
        sp.addPolygon(poly);
        sp.closeSubpath();
        paths.append(sp);
    }
    if (paths.isEmpty())
        paths.append(path);
    return paths;
}

// ═══════════════════════════════════════════════════════════════
//  Line-Line Intersection (helper for trim/extend)
// ═══════════════════════════════════════════════════════════════

/// Intersect segments (a1→a2) and (b1→b2).
/// Returns true if they cross; intersection stored in `out`.
/// `tA` ∈ [0,1] means intersection is within segment A.
static bool segmentIntersect(const QPointF &a1, const QPointF &a2,
                             const QPointF &b1, const QPointF &b2,
                             QPointF &out, double &tA, double &tB)
{
    QPointF da = a2 - a1;
    QPointF db = b2 - b1;
    double denom = cross2D(da, db);
    if (std::abs(denom) < 1e-12) return false; // Parallel

    QPointF ab = b1 - a1;
    tA = cross2D(ab, db) / denom;
    tB = cross2D(ab, da) / denom;
    out = a1 + da * tA;
    return true;
}

// ═══════════════════════════════════════════════════════════════
//  Path Intersections
// ═══════════════════════════════════════════════════════════════

QVector<QPointF> pathIntersections(const QPainterPath &a,
                                    const QPainterPath &b)
{
    QVector<QPointF> result;
    auto vertsA = extractVertices(a);
    auto vertsB = extractVertices(b);

    for (int i = 0; i + 1 < vertsA.size(); ++i) {
        for (int j = 0; j + 1 < vertsB.size(); ++j) {
            QPointF pt;
            double tA, tB;
            if (segmentIntersect(vertsA[i], vertsA[i + 1],
                                 vertsB[j], vertsB[j + 1],
                                 pt, tA, tB)) {
                if (tA >= -1e-9 && tA <= 1.0 + 1e-9
                    && tB >= -1e-9 && tB <= 1.0 + 1e-9) {
                    result.append(pt);
                }
            }
        }
    }
    return result;
}

// ═══════════════════════════════════════════════════════════════
//  Trim
// ═══════════════════════════════════════════════════════════════

QVector<QPainterPath> trimPath(const QPainterPath &pathToTrim,
                                const QPainterPath &boundary)
{
    auto verts = extractVertices(pathToTrim);
    auto vertsB = extractVertices(boundary);

    if (verts.size() < 2)
        return {pathToTrim};

    // Collect all intersection parameters along pathToTrim
    struct Hit { double globalT; QPointF point; };
    QVector<Hit> hits;

    double totalLen = 0;
    QVector<double> segStart; // cumulative length at each segment start
    for (int i = 0; i + 1 < verts.size(); ++i) {
        segStart.append(totalLen);
        totalLen += vecLength(verts[i + 1] - verts[i]);
    }

    if (totalLen < 1e-12)
        return {pathToTrim};

    for (int i = 0; i + 1 < verts.size(); ++i) {
        for (int j = 0; j + 1 < vertsB.size(); ++j) {
            QPointF pt;
            double tA, tB;
            if (segmentIntersect(verts[i], verts[i + 1],
                                 vertsB[j], vertsB[j + 1],
                                 pt, tA, tB)) {
                if (tA >= 0.0 && tA <= 1.0 && tB >= 0.0 && tB <= 1.0) {
                    double segLen = vecLength(verts[i + 1] - verts[i]);
                    double globalT = (segStart[i] + tA * segLen) / totalLen;
                    hits.append({globalT, pt});
                }
            }
        }
    }

    if (hits.isEmpty())
        return {pathToTrim};

    // Sort by parameter
    std::sort(hits.begin(), hits.end(),
              [](const Hit &a, const Hit &b) { return a.globalT < b.globalT; });

    // Split path at each intersection
    QVector<QPainterPath> segments;
    double prevT = 0.0;
    QPainterPath current;
    int vertIdx = 0;
    double cumLen = 0;

    auto addPoint = [&](const QPointF &pt) {
        if (current.elementCount() == 0)
            current.moveTo(pt);
        else
            current.lineTo(pt);
    };

    addPoint(verts[0]);

    for (const auto &hit : hits) {
        // Walk forward to the segment containing this hit
        while (vertIdx + 1 < verts.size()) {
            double segLen = vecLength(verts[vertIdx + 1] - verts[vertIdx]);
            double segEndT = (cumLen + segLen) / totalLen;

            if (segEndT >= hit.globalT - 1e-12) {
                // Hit is within this segment
                addPoint(hit.point);
                segments.append(current);
                current = QPainterPath();
                addPoint(hit.point);
                break;
            }

            addPoint(verts[vertIdx + 1]);
            cumLen += segLen;
            vertIdx++;
        }
    }

    // Complete the remaining path
    while (vertIdx + 1 < verts.size()) {
        addPoint(verts[vertIdx + 1]);
        vertIdx++;
    }
    if (current.elementCount() > 1)
        segments.append(current);

    return segments;
}

// ═══════════════════════════════════════════════════════════════
//  Extend
// ═══════════════════════════════════════════════════════════════

QPainterPath extendPath(const QPainterPath &path,
                        const QPainterPath &boundary,
                        bool extendStart, bool extendEnd)
{
    auto verts = extractVertices(path);
    if (verts.size() < 2)
        return path;

    auto findExtension = [&](const QPointF &endpoint,
                              const QPointF &direction) -> QPointF {
        // Cast a ray from endpoint in direction, find nearest intersection
        QPointF farPoint = endpoint + direction * 100000.0;
        auto bVerts = extractVertices(boundary);

        double bestT = 1e18;
        QPointF bestPt = farPoint;
        bool found = false;

        for (int j = 0; j + 1 < bVerts.size(); ++j) {
            QPointF pt;
            double tA, tB;
            if (segmentIntersect(endpoint, farPoint,
                                 bVerts[j], bVerts[j + 1],
                                 pt, tA, tB)) {
                if (tA > 1e-6 && tB >= 0.0 && tB <= 1.0 && tA < bestT) {
                    bestT = tA;
                    bestPt = pt;
                    found = true;
                }
            }
        }
        return found ? bestPt : endpoint;
    };

    QPainterPath result;
    int n = verts.size();

    if (extendStart) {
        QPointF dir = normalized(verts[0] - verts[1]);
        QPointF newStart = findExtension(verts[0], dir);
        result.moveTo(newStart);
        result.lineTo(verts[0]);
    } else {
        result.moveTo(verts[0]);
    }

    for (int i = 1; i < n; ++i)
        result.lineTo(verts[i]);

    if (extendEnd) {
        QPointF dir = normalized(verts[n - 1] - verts[n - 2]);
        QPointF newEnd = findExtension(verts[n - 1], dir);
        result.lineTo(newEnd);
    }

    return result;
}

// ═══════════════════════════════════════════════════════════════
//  Tangent Snapping
// ═══════════════════════════════════════════════════════════════

QVector<QPointF> tangentPointsToCircle(const QPointF &center, double radius,
                                        const QPointF &external)
{
    QVector<QPointF> result;
    QPointF d = external - center;
    double dist = vecLength(d);
    if (dist <= radius) return result; // Inside or on circle — no tangent

    double angle = std::acos(radius / dist);
    double baseAngle = std::atan2(d.y(), d.x());

    // Two tangent angles
    for (double sign : {-1.0, 1.0}) {
        double tAngle = baseAngle + sign * angle;
        // Tangent point on circle perpendicular to the tangent line
        double perpAngle = tAngle + sign * M_PI / 2.0;
        QPointF tp = center + QPointF(std::cos(perpAngle),
                                       std::sin(perpAngle)) * radius;
        result.append(tp);
    }
    return result;
}

QPointF pathTangentAt(const QPainterPath &path, double t)
{
    double len = path.length();
    if (len < 1e-12) return QPointF(1, 0);

    double pos = t * len;
    double delta = std::max(0.01, len * 0.0001);

    double t1 = std::max(0.0, (pos - delta) / len);
    double t2 = std::min(1.0, (pos + delta) / len);

    QPointF p1 = path.pointAtPercent(t1);
    QPointF p2 = path.pointAtPercent(t2);

    return normalized(p2 - p1);
}

QPointF nearestPointOnPath(const QPainterPath &path, const QPointF &point,
                            double *outT)
{
    // Binary search refinement over path percent
    const int coarseSteps = 100;
    double bestT = 0.0;
    double bestDist = 1e18;

    for (int i = 0; i <= coarseSteps; ++i) {
        double t = static_cast<double>(i) / coarseSteps;
        QPointF pt = path.pointAtPercent(t);
        double d = vecLength(pt - point);
        if (d < bestDist) {
            bestDist = d;
            bestT = t;
        }
    }

    // Refine with tighter search
    double lo = std::max(0.0, bestT - 1.0 / coarseSteps);
    double hi = std::min(1.0, bestT + 1.0 / coarseSteps);
    for (int iter = 0; iter < 20; ++iter) {
        double m1 = lo + (hi - lo) / 3.0;
        double m2 = hi - (hi - lo) / 3.0;
        double d1 = vecLength(path.pointAtPercent(m1) - point);
        double d2 = vecLength(path.pointAtPercent(m2) - point);
        if (d1 < d2)
            hi = m2;
        else
            lo = m1;
    }

    bestT = (lo + hi) / 2.0;
    if (outT) *outT = bestT;
    return path.pointAtPercent(bestT);
}

// ═══════════════════════════════════════════════════════════════
//  Constraint Visualization
// ═══════════════════════════════════════════════════════════════

static void addArrowHead(QPainterPath &path, const QPointF &tip,
                          const QPointF &direction, double size)
{
    QPointF d = normalized(direction);
    QPointF perp(-d.y(), d.x());
    QPointF base = tip - d * size;
    path.moveTo(tip);
    path.lineTo(base + perp * size * 0.4);
    path.moveTo(tip);
    path.lineTo(base - perp * size * 0.4);
}

ConstraintVisual buildDistanceIndicator(const QPointF &a, const QPointF &b,
                                         double offset, const QString &unit)
{
    ConstraintVisual cv;
    QPointF dir = b - a;
    double dist = vecLength(dir);
    QPointF n = normalized(dir);
    QPointF perp(-n.y(), n.x());

    QPointF a2 = a + perp * offset;
    QPointF b2 = b + perp * offset;

    // Extension lines
    cv.indicatorPath.moveTo(a);
    cv.indicatorPath.lineTo(a2);
    cv.indicatorPath.moveTo(b);
    cv.indicatorPath.lineTo(b2);

    // Dimension line
    cv.indicatorPath.moveTo(a2);
    cv.indicatorPath.lineTo(b2);

    // Arrows
    addArrowHead(cv.indicatorPath, a2, n, 5.0);
    addArrowHead(cv.indicatorPath, b2, -n, 5.0);

    // Label
    cv.labelPosition = (a2 + b2) / 2.0 + perp * 4.0;
    cv.labelText = QString::number(dist, 'f', 2) + QLatin1Char(' ') + unit;

    return cv;
}

ConstraintVisual buildAngleIndicator(const QPointF &vertex,
                                      const QPointF &armA,
                                      const QPointF &armB,
                                      double radius)
{
    ConstraintVisual cv;
    QPointF dA = normalized(armA - vertex);
    QPointF dB = normalized(armB - vertex);

    double angA = std::atan2(dA.y(), dA.x());
    double angB = std::atan2(dB.y(), dB.x());
    double sweep = angB - angA;
    if (sweep < 0) sweep += 2.0 * M_PI;

    // Draw arc
    QRectF rect(vertex.x() - radius, vertex.y() - radius,
                radius * 2, radius * 2);
    cv.indicatorPath.arcMoveTo(rect, -qRadiansToDegrees(angA));
    cv.indicatorPath.arcTo(rect, -qRadiansToDegrees(angA),
                           -qRadiansToDegrees(sweep));

    // Label at midpoint of arc
    double midAngle = angA + sweep / 2.0;
    cv.labelPosition = vertex + QPointF(std::cos(midAngle),
                                         std::sin(midAngle)) * (radius + 8);
    cv.labelText = QString::number(qRadiansToDegrees(sweep), 'f', 1)
                   + QStringLiteral("°");

    return cv;
}

ConstraintVisual buildRadiusIndicator(const QPointF &center, double radius,
                                       double angle, const QString &unit)
{
    ConstraintVisual cv;
    QPointF endpoint = center + QPointF(std::cos(angle),
                                         std::sin(angle)) * radius;
    cv.indicatorPath.moveTo(center);
    cv.indicatorPath.lineTo(endpoint);
    addArrowHead(cv.indicatorPath, endpoint,
                 endpoint - center, 5.0);

    cv.labelPosition = (center + endpoint) / 2.0 + QPointF(0, -6);
    cv.labelText = QStringLiteral("R")
                   + QString::number(radius, 'f', 2)
                   + QLatin1Char(' ') + unit;

    return cv;
}

} // namespace canvas_2d_ops
} // namespace laserapp
