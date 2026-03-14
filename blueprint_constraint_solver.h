// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include "blueprint_types.h"
#include "blueprint_expression.h"

namespace blueprint {

/**
 * @brief Lightweight geometric constraint solver for Blueprints.
 *
 * Uses iterative relaxation to satisfy constraints:
 *   - Geometric (Horizontal, Vertical, Fixed, Coincident, Parallel, etc.)
 *   - Dimensional (Distance, Angle, Radius, etc.)
 *
 * Not a full Newton-Raphson solver — optimized for interactive sketching
 * with small entity counts (< 200 entities typical of laser designs).
 */
class ConstraintSolver {
public:
    struct Result {
        int iterations = 0;
        int satisfied = 0;
        int total = 0;
        bool fullyConverged = false;
    };

    /// Solve all constraints on the blueprint (modifies entities in place).
    /// @param maxIter Maximum relaxation iterations (default 50).
    /// @param tolerance Position tolerance in mm (default 0.01).
    static Result solve(Blueprint &bp, int maxIter = 50, double tolerance = 0.01);

    /// Check if a single constraint is satisfied without modifying anything.
    static bool isSatisfied(const Constraint &c, const Blueprint &bp,
                            double tolerance = 0.01);

private:
    static double applyConstraint(const Constraint &c, Blueprint &bp);

    // Individual constraint handlers — return residual error
    static double solveHorizontal(const Constraint &c, Blueprint &bp);
    static double solveVertical(const Constraint &c, Blueprint &bp);
    static double solveFixed(const Constraint &c, Blueprint &bp);
    static double solveCoincident(const Constraint &c, Blueprint &bp);
    static double solveDistance(const Constraint &c, Blueprint &bp);
    static double solveAngle(const Constraint &c, Blueprint &bp);
    static double solveRadius(const Constraint &c, Blueprint &bp);
    static double solveParallel(const Constraint &c, Blueprint &bp);
    static double solvePerpendicular(const Constraint &c, Blueprint &bp);
    static double solveEqual(const Constraint &c, Blueprint &bp);
    static double solveSymmetric(const Constraint &c, Blueprint &bp);
    static double solveTangent(const Constraint &c, Blueprint &bp);

    // Helpers
    struct LinePts {
        SketchPoint *p1 = nullptr;
        SketchPoint *p2 = nullptr;
    };
    static LinePts getLinePoints(const QString &lineId, Blueprint &bp);
};

} // namespace blueprint
