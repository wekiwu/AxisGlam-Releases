// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#ifndef MAIN_PARTS_OFFSET_SELECTION_UTILS_H
#define MAIN_PARTS_OFFSET_SELECTION_UTILS_H

#include <QVector>
#include <QPolygonF>
#include <QPainterPath>
#include <functional>
#include "offset_helpers.h"
#include "svg_structured.h"

namespace main_parts::offset_selection_utils {

struct SelectionOffsetInputs {
    QVector<QVector<QPolygonF>> perShapePolys; // closed polygons per shape (mm coords)
    QVector<int> selectedOrder; // original shape indices
    QVector<double> deltasMm; // signed delta in mm per shape
    QVector<Qt::FillRule> fillRules; // per-shape fill rule
};

SelectionOffsetInputs buildSelectionOffsetInputs(const laserapp::SvgDocument &doc,
                                                const QVector<int> &selected,
                                                bool outerOnlyEnabled,
                                                bool autoIO,
                                                double d_mm,
                                                double kerfMm,
                                                double kScale,
                                                const std::function<QPainterPath(const laserapp::SvgShape &)> &shapeToScenePathFn);

} // namespace main_parts::offset_selection_utils

#endif // MAIN_PARTS_OFFSET_SELECTION_UTILS_H
