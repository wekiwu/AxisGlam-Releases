// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once
// Internal helpers shared across svg_view*.cpp split files.
// These functions are defined in svg_view_node_edit.cpp (with external linkage).

#include "svg_structured.h"
#include <QPainterPath>
#include <QPointF>
#include <QSet>
#include <QVector>
#include <cmath>

// ---- Grid constants ----
inline constexpr qreal kDefaultGridStep   = 1.0;
inline constexpr qreal kGridTargetMinorPx = 18.0;

// ---- Grid helper ----
inline qreal pickNiceGridStep(qreal baseStep, qreal desiredStep) {
    if (!(baseStep > 0.0))    baseStep = kDefaultGridStep;
    if (!(desiredStep > 0.0)) return baseStep;
    const qreal scale = desiredStep / baseStep;
    if (!std::isfinite(scale) || scale <= 0.0) return baseStep;
    const qreal pow10 = std::pow(10.0, std::floor(std::log10(scale)));
    const qreal candidates[] = {1.0, 2.0, 5.0, 10.0};
    qreal best = candidates[0] * pow10;
    qreal bestDist = std::abs(best - scale);
    for (const qreal c : candidates) {
        const qreal cand = c * pow10;
        const qreal dist = std::abs(cand - scale);
        if (dist < bestDist) { bestDist = dist; best = cand; }
    }
    return baseStep * best;
}

// ---- Shape <-> scene coordinate helpers ----
inline QPointF shapeLocalToScenePoint(const laserapp::SvgShape &shape,
                                      const QPointF &pLocal) {
    QPointF p = shape.transform.map(pLocal);
    p += shape.translate;
    return p;
}

inline bool shapeSceneToLocalPoint(const laserapp::SvgShape &shape,
                                   const QPointF &pScene,
                                   QPointF &outLocal) {
    bool ok = false;
    QTransform inv = shape.transform.inverted(&ok);
    if (!ok) return false;
    outLocal = inv.map(pScene - shape.translate);
    return true;
}

// ---- Path geometry helpers ----
inline QPointF lerpPoint(const QPointF &a, const QPointF &b, double t) {
    return a + (b - a) * t;
}

bool pointToSegmentDistance(const QPointF &p, const QPointF &a, const QPointF &b, double &outDist, double &outT);
void splitCubic(const QPointF &p0,
	const QPointF &p1,
	const QPointF &p2,
	const QPointF &p3,
	double t,
	QPointF &outLeftC1,
	QPointF &outLeftC2,
	QPointF &outMid,
	QPointF &outRightC1,
	QPointF &outRightC2);
bool pathPrevPointBeforeElement(const QVector<QPainterPath::Element> &elems, int elementIndex, QPointF &outPrev);
QPainterPath buildPathFromElements(const QVector<QPainterPath::Element> &elems);
bool applyFilletToElements(
	QVector<QPainterPath::Element> &elems,
	QSet<int> &smoothAnchors,
	int anchorEi,
	double radius,
	int &outNewSelectedHandle);

// Shape conversion utilities (defined in svg_view_fillet.cpp)
bool shapeSupportsNodeEdit(const laserapp::SvgShape &shape);
bool shapeConvertibleToPathForNodeEdit(const laserapp::SvgShape &shape);
bool convertShapeToPathForNodeEdit(laserapp::SvgShape &shape);

// Raster preview helpers (defined in svg_view_structured_raster.cpp)
class QImage;
class QPixmap;
QPixmap applyHueBandFilter(const QPixmap &pm, const laserapp::SvgShape &shape);
QImage applyRasterOverridesLivePreview(QImage img, const laserapp::SvgShape &shape);
