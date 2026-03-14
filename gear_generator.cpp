// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "gear_generator.h"
#include <cmath>
#include <QtMath>

// local helper: inverse involute for angle value
static double involuteInv(double x) {
    // involuteInv(ang) ~ tan(ang) - ang
    // this is used consistently with the main.cpp codebase
    return std::tan(x) - x;
}

static QPointF polarPoint(double r, double a) {
    return QPointF(r * std::cos(a), r * std::sin(a));
}

namespace geargen {

laserapp::SvgShape makeInternalGearRing(int teeth,
                                       double moduleMm,
                                       double pressureAngleDeg,
                                       double backlashMm,
                                       double clearanceMm,
                                       double rimMm) {
    laserapp::SvgShape out;
    out.type = laserapp::SvgShapeType::Path;
    out.style.fillNone = true;
    out.style.fill = Qt::transparent;
    out.style.strokeWidth = 0.2;
    out.style.fillRule = Qt::OddEvenFill;

    // parameter clamps similar to previous implementation
    teeth = std::clamp(teeth, 12, 800);
    moduleMm = std::max(0.01, moduleMm);
    backlashMm = std::clamp(backlashMm, -2.0 * moduleMm, 2.0 * moduleMm);
    clearanceMm = std::clamp(clearanceMm, 0.0, 5.0 * moduleMm);
    const double alpha = std::clamp(pressureAngleDeg, 5.0, 35.0) * (M_PI / 180.0);

    const double rp = 0.5 * moduleMm * double(teeth);
    const double rb = rp * std::cos(alpha);
    const double rt = std::max(0.1, rp - moduleMm); // tip (inward)
    const double rr = rp + (1.25 * moduleMm + clearanceMm); // root (outward)
    const double outerR = std::max(rr + rimMm, rr + 0.5 * moduleMm);

    // validate geometry
    if (rt + 1e-6 < rb) {
        return out; // invalid
    }

    const double invAtPitch = involuteInv(alpha);
    double thetaPitchHalf = (M_PI / double(2 * teeth)) - (backlashMm / (2.0 * std::max(rp, 1e-6)));
    thetaPitchHalf = std::max(0.001, thetaPitchHalf);

    auto thetaAtRadiusInternal = [&](double r) -> double {
        const double c = std::clamp(rb / std::max(r, 1e-9), 0.0, 1.0);
        const double ar = std::acos(c);
        const double invr = involuteInv(ar);
        return thetaPitchHalf - (invAtPitch - invr);
    };

    const double thetaTip = thetaAtRadiusInternal(rt);
    const double thetaRoot = thetaAtRadiusInternal(rr);
    const double halfPitch = M_PI / double(teeth);
    if (!std::isfinite(thetaTip) || !std::isfinite(thetaRoot)) return out;
    if (std::abs(thetaTip) >= halfPitch - 1e-4) return out;
    if (std::abs(thetaRoot) >= halfPitch - 1e-4) return out;

    const int flankSteps = 14;
    const int tipArcSteps = 6;
    QVector<QPointF> pts;
    pts.reserve(teeth * (2 * flankSteps + tipArcSteps + 4));

    const double step = 2.0 * M_PI / double(teeth);
    for (int ti = 0; ti < teeth; ++ti) {
        const double baseAng = step * double(ti);

        // Right flank (root -> tip)
        for (int i = 0; i <= flankSteps; ++i) {
            const double u = double(i) / double(flankSteps);
            const double r = rr + (rt - rr) * u;
            const double th = thetaAtRadiusInternal(r);
            pts.push_back(polarPoint(r, baseAng + th));
        }

        // Tip arc (right tip -> left tip) along tip circle
        for (int i = 1; i < tipArcSteps; ++i) {
            const double u = double(i) / double(tipArcSteps);
            const double ang = (baseAng + thetaTip) + ((baseAng - thetaTip) - (baseAng + thetaTip)) * u;
            pts.push_back(polarPoint(rt, ang));
        }

        // Left flank (tip -> root)
        for (int i = flankSteps; i >= 0; --i) {
            const double u = double(i) / double(flankSteps);
            const double r = rr + (rt - rr) * u;
            const double th = thetaAtRadiusInternal(r);
            pts.push_back(polarPoint(r, baseAng - th));
        }

        // Connect directly to the next tooth's root start without a circular root arc.
        if (rr > 1e-9) {
            const double a1 = (baseAng + step) + thetaRoot;
            pts.push_back(polarPoint(rr, a1));
        }
    }

    if (pts.isEmpty()) return out;

    // Ensure polygon is clean: remove consecutive duplicates and ensure no zero-length closing segment
    QVector<QPointF> cleanPts;
    cleanPts.reserve(pts.size());
    for (int i = 0; i < pts.size(); ++i) {
        if (i == 0 || (QLineF(pts[i], pts[i-1]).length() > 1e-8)) {
            cleanPts.push_back(pts[i]);
        }
    }
    // Ensure first and last not identical; if they are, drop last
    if (cleanPts.size() > 1) {
        if (QLineF(cleanPts.front(), cleanPts.back()).length() < 1e-8) {
            cleanPts.pop_back();
        }
    }

    // Reverse inner contour so winding is opposite to outer (helps some exporters)
    std::reverse(cleanPts.begin(), cleanPts.end());

    // Build path: outer circle then inner polygon as a second subpath
    QPainterPath path;
    path.setFillRule(Qt::OddEvenFill);
    if (outerR > 1e-9) {
        path.addEllipse(QPointF(0.0, 0.0), outerR, outerR);
    }

    if (!cleanPts.isEmpty()) {
        QPolygonF poly(cleanPts);
        // Ensure closed polygon for addPolygon
        if (poly.first() != poly.last()) poly << poly.first();
        path.addPolygon(poly);
    }

    out.path = path;
    return out;
}

} // namespace geargen
