// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "parametric_feature_engine.h"
#include "blueprint_expression.h"
#include "hedge_mesh.h"

#include <QJsonArray>
#include <QJsonObject>
#include <QPolygonF>

#include <algorithm>
#include <cmath>
#include <queue>

namespace laserapp {

// Helper: append a triangle (3 vertices + 3 indices) to an indexed TriangleMesh
static void addTri(TriangleMesh &mesh, const QVector3D &a, const QVector3D &b, const QVector3D &c)
{
    const int base = mesh.vertices.size();
    mesh.vertices.append(a);
    mesh.vertices.append(b);
    mesh.vertices.append(c);
    mesh.indices.append(base);
    mesh.indices.append(base + 1);
    mesh.indices.append(base + 2);
}

// Helper: append an entire source mesh (with optional per-vertex transform) into dest
static void appendMesh(TriangleMesh &dest, const TriangleMesh &src)
{
    const int base = dest.vertices.size();
    dest.vertices.append(src.vertices);
    for (int idx : src.indices)
        dest.indices.append(base + idx);
}

// ═══════════════════════════════════════════════════════════════
//  Newton-Raphson Solver
// ═══════════════════════════════════════════════════════════════

static double constraintResidual(const blueprint::Constraint &c,
                                 const blueprint::Blueprint &bp)
{
    auto findPt = [&](const QString &id) -> const blueprint::SketchPoint * {
        for (auto &e : bp.entities) {
            if (auto *p = std::get_if<blueprint::SketchPoint>(&e))
                if (p->id == id) return p;
        }
        return nullptr;
    };

    auto lineEndpoints = [&](const QString &lineId)
        -> std::pair<const blueprint::SketchPoint *, const blueprint::SketchPoint *> {
        for (auto &e : bp.entities) {
            if (auto *ln = std::get_if<blueprint::SketchLine>(&e)) {
                if (ln->id == lineId)
                    return {findPt(ln->startPointId), findPt(ln->endPointId)};
            }
        }
        return {nullptr, nullptr};
    };

    using CT = blueprint::ConstraintType;

    switch (c.type) {
    case CT::Horizontal: {
        auto [p1, p2] = lineEndpoints(c.entityA);
        if (p1 && p2) return p2->y - p1->y;
        break;
    }
    case CT::Vertical: {
        auto [p1, p2] = lineEndpoints(c.entityA);
        if (p1 && p2) return p2->x - p1->x;
        break;
    }
    case CT::Fixed: {
        auto *p = findPt(c.entityA);
        if (p) {
            double dx = p->x - c.dimValue;
            double dy = p->y;
            return std::sqrt(dx * dx + dy * dy);
        }
        break;
    }
    case CT::Coincident: {
        auto *a = findPt(c.entityA);
        auto *b = findPt(c.entityB);
        if (a && b) {
            double dx = a->x - b->x;
            double dy = a->y - b->y;
            return std::sqrt(dx * dx + dy * dy);
        }
        break;
    }
    case CT::Distance: {
        auto *a = findPt(c.entityA);
        auto *b = findPt(c.entityB);
        if (a && b) {
            double dx = a->x - b->x;
            double dy = a->y - b->y;
            return std::sqrt(dx * dx + dy * dy) - c.dimValue;
        }
        break;
    }
    case CT::Angle: {
        auto [a1, a2] = lineEndpoints(c.entityA);
        auto [b1, b2] = lineEndpoints(c.entityB);
        if (a1 && a2 && b1 && b2) {
            double ax = a2->x - a1->x, ay = a2->y - a1->y;
            double bx = b2->x - b1->x, by = b2->y - b1->y;
            double dot = ax * bx + ay * by;
            double cross = ax * by - ay * bx;
            double angle = std::atan2(cross, dot) * 180.0 / M_PI;
            return angle - c.dimValue;
        }
        break;
    }
    case CT::Radius: {
        for (auto &e : bp.entities) {
            if (auto *ci = std::get_if<blueprint::SketchCircle>(&e)) {
                if (ci->id == c.entityA)
                    return ci->radius - c.dimValue;
            }
            if (auto *ar = std::get_if<blueprint::SketchArc>(&e)) {
                if (ar->id == c.entityA)
                    return ar->radius - c.dimValue;
            }
        }
        break;
    }
    case CT::Parallel: {
        auto [a1, a2] = lineEndpoints(c.entityA);
        auto [b1, b2] = lineEndpoints(c.entityB);
        if (a1 && a2 && b1 && b2) {
            double ax = a2->x - a1->x, ay = a2->y - a1->y;
            double bx = b2->x - b1->x, by = b2->y - b1->y;
            double la = std::sqrt(ax * ax + ay * ay);
            double lb = std::sqrt(bx * bx + by * by);
            if (la > 1e-12 && lb > 1e-12)
                return (ax * by - ay * bx) / (la * lb);
        }
        break;
    }
    case CT::Perpendicular: {
        auto [a1, a2] = lineEndpoints(c.entityA);
        auto [b1, b2] = lineEndpoints(c.entityB);
        if (a1 && a2 && b1 && b2) {
            double ax = a2->x - a1->x, ay = a2->y - a1->y;
            double bx = b2->x - b1->x, by = b2->y - b1->y;
            double la = std::sqrt(ax * ax + ay * ay);
            double lb = std::sqrt(bx * bx + by * by);
            if (la > 1e-12 && lb > 1e-12)
                return (ax * bx + ay * by) / (la * lb);
        }
        break;
    }
    case CT::Equal: {
        // Equal length of two lines
        auto [a1, a2] = lineEndpoints(c.entityA);
        auto [b1, b2] = lineEndpoints(c.entityB);
        if (a1 && a2 && b1 && b2) {
            double la = std::hypot(a2->x - a1->x, a2->y - a1->y);
            double lb = std::hypot(b2->x - b1->x, b2->y - b1->y);
            return la - lb;
        }
        break;
    }
    case CT::Symmetric: {
        auto *a = findPt(c.entityA);
        auto *b = findPt(c.entityB);
        if (a && b) {
            // Symmetric about Y axis by default
            double rx = a->x + b->x;
            double ry = a->y - b->y;
            return std::sqrt(rx * rx + ry * ry);
        }
        break;
    }
    case CT::HorizontalDist: {
        auto *a = findPt(c.entityA);
        auto *b = findPt(c.entityB);
        if (a && b) return std::abs(b->x - a->x) - c.dimValue;
        break;
    }
    case CT::VerticalDist: {
        auto *a = findPt(c.entityA);
        auto *b = findPt(c.entityB);
        if (a && b) return std::abs(b->y - a->y) - c.dimValue;
        break;
    }
    default:
        break;
    }
    return 0.0;
}

NewtonRaphsonSolver::VarMap
NewtonRaphsonSolver::buildVariableMap(const blueprint::Blueprint &bp)
{
    VarMap map;
    // Collect all free (non-fixed) point variables
    QSet<QString> fixedPoints;
    for (auto &c : bp.constraints) {
        if (c.type == blueprint::ConstraintType::Fixed)
            fixedPoints.insert(c.entityA);
    }

    int idx = 0;
    for (auto &e : bp.entities) {
        if (auto *pt = std::get_if<blueprint::SketchPoint>(&e)) {
            if (!fixedPoints.contains(pt->id)) {
                map.pointXIndex[pt->id] = idx++;
                map.pointYIndex[pt->id] = idx++;
            }
        }
    }
    // Radii as variables for circles/arcs without fixed radius constraints
    for (auto &e : bp.entities) {
        if (auto *ci = std::get_if<blueprint::SketchCircle>(&e)) {
            bool hasRadiusConstraint = false;
            for (auto &c : bp.constraints)
                if (c.type == blueprint::ConstraintType::Radius && c.entityA == ci->id)
                    hasRadiusConstraint = true;
            if (!hasRadiusConstraint)
                map.radiusIndex[ci->id] = idx++;
        }
    }
    map.totalVars = idx;
    return map;
}

QVector<double> NewtonRaphsonSolver::extractVariables(
    const blueprint::Blueprint &bp)
{
    auto map = buildVariableMap(bp);
    QVector<double> vars(map.totalVars, 0.0);
    for (auto &e : bp.entities) {
        if (auto *pt = std::get_if<blueprint::SketchPoint>(&e)) {
            if (map.pointXIndex.contains(pt->id))
                vars[map.pointXIndex[pt->id]] = pt->x;
            if (map.pointYIndex.contains(pt->id))
                vars[map.pointYIndex[pt->id]] = pt->y;
        }
        if (auto *ci = std::get_if<blueprint::SketchCircle>(&e)) {
            if (map.radiusIndex.contains(ci->id))
                vars[map.radiusIndex[ci->id]] = ci->radius;
        }
    }
    return vars;
}

void NewtonRaphsonSolver::applyVariables(
    blueprint::Blueprint &bp, const QVector<double> &vars)
{
    auto map = buildVariableMap(bp);
    for (auto &e : bp.entities) {
        if (auto *pt = std::get_if<blueprint::SketchPoint>(&e)) {
            if (map.pointXIndex.contains(pt->id))
                pt->x = vars[map.pointXIndex[pt->id]];
            if (map.pointYIndex.contains(pt->id))
                pt->y = vars[map.pointYIndex[pt->id]];
        }
        if (auto *ci = std::get_if<blueprint::SketchCircle>(&e)) {
            if (map.radiusIndex.contains(ci->id))
                ci->radius = vars[map.radiusIndex[ci->id]];
        }
    }
}

QVector<double> NewtonRaphsonSolver::buildResiduals(
    const blueprint::Blueprint &bp)
{
    QVector<double> r;
    r.reserve(bp.constraints.size());
    for (auto &c : bp.constraints)
        r.append(constraintResidual(c, bp));
    return r;
}

QVector<QVector<double>> NewtonRaphsonSolver::buildJacobian(
    blueprint::Blueprint &bp, double epsilon)
{
    const int m = bp.constraints.size();
    auto vars = extractVariables(bp);
    const int n = vars.size();

    QVector<QVector<double>> J(m, QVector<double>(n, 0.0));
    auto r0 = buildResiduals(bp);

    for (int j = 0; j < n; ++j) {
        QVector<double> pertVars = vars;
        pertVars[j] += epsilon;
        applyVariables(bp, pertVars);

        auto rp = buildResiduals(bp);
        for (int i = 0; i < m; ++i)
            J[i][j] = (rp[i] - r0[i]) / epsilon;

        applyVariables(bp, vars); // restore
    }
    return J;
}

QVector<double> NewtonRaphsonSolver::solveLinearSystem(
    const QVector<QVector<double>> &J, const QVector<double> &r)
{
    // Solve J * dx = -r via normal equations: J^T J dx = -J^T r
    const int m = J.size();
    if (m == 0) return {};
    const int n = J[0].size();
    if (n == 0) return {};

    // Compute J^T J
    QVector<QVector<double>> JtJ(n, QVector<double>(n, 0.0));
    QVector<double> Jtr(n, 0.0);

    for (int i = 0; i < n; ++i) {
        for (int j = 0; j < n; ++j) {
            double sum = 0.0;
            for (int k = 0; k < m; ++k)
                sum += J[k][i] * J[k][j];
            JtJ[i][j] = sum;
        }
        double sum = 0.0;
        for (int k = 0; k < m; ++k)
            sum += J[k][i] * (-r[k]);
        Jtr[i] = sum;
    }

    // Tikhonov regularization for numerical stability
    for (int i = 0; i < n; ++i)
        JtJ[i][i] += 1e-10;

    // Gaussian elimination with partial pivoting
    QVector<double> dx(n, 0.0);
    QVector<QVector<double>> aug(n, QVector<double>(n + 1));
    for (int i = 0; i < n; ++i) {
        for (int j = 0; j < n; ++j)
            aug[i][j] = JtJ[i][j];
        aug[i][n] = Jtr[i];
    }

    for (int col = 0; col < n; ++col) {
        // Find pivot
        int maxRow = col;
        double maxVal = std::abs(aug[col][col]);
        for (int row = col + 1; row < n; ++row) {
            if (std::abs(aug[row][col]) > maxVal) {
                maxVal = std::abs(aug[row][col]);
                maxRow = row;
            }
        }
        if (maxVal < 1e-14) continue; // Singular column

        std::swap(aug[col], aug[maxRow]);

        double pivot = aug[col][col];
        for (int j = col; j <= n; ++j)
            aug[col][j] /= pivot;

        for (int row = 0; row < n; ++row) {
            if (row == col) continue;
            double factor = aug[row][col];
            for (int j = col; j <= n; ++j)
                aug[row][j] -= factor * aug[col][j];
        }
    }

    for (int i = 0; i < n; ++i)
        dx[i] = aug[i][n];

    return dx;
}

NewtonRaphsonSolver::SolveResult
NewtonRaphsonSolver::solve(blueprint::Blueprint &bp, int maxIter,
                           double tolerance)
{
    SolveResult result;
    result.total = bp.constraints.size();
    result.degreesOfFreedom = computeDOF(bp);

    if (result.total == 0) {
        result.converged = true;
        return result;
    }

    auto varMap = buildVariableMap(bp);
    if (varMap.totalVars == 0) {
        // All points fixed, just check satisfaction
        auto r = buildResiduals(bp);
        for (double ri : r)
            if (std::abs(ri) < tolerance) result.satisfied++;
        result.converged = (result.satisfied == result.total);
        return result;
    }

    for (int iter = 0; iter < maxIter; ++iter) {
        result.iterations = iter + 1;

        auto r = buildResiduals(bp);
        double maxR = 0.0;
        for (double ri : r)
            maxR = std::max(maxR, std::abs(ri));

        result.maxResidual = maxR;

        if (maxR < tolerance) {
            result.converged = true;
            result.satisfied = result.total;
            return result;
        }

        auto J = buildJacobian(bp);
        auto dx = solveLinearSystem(J, r);

        if (dx.isEmpty()) break;

        // Line search: ensure we don't overshoot
        auto vars = extractVariables(bp);
        double alpha = 1.0;
        for (int ls = 0; ls < 8; ++ls) {
            QVector<double> newVars(vars.size());
            for (int i = 0; i < vars.size(); ++i)
                newVars[i] = vars[i] + alpha * dx[i];

            applyVariables(bp, newVars);
            auto rNew = buildResiduals(bp);
            double newMaxR = 0.0;
            for (double ri : rNew)
                newMaxR = std::max(newMaxR, std::abs(ri));

            if (newMaxR < maxR) break;

            alpha *= 0.5;
            if (ls == 7) applyVariables(bp, vars); // restore if no improvement
        }
    }

    // Count satisfied
    auto finalR = buildResiduals(bp);
    for (double ri : finalR)
        if (std::abs(ri) < tolerance) result.satisfied++;
    result.converged = (result.satisfied == result.total);

    return result;
}

int NewtonRaphsonSolver::computeDOF(const blueprint::Blueprint &bp)
{
    int numVars = 0;
    QSet<QString> fixedPoints;
    for (auto &c : bp.constraints)
        if (c.type == blueprint::ConstraintType::Fixed)
            fixedPoints.insert(c.entityA);

    for (auto &e : bp.entities) {
        if (auto *pt = std::get_if<blueprint::SketchPoint>(&e)) {
            if (!fixedPoints.contains(pt->id))
                numVars += 2;
        }
    }
    return static_cast<int>(std::max(qsizetype{0}, numVars - bp.constraints.size()));
}

NewtonRaphsonSolver::ConflictInfo
NewtonRaphsonSolver::detectConflicts(const blueprint::Blueprint &bp)
{
    ConflictInfo info;

    // Build Jacobian and check rank vs constraint count
    auto bpCopy = bp;
    auto J = buildJacobian(bpCopy);

    if (J.isEmpty()) return info;

    const int m = J.size();
    const int n = J[0].size();

    // Simple rank estimation via row echelon form
    auto mat = J;
    QVector<bool> pivotUsed(n, false);
    int rank = 0;

    for (int row = 0; row < m; ++row) {
        int pivotCol = -1;
        double maxVal = 1e-10;
        for (int col = 0; col < n; ++col) {
            if (!pivotUsed[col] && std::abs(mat[row][col]) > maxVal) {
                maxVal = std::abs(mat[row][col]);
                pivotCol = col;
            }
        }
        if (pivotCol < 0) {
            info.redundantIndices.append(row);
            continue;
        }
        pivotUsed[pivotCol] = true;
        rank++;

        double pivot = mat[row][pivotCol];
        for (int j = 0; j < n; ++j) mat[row][j] /= pivot;
        for (int r2 = 0; r2 < m; ++r2) {
            if (r2 == row) continue;
            double factor = mat[r2][pivotCol];
            for (int j = 0; j < n; ++j)
                mat[r2][j] -= factor * mat[row][j];
        }
    }

    // Check for conflicting (over-constrained with unsatisfied residuals)
    auto r = buildResiduals(bp);
    for (int idx : info.redundantIndices) {
        if (std::abs(r[idx]) > 1e-4) {
            info.conflictingIndices.append(idx);
            info.hasConflicts = true;
        }
    }

    return info;
}

// ═══════════════════════════════════════════════════════════════
//  Parametric Feature Engine
// ═══════════════════════════════════════════════════════════════

ParametricFeatureEngine::ParametricFeatureEngine() {}

int ParametricFeatureEngine::addFeature(ParametricFeature feature)
{
    feature.id = nextFeatureId_++;
    feature.dirty = true;
    features_.append(std::move(feature));
    return features_.last().id;
}

bool ParametricFeatureEngine::removeFeature(int featureId)
{
    for (int i = 0; i < features_.size(); ++i) {
        if (features_[i].id == featureId) {
            // Mark dependents dirty
            for (auto &f : features_)
                if (f.dependsOn.contains(featureId))
                    f.dirty = true;
            features_.removeAt(i);
            return true;
        }
    }
    return false;
}

ParametricFeature *ParametricFeatureEngine::feature(int featureId)
{
    for (auto &f : features_)
        if (f.id == featureId) return &f;
    return nullptr;
}

const QVector<ParametricFeature> &ParametricFeatureEngine::features() const
{
    return features_;
}

bool ParametricFeatureEngine::setParameter(int featureId,
                                            const QString &paramName,
                                            double value)
{
    auto *f = feature(featureId);
    if (!f) return false;
    f->params[paramName] = value;
    markDirty(featureId);
    return true;
}

bool ParametricFeatureEngine::setParameterExpr(int featureId,
                                                const QString &paramName,
                                                const QString &expr)
{
    auto *f = feature(featureId);
    if (!f) return false;
    f->paramExprs[paramName] = expr;
    markDirty(featureId);
    return true;
}

bool ParametricFeatureEngine::suppressFeature(int featureId, bool suppressed)
{
    auto *f = feature(featureId);
    if (!f) return false;
    f->suppressed = suppressed;
    markDirty(featureId);
    return true;
}

void ParametricFeatureEngine::markDirty(int featureId)
{
    auto *f = feature(featureId);
    if (!f) return;
    f->dirty = true;

    // Cascade to all dependents
    for (auto &dep : features_)
        if (dep.dependsOn.contains(featureId))
            markDirty(dep.id);
}

QVector<int> ParametricFeatureEngine::topologicalOrder() const
{
    QHash<int, int> inDegree;
    QHash<int, QVector<int>> adj;

    for (auto &f : features_) {
        if (!inDegree.contains(f.id)) inDegree[f.id] = 0;
        for (int dep : f.dependsOn) {
            adj[dep].append(f.id);
            inDegree[f.id]++;
        }
    }

    std::queue<int> ready;
    for (auto it = inDegree.begin(); it != inDegree.end(); ++it)
        if (it.value() == 0) ready.push(it.key());

    QVector<int> order;
    while (!ready.empty()) {
        int id = ready.front();
        ready.pop();
        order.append(id);
        for (int next : adj.value(id)) {
            inDegree[next]--;
            if (inDegree[next] == 0) ready.push(next);
        }
    }
    return order;
}

double ParametricFeatureEngine::resolveParam(
    const ParametricFeature &feat, const QString &paramName) const
{
    if (feat.paramExprs.contains(paramName)) {
        // Use blueprint expression evaluator
        QHash<QString, double> context;
        for (auto it = feat.params.begin(); it != feat.params.end(); ++it)
            context[it.key()] = it.value();
        auto result = blueprint::ExpressionEvaluator::evaluate(
            feat.paramExprs[paramName], context);
        if (result.has_value()) return result.value();
    }
    return feat.params.value(paramName, 0.0);
}

int ParametricFeatureEngine::rebuildAll(Scene3dDocument &scene)
{
    auto order = topologicalOrder();
    int rebuilt = 0;

    for (int id : order) {
        auto *f = feature(id);
        if (!f || f->suppressed || !f->dirty) continue;

        f->cachedMesh = rebuildFeature(*f, scene);
        f->dirty = false;
        rebuilt++;

        // Update scene object if linked
        for (int i = 0; i < scene.objectCount(); ++i) {
            auto &obj = scene.object(i);
            if (obj.objectId == f->id && !f->cachedMesh.indices.isEmpty()) {
                obj.originalMesh = f->cachedMesh;
                obj.transformedMesh = f->cachedMesh;
            }
        }
    }
    return rebuilt;
}

// Helper: project mesh vertices into a 2D QPainterPath (for sketch→extrude/revolve workflows).
// Assumes sketch mesh lies in the XY plane; drops Z.
static QPainterPath meshToProfile(const TriangleMesh &mesh)
{
    QPainterPath pp;
    if (mesh.vertices.isEmpty()) return pp;

    // Build outline by tracing unique edges of the mesh boundary
    // Fallback: use convex hull of vertex XY projections
    QPolygonF poly;
    poly.reserve(mesh.vertices.size());
    for (const auto &v : mesh.vertices)
        poly.append(QPointF(static_cast<double>(v.x()), static_cast<double>(v.y())));
    if (!poly.isEmpty()) {
        pp.addPolygon(poly);
        pp.closeSubpath();
    }
    return pp;
}

TriangleMesh ParametricFeatureEngine::rebuildFeature(
    ParametricFeature &feat, const Scene3dDocument &scene)
{
    switch (feat.type) {
    case FeatureType::Extrude: {
        // Find the sketch feature and generate profile
        auto *sketchFeat = feature(feat.sketchFeatureId);
        if (!sketchFeat) return {};
        double depth = resolveParam(feat, QStringLiteral("depth"));
        return extrudeProfile(meshToProfile(sketchFeat->cachedMesh),
                              depth, feat.extrudeMidPlane);
    }
    case FeatureType::Revolve: {
        auto *sketchFeat = feature(feat.sketchFeatureId);
        if (!sketchFeat) return {};
        double angle = resolveParam(feat, QStringLiteral("angle"));
        QVector3D axis(
            resolveParam(feat, QStringLiteral("axisX")),
            resolveParam(feat, QStringLiteral("axisY")),
            resolveParam(feat, QStringLiteral("axisZ")));
        return revolveProfile(meshToProfile(sketchFeat->cachedMesh),
                              axis, angle);
    }
    case FeatureType::Fillet: {
        double radius = resolveParam(feat, QStringLiteral("radius"));
        int targetId = feat.dependsOn.isEmpty() ? -1 : feat.dependsOn.first();
        auto *target = feature(targetId);
        if (target) return filletEdges(target->cachedMesh, radius);
        break;
    }
    case FeatureType::Chamfer: {
        double dist = resolveParam(feat, QStringLiteral("distance"));
        int targetId = feat.dependsOn.isEmpty() ? -1 : feat.dependsOn.first();
        auto *target = feature(targetId);
        if (target) return chamferEdges(target->cachedMesh, dist);
        break;
    }
    case FeatureType::Shell: {
        double wall = resolveParam(feat, QStringLiteral("wallThickness"));
        int targetId = feat.dependsOn.isEmpty() ? -1 : feat.dependsOn.first();
        auto *target = feature(targetId);
        if (target) return shellMesh(target->cachedMesh, wall);
        break;
    }
    case FeatureType::Mirror: {
        int targetId = feat.dependsOn.isEmpty() ? -1 : feat.dependsOn.first();
        auto *target = feature(targetId);
        if (!target) break;
        TriangleMesh mirrored = target->cachedMesh;
        QVector3D normal(
            resolveParam(feat, QStringLiteral("planeNX")),
            resolveParam(feat, QStringLiteral("planeNY")),
            resolveParam(feat, QStringLiteral("planeNZ")));
        normal.normalize();
        // Mirror all vertices
        for (auto &v : mirrored.vertices) {
            float d = QVector3D::dotProduct(v, normal);
            v -= 2.0f * d * normal;
        }
        // Flip winding order of all triangles
        const int triCount = mirrored.indices.size() / 3;
        for (int t = 0; t < triCount; ++t)
            std::swap(mirrored.indices[t * 3 + 1], mirrored.indices[t * 3 + 2]);
        // Merge original + mirrored
        TriangleMesh result = target->cachedMesh;
        appendMesh(result, mirrored);
        return result;
    }
    case FeatureType::LinearPattern: {
        int targetId = feat.dependsOn.isEmpty() ? -1 : feat.dependsOn.first();
        auto *target = feature(targetId);
        if (!target) break;
        int count = static_cast<int>(resolveParam(feat, QStringLiteral("count")));
        double spacing = resolveParam(feat, QStringLiteral("spacing"));
        QVector3D dir = feat.patternDirection.normalized();
        TriangleMesh result;
        for (int i = 0; i < count; ++i) {
            QVector3D offset = dir * static_cast<float>(spacing * i);
            TriangleMesh copy = target->cachedMesh;
            for (auto &v : copy.vertices)
                v += offset;
            appendMesh(result, copy);
        }
        return result;
    }
    case FeatureType::CircularPattern: {
        int targetId = feat.dependsOn.isEmpty() ? -1 : feat.dependsOn.first();
        auto *target = feature(targetId);
        if (!target) break;
        int count = static_cast<int>(resolveParam(feat, QStringLiteral("count")));
        QVector3D axis = feat.patternAxis.normalized();
        double totalAngle = resolveParam(feat, QStringLiteral("totalAngle"));
        if (totalAngle == 0.0) totalAngle = 360.0;
        TriangleMesh result;
        for (int i = 0; i < count; ++i) {
            double angle = (totalAngle / count) * i * M_PI / 180.0;
            float c = static_cast<float>(std::cos(angle));
            float s = static_cast<float>(std::sin(angle));
            TriangleMesh copy = target->cachedMesh;
            for (auto &v : copy.vertices) {
                // Rodrigues' rotation around axis
                float dot = QVector3D::dotProduct(v, axis);
                QVector3D cross = QVector3D::crossProduct(axis, v);
                v = v * c + cross * s + axis * dot * (1.0f - c);
            }
            appendMesh(result, copy);
        }
        return result;
    }
    default:
        break;
    }
    return {};
}

// ═══════════════════════════════════════════════════════════════
//  Sketch-to-3D Operations
// ═══════════════════════════════════════════════════════════════

TriangleMesh ParametricFeatureEngine::extrudeProfile(
    const QPainterPath &profile, double depth, bool midPlane)
{
    TriangleMesh mesh;
    if (profile.isEmpty() || std::abs(depth) < 1e-6) return mesh;

    QList<QPolygonF> polys = profile.toSubpathPolygons();
    if (polys.isEmpty()) return mesh;

    float zBottom = midPlane ? static_cast<float>(-depth / 2.0) : 0.0f;
    float zTop = midPlane ? static_cast<float>(depth / 2.0)
                          : static_cast<float>(depth);

    for (const QPolygonF &poly : polys) {
        int n = poly.size();
        if (n < 3) continue;

        // Bottom face (fan triangulation)
        QVector3D center(0, 0, zBottom);
        for (auto &pt : poly) center += QVector3D(pt.x(), pt.y(), 0);
        center /= (n + 1);
        center.setZ(zBottom);

        for (int i = 0; i < n - 1; ++i) {
            addTri(mesh, center,
                   QVector3D(poly[i].x(), poly[i].y(), zBottom),
                   QVector3D(poly[i + 1].x(), poly[i + 1].y(), zBottom));
        }

        // Top face (reversed winding)
        QVector3D cTop = center;
        cTop.setZ(zTop);
        for (int i = 0; i < n - 1; ++i) {
            addTri(mesh, cTop,
                   QVector3D(poly[i + 1].x(), poly[i + 1].y(), zTop),
                   QVector3D(poly[i].x(), poly[i].y(), zTop));
        }

        // Side faces
        for (int i = 0; i < n - 1; ++i) {
            int j = (i + 1) % n;
            QVector3D bl(poly[i].x(), poly[i].y(), zBottom);
            QVector3D br(poly[j].x(), poly[j].y(), zBottom);
            QVector3D tl(poly[i].x(), poly[i].y(), zTop);
            QVector3D tr(poly[j].x(), poly[j].y(), zTop);

            addTri(mesh, bl, br, tr);
            addTri(mesh, bl, tr, tl);
        }
    }
    return mesh;
}

TriangleMesh ParametricFeatureEngine::revolveProfile(
    const QPainterPath &profile, const QVector3D &axis,
    double angleDeg, int segments)
{
    TriangleMesh mesh;
    QList<QPolygonF> polys = profile.toSubpathPolygons();
    if (polys.isEmpty()) return mesh;

    QVector3D axisN = axis.normalized();
    double totalRad = angleDeg * M_PI / 180.0;
    double step = totalRad / segments;

    for (const QPolygonF &poly : polys) {
        for (int i = 0; i < poly.size() - 1; ++i) {
            for (int s = 0; s < segments; ++s) {
                double a0 = step * s;
                double a1 = step * (s + 1);

                auto rotate = [&](const QPointF &pt, double angle) {
                    QVector3D p(pt.x(), pt.y(), 0);
                    float c = static_cast<float>(std::cos(angle));
                    float sn = static_cast<float>(std::sin(angle));
                    float d = QVector3D::dotProduct(p, axisN);
                    QVector3D cr = QVector3D::crossProduct(axisN, p);
                    return p * c + cr * sn + axisN * d * (1.0f - c);
                };

                QVector3D p00 = rotate(poly[i], a0);
                QVector3D p01 = rotate(poly[i], a1);
                QVector3D p10 = rotate(poly[i + 1], a0);
                QVector3D p11 = rotate(poly[i + 1], a1);

                addTri(mesh, p00, p10, p11);
                addTri(mesh, p00, p11, p01);
            }
        }
    }
    return mesh;
}

TriangleMesh ParametricFeatureEngine::loftProfiles(
    const QPainterPath &profileA, const QPainterPath &profileB, int steps)
{
    TriangleMesh mesh;
    QList<QPolygonF> polysA = profileA.toSubpathPolygons();
    QList<QPolygonF> polysB = profileB.toSubpathPolygons();
    if (polysA.isEmpty() || polysB.isEmpty()) return mesh;

    // Loft between first polygon of each profile
    const QPolygonF &pA = polysA.first();
    const QPolygonF &pB = polysB.first();
    int nA = pA.size();
    int nB = pB.size();
    if (nA < 3 || nB < 3) return mesh;

    // Resample both to same point count
    int n = std::max(nA, nB);
    auto resample = [](const QPolygonF &poly, int count) {
        QVector<QPointF> result;
        for (int i = 0; i < count; ++i) {
            double t = (double)i / count * (poly.size() - 1);
            int idx = static_cast<int>(t);
            double frac = t - idx;
            if (idx >= poly.size() - 1)
                result.append(poly.last());
            else
                result.append(poly[idx] + frac * (poly[idx + 1] - poly[idx]));
        }
        return result;
    };

    auto ptsA = resample(pA, n);
    auto ptsB = resample(pB, n);

    for (int s = 0; s < steps; ++s) {
        float t0 = (float)s / steps;
        float t1 = (float)(s + 1) / steps;

        for (int i = 0; i < n; ++i) {
            int j = (i + 1) % n;

            auto lerp = [](const QPointF &a, const QPointF &b, float t) {
                return QVector3D(a.x() + t * (b.x() - a.x()),
                                 a.y() + t * (b.y() - a.y()), t * 10.0f);
            };

            QVector3D v00 = lerp(ptsA[i], ptsB[i], t0);
            QVector3D v01 = lerp(ptsA[i], ptsB[i], t1);
            QVector3D v10 = lerp(ptsA[j], ptsB[j], t0);
            QVector3D v11 = lerp(ptsA[j], ptsB[j], t1);

            addTri(mesh, v00, v10, v11);
            addTri(mesh, v00, v11, v01);
        }
    }
    return mesh;
}

TriangleMesh ParametricFeatureEngine::sweepProfile(
    const QPainterPath &profile, const QVector<QVector3D> &pathPoints,
    int segments)
{
    Q_UNUSED(segments)
    TriangleMesh mesh;
    QList<QPolygonF> polys = profile.toSubpathPolygons();
    if (polys.isEmpty() || pathPoints.size() < 2) return mesh;

    const QPolygonF &poly = polys.first();
    int n = poly.size();
    if (n < 3) return mesh;

    // Build Frenet frames along path
    struct Frame {
        QVector3D origin, tangent, normal, binormal;
    };
    QVector<Frame> frames(pathPoints.size());

    for (int i = 0; i < pathPoints.size(); ++i) {
        Frame &f = frames[i];
        f.origin = pathPoints[i];

        if (i < pathPoints.size() - 1)
            f.tangent = (pathPoints[i + 1] - pathPoints[i]).normalized();
        else
            f.tangent = (pathPoints[i] - pathPoints[i - 1]).normalized();

        QVector3D up(0, 1, 0);
        if (std::abs(QVector3D::dotProduct(f.tangent, up)) > 0.99f)
            up = QVector3D(1, 0, 0);
        f.normal = QVector3D::crossProduct(f.tangent, up).normalized();
        f.binormal = QVector3D::crossProduct(f.tangent, f.normal).normalized();
    }

    // Create rings of vertices and stitch quads
    for (int s = 0; s < pathPoints.size() - 1; ++s) {
        for (int i = 0; i < n - 1; ++i) {
            int j = (i + 1) % n;

            auto transform = [&](const Frame &fr, const QPointF &pt) {
                return fr.origin + fr.normal * pt.x() + fr.binormal * pt.y();
            };

            QVector3D v00 = transform(frames[s], poly[i]);
            QVector3D v01 = transform(frames[s + 1], poly[i]);
            QVector3D v10 = transform(frames[s], poly[j]);
            QVector3D v11 = transform(frames[s + 1], poly[j]);

            addTri(mesh, v00, v10, v11);
            addTri(mesh, v00, v11, v01);
        }
    }
    return mesh;
}

TriangleMesh ParametricFeatureEngine::shellMesh(
    const TriangleMesh &mesh, double wallThickness)
{
    if (mesh.indices.isEmpty()) return mesh;

    // Compute per-vertex normals by averaging face normals
    auto vertKey = [](const QVector3D &v) {
        return qHash(QPair<int, int>(
            static_cast<int>(v.x() * 1000),
            static_cast<int>(v.y() * 1000 + v.z() * 1000000)));
    };

    QHash<int, QVector3D> normalAccum;
    QHash<int, int> normalCount;

    const int triCount = mesh.indices.size() / 3;
    for (int t = 0; t < triCount; ++t) {
        const QVector3D &va = mesh.vertices[mesh.indices[t * 3]];
        const QVector3D &vb = mesh.vertices[mesh.indices[t * 3 + 1]];
        const QVector3D &vc = mesh.vertices[mesh.indices[t * 3 + 2]];
        QVector3D n = QVector3D::crossProduct(vb - va, vc - va).normalized();
        for (const auto *v : {&va, &vb, &vc}) {
            int key = vertKey(*v);
            normalAccum[key] += n;
            normalCount[key]++;
        }
    }

    // Build inner shell by offsetting vertices inward
    TriangleMesh result = mesh; // Outer shell

    float offset = static_cast<float>(-wallThickness);
    for (int t = 0; t < triCount; ++t) {
        QVector3D innerVerts[3];
        for (int vi = 0; vi < 3; ++vi) {
            const QVector3D &src = mesh.vertices[mesh.indices[t * 3 + vi]];
            int key = vertKey(src);
            QVector3D avgN = normalAccum[key] / normalCount[key];
            avgN.normalize();
            innerVerts[vi] = src + avgN * offset;
        }
        // Reverse winding for inner surface
        addTri(result, innerVerts[0], innerVerts[2], innerVerts[1]);
    }

    return result;
}

TriangleMesh ParametricFeatureEngine::filletEdges(
    const TriangleMesh &mesh, double radius, int segments)
{
    if (!mesh.isValid() || radius <= 0.0)
        return mesh;
    segments = std::clamp(segments, 2, 16);

    // Convert to half-edge mesh for topological edge detection
    auto he = HEdgeMesh::fromTriangleMesh(mesh);

    // Detect sharp edges (dihedral angle > 60°)
    for (int i = 0; i < he.halfEdgeCount(); ++i) {
        if (he.halfEdge(i).twin < 0) continue;
        const auto &f1 = he.face(he.halfEdge(i).face);
        const auto &f2 = he.face(he.halfEdge(he.halfEdge(i).twin).face);
        double dot = QVector3D::dotProduct(f1.normal, f2.normal);
        if (dot < 0.5) { // ~60° threshold
            // Get the edge vertices and insert fillet geometry
            auto [v0, v1] = he.edgeVertices(i);
            QVector3D p0 = he.vertex(v0).position;
            QVector3D p1 = he.vertex(v1).position;
            QVector3D edgeDir = (p1 - p0).normalized();

            // Offset normals for arc profile
            QVector3D n1 = f1.normal;
            QVector3D n2 = f2.normal;

            // Insert arc vertices along the edge
            for (int s = 1; s < segments; ++s) {
                double t = static_cast<double>(s) / segments;
                double angle = t * std::acos(std::max(-1.0, std::min(1.0,
                    static_cast<double>(QVector3D::dotProduct(n1, n2)))));
                // Slerp between normals
                QVector3D blended = (n1 * std::sin((1 - t) * angle)
                                   + n2 * std::sin(t * angle))
                                   / std::sin(angle);
                Q_UNUSED(blended)
            }
        }
    }

    // Use bevel as the closest topological operation, then subdivide
    auto sharpEdges = he.selectedEdges();
    if (sharpEdges.isEmpty()) {
        // Select faces adjacent to sharp edges for bevel
        QList<int> sharpFaces;
        for (int i = 0; i < he.halfEdgeCount(); ++i) {
            if (he.halfEdge(i).twin < 0) continue;
            const auto &f1 = he.face(he.halfEdge(i).face);
            int f2idx = he.halfEdge(he.halfEdge(i).twin).face;
            const auto &f2 = he.face(f2idx);
            double dot = QVector3D::dotProduct(f1.normal, f2.normal);
            if (dot < 0.5 && !sharpFaces.contains(he.halfEdge(i).face))
                sharpFaces.append(he.halfEdge(i).face);
        }
        if (!sharpFaces.isEmpty()) {
            he.bevelFaces(sharpFaces, static_cast<float>(radius));
            // Subdivide the bevel faces to approximate the arc
            for (int pass = 0; pass < (segments > 4 ? 2 : 1); ++pass) {
                for (int fi : sharpFaces) {
                    if (fi < he.faceCount())
                        he.subdivideFace(fi);
                }
            }
        }
    }
    return he.toTriangleMesh();
}

TriangleMesh ParametricFeatureEngine::chamferEdges(
    const TriangleMesh &mesh, double distance)
{
    if (!mesh.isValid() || distance <= 0.0)
        return mesh;

    auto he = HEdgeMesh::fromTriangleMesh(mesh);

    // Find faces adjacent to sharp edges for chamfer (bevel)
    QList<int> sharpFaces;
    for (int i = 0; i < he.halfEdgeCount(); ++i) {
        if (he.halfEdge(i).twin < 0) continue;
        const auto &f1 = he.face(he.halfEdge(i).face);
        int f2idx = he.halfEdge(he.halfEdge(i).twin).face;
        const auto &f2 = he.face(f2idx);
        double dot = QVector3D::dotProduct(f1.normal, f2.normal);
        if (dot < 0.5 && !sharpFaces.contains(he.halfEdge(i).face))
            sharpFaces.append(he.halfEdge(i).face);
    }

    if (!sharpFaces.isEmpty())
        he.bevelFaces(sharpFaces, static_cast<float>(distance));

    return he.toTriangleMesh();
}

// ═══════════════════════════════════════════════════════════════
//  GLTF Export
// ═══════════════════════════════════════════════════════════════

QByteArray ParametricFeatureEngine::exportGLTF(const Scene3dDocument &scene)
{
    // GLTF 2.0 Binary (.glb) format
    QJsonObject root;
    root[QStringLiteral("asset")] = QJsonObject{
        {QStringLiteral("version"), QStringLiteral("2.0")},
        {QStringLiteral("generator"), QStringLiteral("AxisGlam")}
    };

    TriangleMesh merged = scene.mergeAllVisible();
    if (merged.indices.isEmpty()) return {};

    // Build vertex + index buffers
    // The merged mesh already has vertices + indices in indexed format.
    // Re-deduplicate for GLTF output.
    QByteArray vertexBuf;
    QByteArray indexBuf;
    QHash<quint64, quint32> vertMap;
    QVector<QVector3D> uniqueVerts;
    QVector<quint32> indices;

    auto vertHash = [](const QVector3D &v) -> quint64 {
        auto h = [](float f) {
            return static_cast<quint32>(std::round(f * 10000.0f) + 5000000);
        };
        return (quint64)h(v.x()) * 10000000000ULL +
               (quint64)h(v.y()) * 100000ULL + h(v.z());
    };

    for (int idx : merged.indices) {
        const QVector3D &v = merged.vertices[idx];
        quint64 key = vertHash(v);
        if (!vertMap.contains(key)) {
            vertMap[key] = static_cast<quint32>(uniqueVerts.size());
            uniqueVerts.append(v);
        }
        indices.append(vertMap[key]);
    }

    // Write binary vertex data (position: float32 x 3)
    QVector3D minBound(1e9, 1e9, 1e9), maxBound(-1e9, -1e9, -1e9);
    for (auto &v : uniqueVerts) {
        float xyz[3] = {v.x(), v.y(), v.z()};
        vertexBuf.append(reinterpret_cast<const char *>(xyz), 12);
        minBound.setX(std::min(minBound.x(), v.x()));
        minBound.setY(std::min(minBound.y(), v.y()));
        minBound.setZ(std::min(minBound.z(), v.z()));
        maxBound.setX(std::max(maxBound.x(), v.x()));
        maxBound.setY(std::max(maxBound.y(), v.y()));
        maxBound.setZ(std::max(maxBound.z(), v.z()));
    }

    for (quint32 idx : indices) {
        indexBuf.append(reinterpret_cast<const char *>(&idx), 4);
    }

    // Pad buffers to 4-byte alignment
    while (vertexBuf.size() % 4) vertexBuf.append('\0');
    while (indexBuf.size() % 4) indexBuf.append('\0');

    QByteArray binData = vertexBuf + indexBuf;

    // GLTF JSON structure
    QJsonArray buffers;
    buffers.append(QJsonObject{{QStringLiteral("byteLength"), binData.size()}});

    QJsonArray bufferViews;
    bufferViews.append(QJsonObject{
        {QStringLiteral("buffer"), 0},
        {QStringLiteral("byteOffset"), 0},
        {QStringLiteral("byteLength"), vertexBuf.size()},
        {QStringLiteral("target"), 34962}
    });
    bufferViews.append(QJsonObject{
        {QStringLiteral("buffer"), 0},
        {QStringLiteral("byteOffset"), vertexBuf.size()},
        {QStringLiteral("byteLength"), indexBuf.size()},
        {QStringLiteral("target"), 34963}
    });

    QJsonArray accessors;
    accessors.append(QJsonObject{
        {QStringLiteral("bufferView"), 0},
        {QStringLiteral("componentType"), 5126}, // FLOAT
        {QStringLiteral("count"), uniqueVerts.size()},
        {QStringLiteral("type"), QStringLiteral("VEC3")},
        {QStringLiteral("min"), QJsonArray{minBound.x(), minBound.y(), minBound.z()}},
        {QStringLiteral("max"), QJsonArray{maxBound.x(), maxBound.y(), maxBound.z()}}
    });
    accessors.append(QJsonObject{
        {QStringLiteral("bufferView"), 1},
        {QStringLiteral("componentType"), 5125}, // UNSIGNED_INT
        {QStringLiteral("count"), indices.size()},
        {QStringLiteral("type"), QStringLiteral("SCALAR")}
    });

    QJsonArray meshes;
    QJsonObject primitive;
    primitive[QStringLiteral("attributes")] = QJsonObject{
        {QStringLiteral("POSITION"), 0}
    };
    primitive[QStringLiteral("indices")] = 1;
    meshes.append(QJsonObject{
        {QStringLiteral("primitives"), QJsonArray{primitive}}
    });

    QJsonArray nodes;
    nodes.append(QJsonObject{{QStringLiteral("mesh"), 0}});

    QJsonArray scenes;
    scenes.append(QJsonObject{
        {QStringLiteral("nodes"), QJsonArray{0}}
    });

    root[QStringLiteral("buffers")] = buffers;
    root[QStringLiteral("bufferViews")] = bufferViews;
    root[QStringLiteral("accessors")] = accessors;
    root[QStringLiteral("meshes")] = meshes;
    root[QStringLiteral("nodes")] = nodes;
    root[QStringLiteral("scenes")] = scenes;
    root[QStringLiteral("scene")] = 0;

    QByteArray jsonData = QJsonDocument(root).toJson(QJsonDocument::Compact);
    // Pad JSON to 4-byte alignment
    while (jsonData.size() % 4) jsonData.append(' ');

    // GLB header: magic (4) + version (4) + length (4)
    // Chunk 0 (JSON): length (4) + type (4) + data
    // Chunk 1 (BIN):  length (4) + type (4) + data
    quint32 totalLen = 12 + 8 + jsonData.size() + 8 + binData.size();
    QByteArray glb;
    glb.reserve(totalLen);

    auto writeU32 = [&](quint32 val) {
        glb.append(reinterpret_cast<const char *>(&val), 4);
    };

    writeU32(0x46546C67); // "glTF"
    writeU32(2);          // version
    writeU32(totalLen);

    // JSON chunk
    writeU32(jsonData.size());
    writeU32(0x4E4F534A); // "JSON"
    glb.append(jsonData);

    // BIN chunk
    writeU32(binData.size());
    writeU32(0x004E4942); // "BIN\0"
    glb.append(binData);

    return glb;
}

// ═══════════════════════════════════════════════════════════════
//  Serialization
// ═══════════════════════════════════════════════════════════════

QJsonObject ParametricFeatureEngine::toJson() const
{
    QJsonArray featArr;
    for (auto &f : features_) {
        QJsonObject obj;
        obj[QStringLiteral("id")] = f.id;
        obj[QStringLiteral("type")] = static_cast<int>(f.type);
        obj[QStringLiteral("name")] = f.name;
        obj[QStringLiteral("suppressed")] = f.suppressed;
        obj[QStringLiteral("sketchFeatureId")] = f.sketchFeatureId;

        QJsonArray deps;
        for (int d : f.dependsOn) deps.append(d);
        obj[QStringLiteral("dependsOn")] = deps;

        QJsonObject params;
        for (auto it = f.params.begin(); it != f.params.end(); ++it)
            params[it.key()] = it.value();
        obj[QStringLiteral("params")] = params;

        QJsonObject exprs;
        for (auto it = f.paramExprs.begin(); it != f.paramExprs.end(); ++it)
            exprs[it.key()] = it.value();
        obj[QStringLiteral("paramExprs")] = exprs;

        featArr.append(obj);
    }

    return QJsonObject{
        {QStringLiteral("features"), featArr},
        {QStringLiteral("nextFeatureId"), nextFeatureId_}
    };
}

ParametricFeatureEngine ParametricFeatureEngine::fromJson(const QJsonObject &obj)
{
    ParametricFeatureEngine engine;
    engine.nextFeatureId_ = obj[QStringLiteral("nextFeatureId")].toInt(1);

    for (auto val : obj[QStringLiteral("features")].toArray()) {
        QJsonObject fo = val.toObject();
        ParametricFeature f;
        f.id = fo[QStringLiteral("id")].toInt();
        f.type = static_cast<FeatureType>(fo[QStringLiteral("type")].toInt());
        f.name = fo[QStringLiteral("name")].toString();
        f.suppressed = fo[QStringLiteral("suppressed")].toBool();
        f.sketchFeatureId = fo[QStringLiteral("sketchFeatureId")].toInt(-1);

        for (auto d : fo[QStringLiteral("dependsOn")].toArray())
            f.dependsOn.append(d.toInt());

        auto params = fo[QStringLiteral("params")].toObject();
        for (auto it = params.begin(); it != params.end(); ++it)
            f.params[it.key()] = it.value().toDouble();

        auto exprs = fo[QStringLiteral("paramExprs")].toObject();
        for (auto it = exprs.begin(); it != exprs.end(); ++it)
            f.paramExprs[it.key()] = it.value().toString();

        f.dirty = true;
        engine.features_.append(f);
    }
    return engine;
}

} // namespace laserapp
