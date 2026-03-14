// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "geometry_helpers.h"
#include "cross2.h"
#include "main_helpers.h"
#include <cmath>

namespace geometry_helpers {
    bool intersectInfiniteLines(const QPointF &p, const QPointF &r, const QPointF &q, const QPointF &s, QPointF &out) {
        const double rxs = cross2(r, s);
        if (std::abs(rxs) < 1e-12) {
            return false;
        }
        const QPointF qp = q - p;
        const double t = cross2(qp, s) / rxs;
        out = p + r * t;
        return true;
    }

    QPolygonF rdpSimplify(const QPolygonF &in, double epsilon) {
        return main_helpers::rdpSimplify(in, epsilon);
    }

    QPointF mapImageLocalToSvgScene(const laserapp::SvgShape &shape, const QPointF &pLocal) {
        QPointF p = shape.transform.map(pLocal);
        p += shape.translate;
        return p;
    }

    QPointF polygonCentroid(const QPolygonF &polyClosed) {
        QPolygonF poly = polyClosed;
        return main_helpers::polygonCentroid(polyClosed);
    }

    bool pointInPolygon(const QPointF &pt, const QPolygonF &polyClosed) {
        QPolygonF poly = polyClosed;
        return main_helpers::pointInPolygon(pt, polyClosed);
    }

    QVector<QPolygonF> keepOuterPolygonsOnly(const QVector<QPolygonF> &polys) {
        return main_helpers::keepOuterPolygonsOnly(polys);
    }
}
