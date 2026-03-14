// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#ifndef OFFSET_CLOSED_POLYGON_H
#define OFFSET_CLOSED_POLYGON_H

#include <QPolygonF>
#include <QPointF>

enum class CornerStyle {
    Miter,
    Bevel,
    Round,
};

QPolygonF offsetClosedPolygon(const QPolygonF &inPoly, double distance, CornerStyle cornerStyle);

#endif // OFFSET_CLOSED_POLYGON_H
