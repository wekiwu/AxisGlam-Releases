// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include <QPainterPath>
#include <QPointF>
#include <QVector>

namespace laserapp {

/// Advanced 2D path geometry operations: fillet, chamfer, offset,
/// trim, extend, and tangent snapping utilities.
/// All operate on QPainterPath and return new paths (non-destructive).
namespace canvas_2d_ops {

// ═══════════════════════════════════════════════════════════════
//  Path Fillet — rounded corners
// ═══════════════════════════════════════════════════════════════

/// Insert circular arcs at each corner of a polygon/polyline.
/// @param path             Source path (must be composed of line segments).
/// @param radius           Fillet radius in scene units.
/// @param indices          Corners to fillet (empty = all corners).
/// @param outSkippedCorners If non-null, receives the count of corners that
///                         could not be filleted because the radius exceeded
///                         the shortest adjacent edge (clearance warning).
/// @return          New path with arcs replacing sharp corners.
QPainterPath filletPath(const QPainterPath &path, double radius,
                        const QVector<int> &indices = {},
                        int *outSkippedCorners = nullptr);

/// Fillet a single corner formed by two line segments (p0→corner→p1).
/// Returns false if the corner is too tight for the given radius.
bool filletCorner(const QPointF &p0, const QPointF &corner,
                  const QPointF &p1, double radius,
                  QPointF &arcStart, QPointF &arcEnd,
                  QPointF &arcCenter, double &startAngle,
                  double &sweepAngle);

// ═══════════════════════════════════════════════════════════════
//  Path Chamfer — beveled corners
// ═══════════════════════════════════════════════════════════════

/// Cut corners with straight line segments.
/// @param path      Source path (line segments).
/// @param distance  Chamfer distance from the corner along each edge.
/// @param indices   Corners to chamfer (empty = all corners).
/// @return          New path with beveled corners.
QPainterPath chamferPath(const QPainterPath &path, double distance,
                         const QVector<int> &indices = {});

// ═══════════════════════════════════════════════════════════════
//  Path Offset — inward/outward parallel curves
// ═══════════════════════════════════════════════════════════════

/// Offset a closed polygon by a signed distance.
/// Positive = outward (inflate), Negative = inward (deflate).
/// Uses Clipper2 for robust offset with miter join handling.
QVector<QPainterPath> offsetPath(const QPainterPath &path, double distance,
                                  int precision = 3);

// ═══════════════════════════════════════════════════════════════
//  Path Trim — cut at intersections
// ═══════════════════════════════════════════════════════════════

/// Find all intersection points between two paths.
QVector<QPointF> pathIntersections(const QPainterPath &a,
                                    const QPainterPath &b);

/// Trim path `a` at its intersections with path `b`.
/// Returns the segments of `a` split at crossing points.
QVector<QPainterPath> trimPath(const QPainterPath &pathToTrim,
                                const QPainterPath &boundary);

// ═══════════════════════════════════════════════════════════════
//  Path Extend — extend to boundary
// ═══════════════════════════════════════════════════════════════

/// Extend an open path from its endpoint(s) until it hits boundary.
/// @param extendStart  Whether to extend from the start point.
/// @param extendEnd    Whether to extend from the end point.
/// @return             Extended path, or original if no intersection.
QPainterPath extendPath(const QPainterPath &path,
                        const QPainterPath &boundary,
                        bool extendStart = false,
                        bool extendEnd = true);

// ═══════════════════════════════════════════════════════════════
//  Tangent Snapping
// ═══════════════════════════════════════════════════════════════

/// Compute tangent points from an external point to an ellipse/circle.
/// Returns 0, 1, or 2 tangent points.
QVector<QPointF> tangentPointsToCircle(const QPointF &center, double radius,
                                        const QPointF &external);

/// Compute the tangent direction of a path at parameter t ∈ [0,1].
QPointF pathTangentAt(const QPainterPath &path, double t);

/// Find the nearest point on a path to a given point, for perpendicular snap.
QPointF nearestPointOnPath(const QPainterPath &path, const QPointF &point,
                            double *outT = nullptr);

// ═══════════════════════════════════════════════════════════════
//  Constraint Visualization Helpers
// ═══════════════════════════════════════════════════════════════

/// Build a visual indicator path for a dimensional constraint.
/// Used by the canvas to draw constraint annotations.
struct ConstraintVisual {
    QPainterPath indicatorPath; ///< The visual (line + arrows)
    QPointF labelPosition;      ///< Where to draw the value text
    QString labelText;          ///< "42.5 mm" etc.
};

ConstraintVisual buildDistanceIndicator(const QPointF &a, const QPointF &b,
                                         double offset, const QString &unit);

ConstraintVisual buildAngleIndicator(const QPointF &vertex,
                                      const QPointF &armA,
                                      const QPointF &armB,
                                      double radius);

ConstraintVisual buildRadiusIndicator(const QPointF &center, double radius,
                                       double angle, const QString &unit);

} // namespace canvas_2d_ops
} // namespace laserapp
