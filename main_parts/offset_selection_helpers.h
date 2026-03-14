// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#ifndef MAIN_PARTS_OFFSET_SELECTION_HELPERS_H
#define MAIN_PARTS_OFFSET_SELECTION_HELPERS_H

#include <QVector>
#include <QPolygonF>
#include <QPainterPath>
#include "offset_helpers.h"

namespace main_parts::offset_selection_helpers {

// Compute offset preview paths for a list of shapes represented by their closed polygons.
// - `perShapePolys` is a vector of closed polygons per shape (mm coordinates).
// - `deltasMm` is the signed offset distance in mm for each shape; must match length.
// - `cornerStyle`, `miterLimit`, `simplifyMm` control the offset/simplify behavior.
// - `fillRules` provides the Qt::FillRule used when unioning each shape's result.
// - `kScale` is the fixed scaling factor used by Clipper (e.g., 1000.0).
QVector<QPainterPath> computeOffsetPreviews(const QVector<QVector<QPolygonF>> &perShapePolys,
                                           const QVector<double> &deltasMm,
                                           CornerStyle cornerStyle,
                                           double miterLimit,
                                           double simplifyMm,
                                           const QVector<Qt::FillRule> &fillRules,
                                           double kScale = 1000.0);

} // namespace main_parts::offset_selection_helpers

#endif // MAIN_PARTS_OFFSET_SELECTION_HELPERS_H
