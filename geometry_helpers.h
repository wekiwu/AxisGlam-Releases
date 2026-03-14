// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

// Small geometry helpers extracted from main.cpp
#pragma once

#include <QPointF>
#include <QPolygonF>

#include "svg_structured.h"

namespace geometry_helpers {
	bool intersectInfiniteLines(const QPointF &p, const QPointF &r, const QPointF &q, const QPointF &s, QPointF &out);
	QPolygonF rdpSimplify(const QPolygonF &in, double epsilon);

	QPointF mapImageLocalToSvgScene(const laserapp::SvgShape &shape, const QPointF &pLocal);
	QPointF polygonCentroid(const QPolygonF &polyClosed);
	bool pointInPolygon(const QPointF &pt, const QPolygonF &polyClosed);
	QVector<QPolygonF> keepOuterPolygonsOnly(const QVector<QPolygonF> &polys);
}

// Backwards-compatible global inline wrappers (preserve existing API)
inline bool intersectInfiniteLines(const QPointF &p, const QPointF &r, const QPointF &q, const QPointF &s, QPointF &out) {
	return geometry_helpers::intersectInfiniteLines(p, r, q, s, out);
}

inline QPolygonF rdpSimplify(const QPolygonF &in, double epsilon) {
	return geometry_helpers::rdpSimplify(in, epsilon);
}

inline QPointF mapImageLocalToSvgScene(const laserapp::SvgShape &shape, const QPointF &pLocal) {
	return geometry_helpers::mapImageLocalToSvgScene(shape, pLocal);
}

inline QPointF polygonCentroid(const QPolygonF &polyClosed) {
	return geometry_helpers::polygonCentroid(polyClosed);
}

inline bool pointInPolygon(const QPointF &pt, const QPolygonF &polyClosed) {
	return geometry_helpers::pointInPolygon(pt, polyClosed);
}

inline QVector<QPolygonF> keepOuterPolygonsOnly(const QVector<QPolygonF> &polys) {
	return geometry_helpers::keepOuterPolygonsOnly(polys);
}
