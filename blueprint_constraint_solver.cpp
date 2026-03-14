// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "blueprint_constraint_solver.h"
#include <cmath>

namespace blueprint {

// ═══════════════════════════════════════════════════════════════
//  Main solver loop
// ═══════════════════════════════════════════════════════════════

ConstraintSolver::Result ConstraintSolver::solve(Blueprint &bp, int maxIter, double tolerance)
{
    Result result;
    result.total = bp.constraints.size();

    for (int iter = 0; iter < maxIter; ++iter) {
        result.iterations = iter + 1;
        double maxError = 0.0;

        for (auto &c : bp.constraints) {
            double err = applyConstraint(c, bp);
            c.isSatisfied = (err < tolerance);
            maxError = std::max(maxError, err);
        }

        if (maxError < tolerance) {
            result.fullyConverged = true;
            break;
        }
    }

    result.satisfied = 0;
    for (const auto &c : bp.constraints)
        if (c.isSatisfied) ++result.satisfied;

    return result;
}

bool ConstraintSolver::isSatisfied(const Constraint &c, const Blueprint &bp, double tolerance)
{
    // Non-modifying check: make a temp copy
    Blueprint temp = bp;
    double err = applyConstraint(c, temp);
    return err < tolerance;
}

// ═══════════════════════════════════════════════════════════════
//  Dispatch
// ═══════════════════════════════════════════════════════════════

double ConstraintSolver::applyConstraint(const Constraint &c, Blueprint &bp)
{
    switch (c.type) {
    case ConstraintType::Horizontal:     return solveHorizontal(c, bp);
    case ConstraintType::Vertical:       return solveVertical(c, bp);
    case ConstraintType::Fixed:          return solveFixed(c, bp);
    case ConstraintType::Coincident:     return solveCoincident(c, bp);
    case ConstraintType::Distance:       return solveDistance(c, bp);
    case ConstraintType::HorizontalDist: return solveDistance(c, bp);
    case ConstraintType::VerticalDist:   return solveDistance(c, bp);
    case ConstraintType::Angle:          return solveAngle(c, bp);
    case ConstraintType::Radius:         return solveRadius(c, bp);
    case ConstraintType::DiameterDim:    return solveRadius(c, bp);
    case ConstraintType::Parallel:       return solveParallel(c, bp);
    case ConstraintType::Perpendicular:  return solvePerpendicular(c, bp);
    case ConstraintType::Equal:          return solveEqual(c, bp);
    case ConstraintType::Symmetric:      return solveSymmetric(c, bp);
    case ConstraintType::Tangent:        return solveTangent(c, bp);
    case ConstraintType::Collinear:      return solveParallel(c, bp); // reuse
    case ConstraintType::Concentric:     return solveCoincident(c, bp); // centers
    }
    return 0.0;
}

// ═══════════════════════════════════════════════════════════════
//  Line point helper
// ═══════════════════════════════════════════════════════════════

ConstraintSolver::LinePts ConstraintSolver::getLinePoints(const QString &lineId, Blueprint &bp)
{
    LinePts lp;
    for (auto &e : bp.entities) {
        if (auto *ln = std::get_if<SketchLine>(&e)) {
            if (ln->id == lineId) {
                lp.p1 = bp.findPoint(ln->startPointId);
                lp.p2 = bp.findPoint(ln->endPointId);
                return lp;
            }
        }
    }
    return lp;
}

// ═══════════════════════════════════════════════════════════════
//  Individual constraint solvers
// ═══════════════════════════════════════════════════════════════

double ConstraintSolver::solveHorizontal(const Constraint &c, Blueprint &bp)
{
    auto lp = getLinePoints(c.entityA, bp);
    if (!lp.p1 || !lp.p2) return 0.0;

    double error = std::abs(lp.p2->y - lp.p1->y);
    // Move p2's y to match p1's y (split the difference)
    double midY = (lp.p1->y + lp.p2->y) / 2.0;
    lp.p1->y = midY;
    lp.p2->y = midY;
    return error;
}

double ConstraintSolver::solveVertical(const Constraint &c, Blueprint &bp)
{
    auto lp = getLinePoints(c.entityA, bp);
    if (!lp.p1 || !lp.p2) return 0.0;

    double error = std::abs(lp.p2->x - lp.p1->x);
    double midX = (lp.p1->x + lp.p2->x) / 2.0;
    lp.p1->x = midX;
    lp.p2->x = midX;
    return error;
}

double ConstraintSolver::solveFixed(const Constraint &c, Blueprint &bp)
{
    // Fixed: point stays at its current position (dimValue encodes x,y if set)
    // In practice this just returns 0 — the point is "pinned" by not being moved
    // by other constraints. Applied as a no-op to mark the point.
    Q_UNUSED(c);
    Q_UNUSED(bp);
    return 0.0;
}

double ConstraintSolver::solveCoincident(const Constraint &c, Blueprint &bp)
{
    auto *pA = bp.findPoint(c.entityA);
    auto *pB = bp.findPoint(c.entityB);
    if (!pA || !pB) return 0.0;

    double dx = pB->x - pA->x;
    double dy = pB->y - pA->y;
    double error = std::sqrt(dx * dx + dy * dy);

    // Move both points toward each other
    double midX = (pA->x + pB->x) / 2.0;
    double midY = (pA->y + pB->y) / 2.0;
    pA->x = midX; pA->y = midY;
    pB->x = midX; pB->y = midY;
    return error;
}

double ConstraintSolver::solveDistance(const Constraint &c, Blueprint &bp)
{
    auto *pA = bp.findPoint(c.entityA);
    auto *pB = bp.findPoint(c.entityB);
    if (!pA || !pB) return 0.0;

    double target = c.dimValue;
    if (target <= 0) return 0.0;

    double dx = pB->x - pA->x;
    double dy = pB->y - pA->y;
    double dist = std::sqrt(dx * dx + dy * dy);

    if (dist < 1e-9) {
        // Points are coincident — push apart along X
        pB->x += target / 2.0;
        pA->x -= target / 2.0;
        return target;
    }

    double error = std::abs(dist - target);

    if (c.type == ConstraintType::HorizontalDist) {
        double hDist = std::abs(pB->x - pA->x);
        double correction = (target - hDist) / 2.0;
        pA->x -= correction;
        pB->x += correction;
        return std::abs(hDist - target);
    }

    if (c.type == ConstraintType::VerticalDist) {
        double vDist = std::abs(pB->y - pA->y);
        double correction = (target - vDist) / 2.0;
        pA->y -= correction;
        pB->y += correction;
        return std::abs(vDist - target);
    }

    // General distance: scale along the line connecting them
    double scale = (target / dist - 1.0) / 2.0;
    pA->x -= dx * scale;
    pA->y -= dy * scale;
    pB->x += dx * scale;
    pB->y += dy * scale;

    return error;
}

double ConstraintSolver::solveAngle(const Constraint &c, Blueprint &bp)
{
    auto lpA = getLinePoints(c.entityA, bp);
    auto lpB = getLinePoints(c.entityB, bp);
    if (!lpA.p1 || !lpA.p2 || !lpB.p1 || !lpB.p2) return 0.0;

    double target = c.dimValue; // degrees
    double ax = lpA.p2->x - lpA.p1->x;
    double ay = lpA.p2->y - lpA.p1->y;
    double bx = lpB.p2->x - lpB.p1->x;
    double by = lpB.p2->y - lpB.p1->y;

    double angleA = std::atan2(ay, ax);
    double angleB = std::atan2(by, bx);
    double curAngle = (angleB - angleA) * 180.0 / M_PI;

    // Normalize to (-180, 180]
    while (curAngle > 180.0) curAngle -= 360.0;
    while (curAngle <= -180.0) curAngle += 360.0;

    double error = std::abs(curAngle - target);
    if (error < 0.01) return error;

    // Rotate line B's endpoint around B's start to achieve target angle
    double targetRad = (angleA + target * M_PI / 180.0);
    double len = std::sqrt(bx * bx + by * by);
    lpB.p2->x = lpB.p1->x + len * std::cos(targetRad);
    lpB.p2->y = lpB.p1->y + len * std::sin(targetRad);

    return error;
}

double ConstraintSolver::solveRadius(const Constraint &c, Blueprint &bp)
{
    double target = c.dimValue;
    if (c.type == ConstraintType::DiameterDim)
        target /= 2.0;
    if (target <= 0) return 0.0;

    for (auto &e : bp.entities) {
        if (auto *circ = std::get_if<SketchCircle>(&e)) {
            if (circ->id == c.entityA) {
                double error = std::abs(circ->radius - target);
                circ->radius = target;
                return error;
            }
        }
        if (auto *arc = std::get_if<SketchArc>(&e)) {
            if (arc->id == c.entityA) {
                double error = std::abs(arc->radius - target);
                arc->radius = target;
                return error;
            }
        }
    }
    return 0.0;
}

double ConstraintSolver::solveParallel(const Constraint &c, Blueprint &bp)
{
    auto lpA = getLinePoints(c.entityA, bp);
    auto lpB = getLinePoints(c.entityB, bp);
    if (!lpA.p1 || !lpA.p2 || !lpB.p1 || !lpB.p2) return 0.0;

    double ax = lpA.p2->x - lpA.p1->x;
    double ay = lpA.p2->y - lpA.p1->y;
    double lenA = std::sqrt(ax * ax + ay * ay);
    if (lenA < 1e-9) return 0.0;

    // Direction of line A
    double dirX = ax / lenA;
    double dirY = ay / lenA;

    // Project line B's vector onto A's direction
    double bx = lpB.p2->x - lpB.p1->x;
    double by = lpB.p2->y - lpB.p1->y;
    double lenB = std::sqrt(bx * bx + by * by);

    // Cross product = error (should be 0 for parallel)
    double cross = dirX * by - dirY * bx;
    double error = std::abs(cross);

    // Rotate B's end to make it parallel to A
    double sign = (dirX * bx + dirY * by) >= 0 ? 1.0 : -1.0;
    lpB.p2->x = lpB.p1->x + sign * dirX * lenB;
    lpB.p2->y = lpB.p1->y + sign * dirY * lenB;

    return error;
}

double ConstraintSolver::solvePerpendicular(const Constraint &c, Blueprint &bp)
{
    auto lpA = getLinePoints(c.entityA, bp);
    auto lpB = getLinePoints(c.entityB, bp);
    if (!lpA.p1 || !lpA.p2 || !lpB.p1 || !lpB.p2) return 0.0;

    double ax = lpA.p2->x - lpA.p1->x;
    double ay = lpA.p2->y - lpA.p1->y;
    double lenA = std::sqrt(ax * ax + ay * ay);
    if (lenA < 1e-9) return 0.0;

    // Perpendicular direction of A: rotate 90 degrees
    double perpX = -ay / lenA;
    double perpY = ax / lenA;

    double bx = lpB.p2->x - lpB.p1->x;
    double by = lpB.p2->y - lpB.p1->y;
    double lenB = std::sqrt(bx * bx + by * by);

    // Dot product = error (should be 0 for perpendicular)
    double dot = (ax * bx + ay * by) / (lenA);
    double error = std::abs(dot);

    // Rotate B to perpendicular
    double sign = (perpX * bx + perpY * by) >= 0 ? 1.0 : -1.0;
    lpB.p2->x = lpB.p1->x + sign * perpX * lenB;
    lpB.p2->y = lpB.p1->y + sign * perpY * lenB;

    return error;
}

double ConstraintSolver::solveEqual(const Constraint &c, Blueprint &bp)
{
    // Equal length of two lines
    auto lpA = getLinePoints(c.entityA, bp);
    auto lpB = getLinePoints(c.entityB, bp);
    if (!lpA.p1 || !lpA.p2 || !lpB.p1 || !lpB.p2) return 0.0;

    double ax = lpA.p2->x - lpA.p1->x;
    double ay = lpA.p2->y - lpA.p1->y;
    double lenA = std::sqrt(ax * ax + ay * ay);

    double bx = lpB.p2->x - lpB.p1->x;
    double by = lpB.p2->y - lpB.p1->y;
    double lenB = std::sqrt(bx * bx + by * by);

    double error = std::abs(lenA - lenB);
    if (error < 1e-9) return 0.0;

    // Average length
    double target = (lenA + lenB) / 2.0;

    // Scale line A
    if (lenA > 1e-9) {
        double scaleA = target / lenA;
        double cxA = (lpA.p1->x + lpA.p2->x) / 2.0;
        double cyA = (lpA.p1->y + lpA.p2->y) / 2.0;
        lpA.p1->x = cxA + (lpA.p1->x - cxA) * scaleA;
        lpA.p1->y = cyA + (lpA.p1->y - cyA) * scaleA;
        lpA.p2->x = cxA + (lpA.p2->x - cxA) * scaleA;
        lpA.p2->y = cyA + (lpA.p2->y - cyA) * scaleA;
    }

    // Scale line B
    if (lenB > 1e-9) {
        double scaleB = target / lenB;
        double cxB = (lpB.p1->x + lpB.p2->x) / 2.0;
        double cyB = (lpB.p1->y + lpB.p2->y) / 2.0;
        lpB.p1->x = cxB + (lpB.p1->x - cxB) * scaleB;
        lpB.p1->y = cyB + (lpB.p1->y - cyB) * scaleB;
        lpB.p2->x = cxB + (lpB.p2->x - cxB) * scaleB;
        lpB.p2->y = cyB + (lpB.p2->y - cyB) * scaleB;
    }

    return error;
}

double ConstraintSolver::solveSymmetric(const Constraint &c, Blueprint &bp)
{
    // Points A and B symmetric about a reference line or axis
    auto *pA = bp.findPoint(c.entityA);
    auto *pB = bp.findPoint(c.entityB);
    if (!pA || !pB) return 0.0;

    // Default: symmetric about Y axis (x = 0)
    // If entityB refers to another entity as the mirror line,
    // that would need extension. For now, mirror about center.
    double midX = (pA->x + pB->x) / 2.0;
    double midY = (pA->y + pB->y) / 2.0;

    // Compute error
    double errorX = std::abs(pA->x + pB->x);  // Should sum to 0 for Y-axis symmetry
    double errorY = std::abs(pA->y - pB->y);   // Should be equal

    // Enforce: pB.x = -pA.x, pB.y = pA.y (Y-axis symmetry)
    double halfX = std::abs(pA->x - pB->x) / 2.0;
    pA->x = -halfX;
    pB->x = halfX;
    double avgY = midY;
    pA->y = avgY;
    pB->y = avgY;

    return errorX + errorY;
}

double ConstraintSolver::solveTangent(const Constraint &c, Blueprint &bp)
{
    // Line tangent to circle: distance from center to line = radius
    auto lp = getLinePoints(c.entityA, bp);
    if (!lp.p1 || !lp.p2) return 0.0;

    // Find circle/arc referenced by entityB
    SketchCircle *circ = nullptr;
    for (auto &e : bp.entities) {
        if (auto *cc = std::get_if<SketchCircle>(&e)) {
            if (cc->id == c.entityB) { circ = cc; break; }
        }
    }
    if (!circ) return 0.0;

    auto *center = bp.findPoint(circ->centerPointId);
    if (!center) return 0.0;

    // Distance from point to line
    double lx = lp.p2->x - lp.p1->x;
    double ly = lp.p2->y - lp.p1->y;
    double lenSq = lx * lx + ly * ly;
    if (lenSq < 1e-18) return 0.0;

    double t = ((center->x - lp.p1->x) * lx + (center->y - lp.p1->y) * ly) / lenSq;
    double closestX = lp.p1->x + t * lx;
    double closestY = lp.p1->y + t * ly;

    double dx = center->x - closestX;
    double dy = center->y - closestY;
    double dist = std::sqrt(dx * dx + dy * dy);
    double error = std::abs(dist - circ->radius);

    if (error < 1e-9) return 0.0;

    // Move center so distance equals radius
    if (dist < 1e-9) {
        // Center is on the line — push perpendicular
        double perpX = -ly / std::sqrt(lenSq);
        double perpY = lx / std::sqrt(lenSq);
        center->x = closestX + perpX * circ->radius;
        center->y = closestY + perpY * circ->radius;
    } else {
        double scale = circ->radius / dist;
        center->x = closestX + dx * scale;
        center->y = closestY + dy * scale;
    }

    return error;
}

} // namespace blueprint
