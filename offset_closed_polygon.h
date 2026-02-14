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
