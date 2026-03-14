// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#ifndef MAIN_PARTS_OFFSET_HELPERS_H
#define MAIN_PARTS_OFFSET_HELPERS_H

#include <cstdint>
#include <QVector>
#include <QPolygonF>
#include <QPainterPath>

#include <clipper2/clipper.h>
#include "offset_closed_polygon.h"

namespace main_parts::offset_helpers {

using Clipper2Lib::Path64;
using Clipper2Lib::Paths64;

int64_t mmToInt(double mm, double scale = 1000.0);
double intToMm(int64_t v, double scale = 1000.0);

Clipper2Lib::JoinType joinTypeForCorner(CornerStyle cs);

Paths64 polygonsToPaths64(const QVector<QPolygonF> &polys, double kScale);
QVector<QPolygonF> paths64ToPolygonsMm(const Paths64 &paths, double kScale);

// Inflate (offset) then union the result. Returns the unioned paths (may be empty).
Clipper2Lib::Paths64 inflateAndUnion(const Clipper2Lib::Paths64 &input, double delta, Clipper2Lib::JoinType jt, double miterLimit, Clipper2Lib::FillRule fillRule);

// Simplify closed polygons (in mm) using RDP and return cleaned closed polygons.
QVector<QPolygonF> simplifyPolygons(const QVector<QPolygonF> &polys, double simplifyMm);

// Convert closed polygons (mm coords) to painter paths for preview.
QVector<QPainterPath> polygonsToPainterPaths(const QVector<QPolygonF> &polys);

// Compute the offset result (combined QPainterPath) for a set of closed polygons (mm coordinates).
// - `deltaMm` is signed offset distance in millimeters (positive = outward).
// - `cornerStyle` controls join type.
// - `miterLimit` passed to Clipper for miter joins.
// - `simplifyMm` is the rdp simplification tolerance in mm.
// - `fillRule` is used for unioning and resulting QPainterPath fill rule.
QPainterPath computeOffsetFromClosedPolygons(const QVector<QPolygonF> &closedPolys, double deltaMm, CornerStyle cornerStyle, double miterLimit, double simplifyMm, Qt::FillRule fillRule, double kScale = 1000.0);

// Given a list of closed polygons per-shape, determine whether each shape is a hole
// (true) or an outer contour (false) by counting containment relations between shapes.
// `perShapePolys` must be in the same order as the shapes being classified.
QVector<bool> computeIsHoleForPolygons(const QVector<QVector<QPolygonF>> &perShapePolys);

} // namespace main_parts::offset_helpers

#endif // MAIN_PARTS_OFFSET_HELPERS_H
