// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

// living_hinge.cpp — Living hinge pattern generator implementations.

#include "living_hinge.h"

#include <cmath>
#include <QtMath>

namespace laserapp {

// ── Helpers ─────────────────────────────────────────────────────────────

static void addLine(QPainterPath &path, const QPointF &a, const QPointF &b)
{
    path.moveTo(a);
    path.lineTo(b);
}

// ── Straight pattern ────────────────────────────────────────────────────
//   Parallel horizontal slits, offset every other row by half a cell width.
//   |--- --- ---|
//   | --- --- --|
//   |--- --- ---|

static QPainterPath hingePatternStraight(const LivingHingeParams &p)
{
    QPainterPath path;
    int rows = static_cast<int>(std::ceil(p.height / p.cellHeight));
    double pitch = p.cutLength + p.cutGap;

    for (int r = 0; r < rows; ++r) {
        double y = p.originY + r * p.cellHeight + p.cellHeight * 0.5;
        if (y > p.originY + p.height) break;

        double xOffset = (r % 2 == 0) ? 0.0 : pitch * 0.5;

        for (double x = p.originX + xOffset; x < p.originX + p.width; x += pitch) {
            double x0 = x;
            double x1 = std::min(x + p.cutLength, p.originX + p.width);
            if (x1 - x0 < 0.1) continue;
            addLine(path, QPointF(x0, y), QPointF(x1, y));
        }
    }
    return path;
}

// ── Lattice pattern ─────────────────────────────────────────────────────
//   Diagonal slits at ±45° forming an X pattern per cell.

static QPainterPath hingePatternLattice(const LivingHingeParams &p)
{
    QPainterPath path;
    int cols = static_cast<int>(std::ceil(p.width / p.cellWidth));
    int rows = static_cast<int>(std::ceil(p.height / p.cellHeight));

    double inset = p.cutGap * 0.5;

    for (int r = 0; r < rows; ++r) {
        for (int c = 0; c < cols; ++c) {
            double x0 = p.originX + c * p.cellWidth;
            double y0 = p.originY + r * p.cellHeight;

            // Forward diagonal
            addLine(path,
                    QPointF(x0 + inset, y0 + inset),
                    QPointF(x0 + p.cellWidth - inset, y0 + p.cellHeight - inset));
            // Back diagonal
            addLine(path,
                    QPointF(x0 + p.cellWidth - inset, y0 + inset),
                    QPointF(x0 + inset, y0 + p.cellHeight - inset));
        }
    }
    return path;
}

// ── Wavy pattern ────────────────────────────────────────────────────────
//   Sinusoidal cuts running horizontally, offset per row.

static QPainterPath hingePatternWavy(const LivingHingeParams &p)
{
    QPainterPath path;
    int rows = static_cast<int>(std::ceil(p.height / p.cellHeight));
    int segments = 32; // points per wave cycle

    for (int r = 0; r < rows; ++r) {
        double baseY = p.originY + r * p.cellHeight + p.cellHeight * 0.5;
        if (baseY > p.originY + p.height) break;

        double phase = (r % 2 == 0) ? 0.0 : M_PI;
        double wavePitch = p.cellWidth;
        int totalPts = static_cast<int>(std::ceil(p.width / wavePitch)) * segments;

        QPointF first;
        for (int i = 0; i <= totalPts; ++i) {
            double x = p.originX + (i * p.width) / totalPts;
            if (x > p.originX + p.width) break;

            double t = (x - p.originX) / wavePitch;
            double y = baseY + p.waveAmplitude * std::sin(2.0 * M_PI * p.waveFrequency * t + phase);

            if (i == 0) {
                path.moveTo(x, y);
                first = QPointF(x, y);
            } else {
                path.lineTo(x, y);
            }
        }
    }
    return path;
}

// ── Honeycomb pattern ───────────────────────────────────────────────────
//   Hex cells (flat-top orientation).

static QPainterPath hingePatternHoneycomb(const LivingHingeParams &p)
{
    QPainterPath path;

    double hexW = p.cellWidth;
    double hexH = p.cellHeight;
    double halfW = hexW * 0.5;
    double quarterH = hexH * 0.25;

    int cols = static_cast<int>(std::ceil(p.width / hexW)) + 1;
    int rows = static_cast<int>(std::ceil(p.height / (hexH * 0.75))) + 1;

    for (int r = 0; r < rows; ++r) {
        for (int c = 0; c < cols; ++c) {
            double xOff = (r % 2 == 0) ? 0.0 : halfW;
            double cx = p.originX + c * hexW + xOff;
            double cy = p.originY + r * hexH * 0.75;

            // 6 vertices of flat-top hex
            QPointF v[6] = {
                {cx - halfW, cy - quarterH},
                {cx,         cy - hexH * 0.5},
                {cx + halfW, cy - quarterH},
                {cx + halfW, cy + quarterH},
                {cx,         cy + hexH * 0.5},
                {cx - halfW, cy + quarterH},
            };

            // Check each edge is within bounds
            for (int i = 0; i < 6; ++i) {
                QPointF a = v[i];
                QPointF b = v[(i + 1) % 6];
                if (a.x() >= p.originX && a.x() <= p.originX + p.width &&
                    b.x() >= p.originX && b.x() <= p.originX + p.width &&
                    a.y() >= p.originY && a.y() <= p.originY + p.height &&
                    b.y() >= p.originY && b.y() <= p.originY + p.height) {
                    addLine(path, a, b);
                }
            }
        }
    }
    return path;
}

// ── Diamond pattern ─────────────────────────────────────────────────────
//   Diamond-shaped openings per cell.

static QPainterPath hingePatternDiamond(const LivingHingeParams &p)
{
    QPainterPath path;
    int cols = static_cast<int>(std::ceil(p.width / p.cellWidth));
    int rows = static_cast<int>(std::ceil(p.height / p.cellHeight));

    double inset = p.cutGap;

    for (int r = 0; r < rows; ++r) {
        for (int c = 0; c < cols; ++c) {
            double cx = p.originX + (c + 0.5) * p.cellWidth;
            double cy = p.originY + (r + 0.5) * p.cellHeight;
            double hw = p.cellWidth * 0.5 - inset;
            double hh = p.cellHeight * 0.5 - inset;
            if (hw < 0.1 || hh < 0.1) continue;

            QPointF top(cx, cy - hh);
            QPointF right(cx + hw, cy);
            QPointF bottom(cx, cy + hh);
            QPointF left(cx - hw, cy);

            path.moveTo(top);
            path.lineTo(right);
            path.lineTo(bottom);
            path.lineTo(left);
            path.lineTo(top);
        }
    }
    return path;
}

// ── Cross pattern ───────────────────────────────────────────────────────
//   + shaped cuts per cell.

static QPainterPath hingePatternCross(const LivingHingeParams &p)
{
    QPainterPath path;
    int cols = static_cast<int>(std::ceil(p.width / p.cellWidth));
    int rows = static_cast<int>(std::ceil(p.height / p.cellHeight));

    double armLen = std::min(p.cellWidth, p.cellHeight) * 0.35;

    for (int r = 0; r < rows; ++r) {
        for (int c = 0; c < cols; ++c) {
            double cx = p.originX + (c + 0.5) * p.cellWidth;
            double cy = p.originY + (r + 0.5) * p.cellHeight;

            // Horizontal arm
            addLine(path, QPointF(cx - armLen, cy), QPointF(cx + armLen, cy));
            // Vertical arm
            addLine(path, QPointF(cx, cy - armLen), QPointF(cx, cy + armLen));
        }
    }
    return path;
}

// ── Public API ──────────────────────────────────────────────────────────

QPainterPath generateLivingHinge(const LivingHingeParams &params)
{
    switch (params.pattern) {
    case LivingHingePattern::Straight:  return hingePatternStraight(params);
    case LivingHingePattern::Lattice:   return hingePatternLattice(params);
    case LivingHingePattern::Wavy:      return hingePatternWavy(params);
    case LivingHingePattern::Honeycomb: return hingePatternHoneycomb(params);
    case LivingHingePattern::Diamond:   return hingePatternDiamond(params);
    case LivingHingePattern::Cross:     return hingePatternCross(params);
    }
    return hingePatternStraight(params);
}

QVector<HingeLine> generateLivingHingeLines(const LivingHingeParams &params)
{
    QPainterPath path = generateLivingHinge(params);
    QVector<HingeLine> lines;

    // Extract line segments from the path
    int count = path.elementCount();
    QPointF curPt;
    for (int i = 0; i < count; ++i) {
        QPainterPath::Element e = path.elementAt(i);
        switch (e.type) {
        case QPainterPath::MoveToElement:
            curPt = QPointF(e.x, e.y);
            break;
        case QPainterPath::LineToElement: {
            QPointF next(e.x, e.y);
            lines.push_back({curPt, next});
            curPt = next;
            break;
        }
        default:
            break;
        }
    }

    return lines;
}

} // namespace laserapp
