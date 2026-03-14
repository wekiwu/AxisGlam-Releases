// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "extrude_ops.h"
#include "mesh_import.h"
#include "svg_structured.h"
#include "mesh_ops.h"

#include <QPainterPath>
#include <QPolygonF>
#include <QTransform>
#include <QtMath>
#include <algorithm>
#include <cmath>


#ifdef LASERAPP_USE_MANIFOLD
#include <manifold/manifold.h>
#endif

namespace laserapp {

// ============================================================================
// SVG-to-3D Extrusion (using Manifold)
// ============================================================================

TriangleMesh extrudePath(const QPainterPath &path, const ExtrudeParams &params) {
    if (path.isEmpty() || qFuzzyIsNull(params.height))
        return {};

#ifdef LASERAPP_USE_MANIFOLD
    // Convert QPainterPath to Manifold Polygons
    QList<QPolygonF> subpaths = path.toSubpathPolygons();
    if (subpaths.isEmpty()) return {};

    manifold::Polygons polys;
    for (const auto &poly : subpaths) {
        if (poly.size() < 3) continue;
        manifold::SimplePolygon sp;
        sp.reserve(poly.size());
        for (const auto &pt : poly) {
            sp.push_back({pt.x(), pt.y()});
        }
        polys.push_back(std::move(sp));
    }

    if (polys.empty()) return {};

    try {
        int divisions = params.divisions;
        if (divisions <= 0 && (!qFuzzyIsNull(params.twistDegrees) ||
            !qFuzzyCompare(params.scaleTop, 1.0f))) {
            divisions = qMax(1, int(std::abs(params.height) / 2.0f));
        }

        auto solid = manifold::Manifold::Extrude(
            polys,
            static_cast<double>(params.height),
            divisions,
            static_cast<double>(params.twistDegrees),
            manifold::vec2{static_cast<double>(params.scaleTop),
                           static_cast<double>(params.scaleTop)}
        );

        if (solid.Status() != manifold::Manifold::Error::NoError)
            return {};

        auto result = mesh_ops::toTriangleMesh(solid);

        // Center Z if requested
        if (params.centerZ) {
            float halfH = params.height / 2.0f;
            for (auto &v : result.vertices) {
                v.setZ(v.z() - halfH);
            }
        }

        return result;
    } catch (...) {
        return {};
    }
#else
    // Fallback: Simple manual extrusion without Manifold
    Q_UNUSED(params)
    return {};
#endif
}

TriangleMesh extrudeShape(const SvgShape &shape, const ExtrudeParams &params) {
    // Convert shape to QPainterPath in scene coordinates
    QPainterPath scenePath;

    switch (shape.type) {
    case SvgShapeType::Rect:
        scenePath.addRect(shape.rect);
        break;
    case SvgShapeType::Ellipse:
    case SvgShapeType::Circle:
        scenePath.addEllipse(shape.rect);
        break;
    case SvgShapeType::Path:
        scenePath = shape.path;
        break;
    case SvgShapeType::Polygon: {
        if (shape.points.size() >= 3) {
            QPolygonF poly;
            for (const auto &pt : shape.points) poly << pt;
            scenePath.addPolygon(poly);
            scenePath.closeSubpath();
        }
        break;
    }
    case SvgShapeType::Text:
        // Text needs to be converted to paths first
        return {};
    default:
        return {};
    }

    if (scenePath.isEmpty()) return {};

    // Apply shape transform
    QTransform xform;
    xform.translate(shape.translate.x(), shape.translate.y());
    xform = xform * shape.transform;
    scenePath = xform.map(scenePath);

    // Center the path around origin
    QRectF bounds = scenePath.boundingRect();
    QTransform center;
    center.translate(-bounds.center().x(), -bounds.center().y());
    scenePath = center.map(scenePath);

    return extrudePath(scenePath, params);
}

// ============================================================================
// Revolve
// ============================================================================

TriangleMesh revolvePath(const QPainterPath &path, float degrees, int segments) {
    if (path.isEmpty()) return {};

#ifdef LASERAPP_USE_MANIFOLD
    QList<QPolygonF> subpaths = path.toSubpathPolygons();
    if (subpaths.isEmpty()) return {};

    manifold::Polygons polys;
    for (const auto &poly : subpaths) {
        if (poly.size() < 3) continue;
        manifold::SimplePolygon sp;
        sp.reserve(poly.size());
        for (const auto &pt : poly) {
            // For revolve, X becomes the radius, Y becomes the height
            sp.push_back({pt.x(), pt.y()});
        }
        polys.push_back(std::move(sp));
    }

    if (polys.empty()) return {};

    try {
        auto solid = manifold::Manifold::Revolve(
            polys, segments, static_cast<double>(degrees));

        if (solid.Status() != manifold::Manifold::Error::NoError)
            return {};

        return mesh_ops::toTriangleMesh(solid);
    } catch (...) {
        return {};
    }
#else
    Q_UNUSED(degrees)
    Q_UNUSED(segments)
    return {};
#endif
}

// ============================================================================
// CNC Mill G-code Generation
// ============================================================================

QString generateMillGcode(const QPainterPath &contour, const MillParams &params) {
    if (contour.isEmpty()) return {};

    QString gcode;
    QTextStream out(&gcode);
    out.setRealNumberPrecision(4);
    out.setRealNumberNotation(QTextStream::FixedNotation);

    // Header
    out << "; CNC Mill G-code generated by AxisGlam\n";
    out << "; Strategy: ";
    switch (params.strategy) {
    case MillParams::Strategy::Pocket:  out << "Pocket\n"; break;
    case MillParams::Strategy::Contour: out << "Contour\n"; break;
    case MillParams::Strategy::Facing:  out << "Facing\n"; break;
    case MillParams::Strategy::Drill:   out << "Drill\n"; break;
    }
    out << QString("; Tool: %1mm end mill\n").arg(params.toolDiameter, 0, 'f', 2);
    out << QString("; Depth: %1mm, Step down: %2mm\n")
           .arg(params.targetDepth, 0, 'f', 2)
           .arg(params.stepDown, 0, 'f', 2);
    out << "\n";

    // Setup
    out << "G90 ; Absolute positioning\n";
    out << "G21 ; mm units\n";
    out << "G17 ; XY plane\n";
    out << QString("M3 S%1 ; Spindle on\n").arg(int(params.spindleRpm));
    out << QString("G0 Z%1 ; Safe height\n").arg(params.safeZ, 0, 'f', 2);
    out << "\n";

    float toolRadius = params.toolDiameter / 2.0f;

    if (params.strategy == MillParams::Strategy::Contour) {
        // Contour cutting: follow the path outline at each depth
        QList<QPolygonF> polys = contour.toSubpathPolygons();

        float currentZ = params.stockTop;
        while (currentZ > params.targetDepth) {
            currentZ = qMax(currentZ - params.stepDown, params.targetDepth);

            for (const auto &poly : polys) {
                if (poly.size() < 2) continue;

                // Offset for tool radius (simplified: just follow the path)
                float offset = params.climbMill ? -toolRadius : toolRadius;
                Q_UNUSED(offset) // Full offsetting would use Clipper2

                // Rapid to first point
                out << QString("G0 X%1 Y%2\n")
                       .arg(poly[0].x(), 0, 'f', 4)
                       .arg(poly[0].y(), 0, 'f', 4);
                out << QString("G1 Z%1 F%2\n")
                       .arg(currentZ, 0, 'f', 4)
                       .arg(params.feedZ, 0, 'f', 1);

                // Cut along path
                for (int i = 1; i < poly.size(); ++i) {
                    out << QString("G1 X%1 Y%2 F%3\n")
                           .arg(poly[i].x(), 0, 'f', 4)
                           .arg(poly[i].y(), 0, 'f', 4)
                           .arg(params.feedXY, 0, 'f', 1);
                }

                // Close the contour
                if (poly.size() > 2) {
                    out << QString("G1 X%1 Y%2\n")
                           .arg(poly[0].x(), 0, 'f', 4)
                           .arg(poly[0].y(), 0, 'f', 4);
                }

                // Retract
                out << QString("G0 Z%1\n").arg(params.safeZ, 0, 'f', 2);
            }
        }
    } else if (params.strategy == MillParams::Strategy::Pocket) {
        // Pocket: zigzag raster fill within the contour bounds
        QRectF bounds = contour.boundingRect();
        float stepOverMm = params.toolDiameter * params.stepOver;

        float currentZ = params.stockTop;
        while (currentZ > params.targetDepth) {
            currentZ = qMax(currentZ - params.stepDown, params.targetDepth);

            bool forward = true;
            float y = bounds.top() + toolRadius;
            while (y < bounds.bottom() - toolRadius) {
                float xStart = forward ? bounds.left() + toolRadius : bounds.right() - toolRadius;
                float xEnd   = forward ? bounds.right() - toolRadius : bounds.left() + toolRadius;

                // Check if this scanline intersects the contour
                if (contour.contains(QPointF(bounds.center().x(), y))) {
                    out << QString("G0 X%1 Y%2\n")
                           .arg(xStart, 0, 'f', 4).arg(y, 0, 'f', 4);
                    out << QString("G1 Z%1 F%2\n")
                           .arg(currentZ, 0, 'f', 4).arg(params.feedZ, 0, 'f', 1);
                    out << QString("G1 X%1 Y%2 F%3\n")
                           .arg(xEnd, 0, 'f', 4).arg(y, 0, 'f', 4)
                           .arg(params.feedXY, 0, 'f', 1);
                    out << QString("G0 Z%1\n").arg(params.safeZ, 0, 'f', 2);
                }

                y += stepOverMm;
                forward = !forward;
            }
        }
    } else if (params.strategy == MillParams::Strategy::Drill) {
        // Drill: peck drill at centroid of each sub-path
        QList<QPolygonF> polys = contour.toSubpathPolygons();
        for (const auto &poly : polys) {
            if (poly.size() < 3) continue;
            QPointF center;
            for (const auto &pt : poly) center += pt;
            center /= poly.size();

            out << QString("G0 X%1 Y%2\n")
                   .arg(center.x(), 0, 'f', 4).arg(center.y(), 0, 'f', 4);

            // Peck drilling
            float currentZ = params.stockTop;
            while (currentZ > params.targetDepth) {
                currentZ = qMax(currentZ - params.stepDown, params.targetDepth);
                out << QString("G1 Z%1 F%2\n")
                       .arg(currentZ, 0, 'f', 4).arg(params.feedZ, 0, 'f', 1);
                out << QString("G0 Z%1\n").arg(params.safeZ, 0, 'f', 2);
            }
        }
    } else if (params.strategy == MillParams::Strategy::Facing) {
        // Facing: raster across full stock bounds
        QRectF bounds = contour.boundingRect();
        float margin = params.toolDiameter;
        bounds.adjust(-margin, -margin, margin, margin);
        float stepOverMm = params.toolDiameter * params.stepOver;

        out << QString("G0 X%1 Y%2\n")
               .arg(bounds.left(), 0, 'f', 4).arg(bounds.top(), 0, 'f', 4);

        float currentZ = params.stockTop;
        while (currentZ > params.targetDepth) {
            currentZ = qMax(currentZ - params.stepDown, params.targetDepth);
            out << QString("G1 Z%1 F%2\n")
                   .arg(currentZ, 0, 'f', 4).arg(params.feedZ, 0, 'f', 1);

            bool forward = true;
            for (float y = bounds.top(); y <= bounds.bottom(); y += stepOverMm) {
                float x1 = forward ? bounds.left() : bounds.right();
                float x2 = forward ? bounds.right() : bounds.left();
                out << QString("G1 X%1 Y%2 F%3\n")
                       .arg(x2, 0, 'f', 4).arg(y, 0, 'f', 4)
                       .arg(params.feedXY, 0, 'f', 1);
                Q_UNUSED(x1)
                forward = !forward;
            }

            out << QString("G0 Z%1\n").arg(params.safeZ, 0, 'f', 2);
        }
    }

    // Footer
    out << "\n";
    out << "M5 ; Spindle off\n";
    out << QString("G0 Z%1 ; Final retract\n").arg(params.safeZ, 0, 'f', 2);
    out << "G0 X0 Y0 ; Return to origin\n";
    out << "M2 ; Program end\n";

    return gcode;
}

QString generateMillGcodeFromMesh(const TriangleMesh &mesh, const MillParams &params) {
    if (!mesh.isValid()) return {};

    // For 2.5D milling from mesh: project top-down and use the silhouette
    // as the contour for pocket/contour operations
    QPainterPath silhouette;

    // Build 2D convex hull of mesh XY projection.
    // Using an unordered polygon here can self-intersect and produce invalid toolpaths.
    QVector<QPointF> points;
    for (const auto &v : mesh.vertices) {
        points.append(QPointF(v.x(), v.y()));
    }

    if (points.size() < 3) return {};

    std::sort(points.begin(), points.end(), [](const QPointF &a, const QPointF &b) {
        if (a.x() != b.x()) return a.x() < b.x();
        return a.y() < b.y();
    });
    points.erase(std::unique(points.begin(), points.end(), [](const QPointF &a, const QPointF &b) {
        return qFuzzyCompare(1.0 + a.x(), 1.0 + b.x()) && qFuzzyCompare(1.0 + a.y(), 1.0 + b.y());
    }), points.end());

    if (points.size() < 3) return {};

    auto cross = [](const QPointF &o, const QPointF &a, const QPointF &b) {
        return (a.x() - o.x()) * (b.y() - o.y()) - (a.y() - o.y()) * (b.x() - o.x());
    };

    QVector<QPointF> lower;
    for (const QPointF &p : points) {
        while (lower.size() >= 2 && cross(lower[lower.size() - 2], lower[lower.size() - 1], p) <= 0.0) {
            lower.removeLast();
        }
        lower.append(p);
    }

    QVector<QPointF> upper;
    for (int i = points.size() - 1; i >= 0; --i) {
        const QPointF p = points[i];
        while (upper.size() >= 2 && cross(upper[upper.size() - 2], upper[upper.size() - 1], p) <= 0.0) {
            upper.removeLast();
        }
        upper.append(p);
    }

    if (!lower.isEmpty()) lower.removeLast();
    if (!upper.isEmpty()) upper.removeLast();

    QPolygonF hull;
    for (const QPointF &p : lower) hull << p;
    for (const QPointF &p : upper) hull << p;

    if (hull.size() < 3) return {};

    silhouette.addPolygon(hull);
    silhouette.closeSubpath();

    // Compute Z range for depth
    float minZ = std::numeric_limits<float>::max();
    float maxZ = std::numeric_limits<float>::lowest();
    for (const auto &v : mesh.vertices) {
        minZ = qMin(minZ, v.z());
        maxZ = qMax(maxZ, v.z());
    }

    MillParams adjusted = params;
    if (qFuzzyIsNull(adjusted.stockTop)) adjusted.stockTop = maxZ;
    if (qFuzzyIsNull(adjusted.targetDepth)) adjusted.targetDepth = minZ;

    return generateMillGcode(silhouette, adjusted);
}

} // namespace laserapp

