// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "gear_accessories.h"
#include <cmath>
#include <algorithm>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

namespace geargen {

// ────────────────────────────────────────────────────────────
// Helpers
// ────────────────────────────────────────────────────────────
static void addCircle(QPainterPath &path, double cx, double cy, double r) {
    path.addEllipse(QPointF(cx, cy), r, r);
}

static void addCrosshair(QPainterPath &path, double cx, double cy, double size) {
    path.moveTo(cx - size, cy);
    path.lineTo(cx + size, cy);
    path.moveTo(cx, cy - size);
    path.lineTo(cx, cy + size);
}

static void addRoundedRectPath(QPainterPath &path, double x, double y, double w, double h, double r) {
    path.addRoundedRect(QRectF(x, y, w, h), r, r);
}

// ────────────────────────────────────────────────────────────
// Bearing Generator
// ────────────────────────────────────────────────────────────
BearingResult generateBearing(const BearingParams &params) {
    BearingResult res;
    const double ir = params.boreDiameter / 2.0;
    const double or_ = params.outerDiameter / 2.0;
    res.boreRadius = ir;
    res.outerRadius = or_;

    // Cut path: outer circle + inner bore
    addCircle(res.cutPath, 0, 0, or_);
    addCircle(res.cutPath, 0, 0, ir);

    switch (params.type) {
    case BearingType::Plain:
        // Simple bushing — just the two circles
        if (params.addCenterMark) {
            addCrosshair(res.engravePath, 0, 0, ir * 0.5);
        }
        break;

    case BearingType::Ball: {
        const int n = std::max(3, params.numBalls);
        const double midR = (ir + or_) / 2.0;
        double ballR = params.ballDiameter > 0.0
            ? params.ballDiameter / 2.0
            : (or_ - ir) * 0.3;

        // Engrave ball positions
        for (int i = 0; i < n; ++i) {
            const double a = 2.0 * M_PI * i / n;
            const double bx = midR * std::cos(a);
            const double by = midR * std::sin(a);
            addCircle(res.engravePath, bx, by, ballR);
        }
        // Engrave race circles
        addCircle(res.engravePath, 0, 0, midR - ballR);
        addCircle(res.engravePath, 0, 0, midR + ballR);
        if (params.addCenterMark) {
            addCrosshair(res.engravePath, 0, 0, ir * 0.5);
        }
        break;
    }
    case BearingType::Needle: {
        // Similar to ball but with elongated markers
        const int n = std::max(6, params.numBalls);
        const double midR = (ir + or_) / 2.0;
        const double needleLen = (or_ - ir) * 0.7;
        const double needleW = needleLen * 0.12;
        for (int i = 0; i < n; ++i) {
            const double a = 2.0 * M_PI * i / n;
            const double bx = midR * std::cos(a);
            const double by = midR * std::sin(a);
            // Small ellipse representing needle cross-section
            res.engravePath.addEllipse(QPointF(bx, by), needleW, needleW);
        }
        addCircle(res.engravePath, 0, 0, midR);
        if (params.addCenterMark) {
            addCrosshair(res.engravePath, 0, 0, ir * 0.5);
        }
        break;
    }
    case BearingType::Thrust: {
        // Flat washer with grooves
        const double grooveR1 = ir + (or_ - ir) * 0.25;
        const double grooveR2 = ir + (or_ - ir) * 0.75;
        addCircle(res.engravePath, 0, 0, grooveR1);
        addCircle(res.engravePath, 0, 0, grooveR2);
        if (params.addCenterMark) {
            addCrosshair(res.engravePath, 0, 0, ir * 0.5);
        }
        break;
    }
    }

    // Retainer slots (small notches on outer edge)
    if (params.addRetainerSlots && params.type != BearingType::Thrust) {
        for (int i = 0; i < 2; ++i) {
            const double a = M_PI * i;
            const double sx = or_ * std::cos(a);
            const double sy = or_ * std::sin(a);
            const double notchR = or_ * 0.04;
            addCircle(res.engravePath, sx, sy, notchR);
        }
    }

    return res;
}

// ────────────────────────────────────────────────────────────
// Shaft Generator
// ────────────────────────────────────────────────────────────
ShaftResult generateShaft(const ShaftParams &params) {
    ShaftResult res;
    const double r = params.diameter / 2.0;

    if (params.topView) {
        // Cross-section view
        switch (params.feature) {
        case ShaftFeature::None:
            addCircle(res.cutPath, 0, 0, r);
            break;

        case ShaftFeature::DFlat: {
            double flatD = params.dFlatDepth > 0 ? params.dFlatDepth : r * 0.15;
            double flatY = r - flatD;
            // D-shape: arc + line
            QPainterPath dshape;
            double startA = std::acos(std::clamp(flatY / r, -1.0, 1.0));
            const int steps = 64;
            bool first = true;
            for (int i = 0; i <= steps; ++i) {
                double a = startA + (2.0 * M_PI - 2.0 * startA) * i / steps;
                QPointF p(r * std::cos(a), -r * std::sin(a));
                if (first) { dshape.moveTo(p); first = false; }
                else dshape.lineTo(p);
            }
            dshape.closeSubpath();
            res.cutPath.addPath(dshape);
            break;
        }
        case ShaftFeature::Keyway: {
            addCircle(res.cutPath, 0, 0, r);
            // Engrave keyway slot
            double kw = params.keywayWidth;
            double kd = params.keywayDepth;
            res.engravePath.addRect(QRectF(-kw / 2.0, -r, kw, kd));
            break;
        }
        case ShaftFeature::Hex: {
            QPainterPath hex;
            for (int i = 0; i < 6; ++i) {
                double a = M_PI / 3.0 * i - M_PI / 6.0;
                QPointF p(r * std::cos(a), r * std::sin(a));
                if (i == 0) hex.moveTo(p);
                else hex.lineTo(p);
            }
            hex.closeSubpath();
            res.cutPath.addPath(hex);
            break;
        }
        case ShaftFeature::Spline: {
            // Splined shaft cross-section
            int n = std::max(4, params.splineCount);
            double minorR = r * 0.75;
            QPainterPath spline;
            const int segs = n * 4;
            for (int i = 0; i <= segs; ++i) {
                double a = 2.0 * M_PI * i / segs;
                double curR = (i % 4 < 2) ? r : minorR;
                QPointF p(curR * std::cos(a), curR * std::sin(a));
                if (i == 0) spline.moveTo(p);
                else spline.lineTo(p);
            }
            spline.closeSubpath();
            res.cutPath.addPath(spline);
            break;
        }
        }
        addCrosshair(res.engravePath, 0, 0, r * 0.3);
    } else {
        // Side view
        double len = params.length;
        double totalLen = len;
        double yStart = 0;

        if (params.addShoulders) {
            double sr = params.shoulderDiameter / 2.0;
            double sl = params.shoulderLength;
            // Left shoulder
            res.cutPath.addRect(QRectF(0, -sr, sl, sr * 2.0));
            // Main shaft
            res.cutPath.addRect(QRectF(sl, -r, len, r * 2.0));
            // Right shoulder
            res.cutPath.addRect(QRectF(sl + len, -sr, sl, sr * 2.0));
            totalLen = sl * 2 + len;
        } else {
            res.cutPath.addRect(QRectF(0, -r, len, r * 2.0));
        }

        // Center line (engrave)
        res.engravePath.moveTo(0, 0);
        res.engravePath.lineTo(totalLen, 0);

        // Keyway on side view
        if (params.feature == ShaftFeature::Keyway) {
            double kw = params.keywayWidth;
            double kd = params.keywayDepth;
            double kStart = params.addShoulders ? params.shoulderLength : 0;
            res.engravePath.addRect(QRectF(kStart, -r, len, kd));
        }
    }

    return res;
}

// ────────────────────────────────────────────────────────────
// Mounting Plate Generator
// ────────────────────────────────────────────────────────────
MountingResult generateMountingPlate(const MountingParams &params) {
    MountingResult res;

    const double hw = params.width / 2.0;
    const double hh = params.height / 2.0;
    const double cr = params.cornerRadius;

    // Outer shape
    switch (params.shape) {
    case MountingShape::Square:
        addRoundedRectPath(res.cutPath, -hw, -hh, params.width, params.height, cr);
        break;
    case MountingShape::Round:
        addCircle(res.cutPath, 0, 0, std::max(hw, hh));
        break;
    case MountingShape::LBracket: {
        QPainterPath L;
        double armW = params.width * 0.35;
        L.moveTo(-hw, -hh);
        L.lineTo(hw, -hh);
        L.lineTo(hw, -hh + armW);
        L.lineTo(-hw + armW, -hh + armW);
        L.lineTo(-hw + armW, hh);
        L.lineTo(-hw, hh);
        L.closeSubpath();
        res.cutPath.addPath(L);
        break;
    }
    case MountingShape::TBracket: {
        QPainterPath T;
        double armW = params.height * 0.4;
        double stemW = params.width * 0.35;
        T.moveTo(-hw, -hh);
        T.lineTo(hw, -hh);
        T.lineTo(hw, -hh + armW);
        T.lineTo(stemW / 2.0, -hh + armW);
        T.lineTo(stemW / 2.0, hh);
        T.lineTo(-stemW / 2.0, hh);
        T.lineTo(-stemW / 2.0, -hh + armW);
        T.lineTo(-hw, -hh + armW);
        T.closeSubpath();
        res.cutPath.addPath(T);
        break;
    }
    }

    // Center bore
    addCircle(res.cutPath, 0, 0, params.centerBore / 2.0);

    // Bolt holes
    const double pcdR = params.boltCircleDiameter / 2.0;
    const double boltR = params.boltHoleDiameter / 2.0;
    const int n = std::max(1, params.boltHoleCount);
    for (int i = 0; i < n; ++i) {
        const double a = 2.0 * M_PI * i / n - M_PI / 2.0;
        const double bx = pcdR * std::cos(a);
        const double by = pcdR * std::sin(a);
        if (params.addSlottedHoles) {
            // Slotted hole: stadium shape
            double sl = params.slotLength / 2.0;
            QPainterPath slot;
            slot.moveTo(bx - sl, by - boltR);
            slot.lineTo(bx + sl, by - boltR);
            slot.arcTo(QRectF(bx + sl - boltR, by - boltR, boltR * 2, boltR * 2), 90, -180);
            slot.lineTo(bx - sl, by + boltR);
            slot.arcTo(QRectF(bx - sl - boltR, by - boltR, boltR * 2, boltR * 2), 270, -180);
            slot.closeSubpath();
            res.cutPath.addPath(slot);
        } else {
            addCircle(res.cutPath, bx, by, boltR);
        }
    }

    // Engrave: PCD circle + center mark
    addCircle(res.engravePath, 0, 0, pcdR);
    if (params.addCenterMark) {
        addCrosshair(res.engravePath, 0, 0, params.centerBore / 2.0 * 0.6);
    }

    return res;
}

} // namespace geargen
