// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "offset_closed_polygon.h"
#include "signed_area.h"
#include "cross2.h"
#include <cmath>
#include <algorithm>

static constexpr double kPi = 3.14159265358979323846;

static bool intersectInfiniteLines(const QPointF &p, const QPointF &r, const QPointF &q, const QPointF &s, QPointF &out) {
    const double rxs = cross2(r, s);
    if (std::abs(rxs) < 1e-12) {
        return false;
    }
    const QPointF qp = q - p;
    const double t = cross2(qp, s) / rxs;
    out = p + r * t;
    return true;
}

static double ccwAngleDelta(double a0, double a1) {
    double da = a1 - a0;
    if (da < 0) da += 2.0 * kPi;
    return da;
}

static double cwAngleDelta(double a0, double a1) {
    double da = a0 - a1;
    if (da < 0) da += 2.0 * kPi;
    return da;
}

QPolygonF offsetClosedPolygon(const QPolygonF &inPoly, double distance, CornerStyle cornerStyle) {
    QPolygonF poly = inPoly;
    if (poly.size() >= 2 && poly.first() == poly.last()) {
        poly.removeLast();
    }
    if (poly.size() < 3 || qFuzzyIsNull(distance)) {
        return poly;
    }

    const double a = signedArea(poly);
    const double orient = (a >= 0.0) ? 1.0 : -1.0; // +1 = CCW
    const double outwardSign = -orient; // multiplies the left normal to get outward.
    const bool outwardness = distance > 0.0;
    const double radius = std::abs(distance);

    QPolygonF out;
    out.reserve(poly.size());
    const int n = poly.size();

    for (int i = 0; i < n; ++i) {
        const QPointF pPrev = poly[(i - 1 + n) % n];
        const QPointF pCur = poly[i];
        const QPointF pNext = poly[(i + 1) % n];

        QPointF e0 = pCur - pPrev;
        QPointF e1 = pNext - pCur;
        const double l0 = std::hypot(e0.x(), e0.y());
        const double l1 = std::hypot(e1.x(), e1.y());
        if (l0 < 1e-9 || l1 < 1e-9) {
            out.push_back(pCur);
            continue;
        }
        e0 /= l0;
        e1 /= l1;

        QPointF n0(-e0.y(), e0.x());
        QPointF n1(-e1.y(), e1.x());
        n0 *= (outwardSign * distance);
        n1 *= (outwardSign * distance);

        const QPointF p0 = pCur + n0;
        const QPointF p1 = pCur + n1;

        const QPointF l0p = p0;
        const QPointF l0d = e0;
        const QPointF l1p = p1;
        const QPointF l1d = e1;

        QPointF isect;
        const bool hasIsect = intersectInfiniteLines(l0p, l0d, l1p, l1d, isect);
        if (!hasIsect) {
            const QPointF avg = (n0 + n1) * 0.5;
            isect = pCur + avg;
        }

        if (cornerStyle == CornerStyle::Miter) {
            out.push_back(isect);
            continue;
        }

        const double turn = cross2(e0, e1);
        const double convexSign = turn * orient;
        const bool convexForPolygon = convexSign > 0.0;
        const bool convexForOffset = outwardness ? convexForPolygon : !convexForPolygon;

        if (cornerStyle == CornerStyle::Bevel || !convexForOffset) {
            out.push_back(p0);
            out.push_back(p1);
            continue;
        }

        const double a0 = std::atan2(p0.y() - pCur.y(), p0.x() - pCur.x());
        const double a1 = std::atan2(p1.y() - pCur.y(), p1.x() - pCur.x());
        const double spanCCW = ccwAngleDelta(a0, a1);
        const double spanCW = cwAngleDelta(a0, a1);
        const bool useCCW = (spanCCW <= spanCW);
        const double span = useCCW ? spanCCW : spanCW;
        const double stepRad = kPi / 18.0;
        const int segs = std::max(2, int(std::ceil(span / stepRad)));
        for (int s = 0; s <= segs; ++s) {
            const double t = double(s) / double(segs);
            const double ang = useCCW ? (a0 + span * t) : (a0 - span * t);
            out.push_back(pCur + QPointF(std::cos(ang), std::sin(ang)) * radius);
        }
    }

    return out;
}
