// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include "blueprint_types.h"
#include "scene_3d_document.h"
#include <QHash>
#include <QVector>
#include <QVector3D>
#include <functional>

namespace laserapp {

// ═══════════════════════════════════════════════════════════════
//  Newton-Raphson Constraint Solver
// ═══════════════════════════════════════════════════════════════

/// Advanced constraint solver using Newton-Raphson iteration with
/// Jacobian-based convergence. Replaces the relaxation-based solver
/// for complex multi-constraint systems where simple damping diverges.
class NewtonRaphsonSolver {
public:
    struct SolveResult {
        int iterations = 0;
        int satisfied = 0;
        int total = 0;
        bool converged = false;
        double maxResidual = 0.0;
        int degreesOfFreedom = 0;
    };

    /// Solve all constraints on the blueprint using Newton-Raphson.
    /// Falls back to damped relaxation if Jacobian is singular.
    static SolveResult solve(blueprint::Blueprint &bp,
                             int maxIter = 100,
                             double tolerance = 1e-6);

    /// Compute degrees of freedom: 2*numPoints - numConstraints.
    static int computeDOF(const blueprint::Blueprint &bp);

    /// Detect conflicting/redundant constraints.
    struct ConflictInfo {
        QVector<int> conflictingIndices;
        QVector<int> redundantIndices;
        bool hasConflicts = false;
    };
    static ConflictInfo detectConflicts(const blueprint::Blueprint &bp);

private:
    /// Build residual vector from all constraints.
    static QVector<double> buildResiduals(const blueprint::Blueprint &bp);

    /// Build Jacobian matrix (numConstraints x numVariables).
    static QVector<QVector<double>> buildJacobian(
        blueprint::Blueprint &bp, double epsilon = 1e-8);

    /// Solve J * dx = -r using QR decomposition (column-pivoting).
    static QVector<double> solveLinearSystem(
        const QVector<QVector<double>> &J,
        const QVector<double> &r);

    /// Extract variable vector (point x,y pairs + radii).
    static QVector<double> extractVariables(const blueprint::Blueprint &bp);
    static void applyVariables(blueprint::Blueprint &bp,
                               const QVector<double> &vars);

    /// Map fixed/locked entities to variable indices.
    struct VarMap {
        QHash<QString, int> pointXIndex;
        QHash<QString, int> pointYIndex;
        QHash<QString, int> radiusIndex;
        int totalVars = 0;
    };
    static VarMap buildVariableMap(const blueprint::Blueprint &bp);
};

// ═══════════════════════════════════════════════════════════════
//  Parametric Feature Tree with Rebuild Cascade
// ═══════════════════════════════════════════════════════════════

enum class FeatureType {
    Sketch,         ///< 2D sketch on a plane
    Extrude,        ///< Sketch profile → 3D solid
    Revolve,        ///< Sketch profile rotated around axis
    Loft,           ///< Blend between 2+ sketch profiles
    Sweep,          ///< Sketch profile along a path
    Fillet,         ///< Round edges
    Chamfer,        ///< Bevel edges
    Shell,          ///< Hollow out solid keeping wall thickness
    Hole,           ///< Cylindrical/countersunk/counterbored hole
    Mirror,         ///< Mirror feature about plane
    LinearPattern,  ///< Repeat feature in linear array
    CircularPattern,///< Repeat feature around axis
    Boolean,        ///< Union/subtract/intersect with another body
    Import,         ///< Import mesh from file
    Transform       ///< Translate/rotate/scale body
};

struct ParametricFeature {
    int id = -1;
    FeatureType type = FeatureType::Sketch;
    QString name;
    bool suppressed = false;

    // Dependency: which features must rebuild before this one
    QVector<int> dependsOn;

    // Sketch reference (for Extrude/Revolve/Loft/Sweep)
    int sketchFeatureId = -1;

    // Parameters (keyed by name)
    QHash<QString, double> params;      // e.g., "depth"=10.0, "angle"=360.0
    QHash<QString, QString> paramExprs; // e.g., "depth"="width/2"
    QHash<QString, QString> strParams;  // e.g., "direction"="normal"

    // Extrude-specific
    bool extrudeMidPlane = false;
    bool extrudeThinWall = false;

    // Boolean-specific
    int booleanTargetId = -1;
    QString booleanOp; // "union", "subtract", "intersect"

    // Pattern-specific
    int patternCount = 2;
    QVector3D patternDirection{1, 0, 0};
    double patternSpacing = 10.0;
    QVector3D patternAxis{0, 0, 1};

    // Result cache
    TriangleMesh cachedMesh;
    bool dirty = true;
};

/// Engine that manages a dependency-ordered feature tree,
/// rebuilds downstream features when parameters change, and
/// converts 2D sketches into 3D solids.
class ParametricFeatureEngine {
public:
    ParametricFeatureEngine();

    // ── Feature Management ──
    int addFeature(ParametricFeature feature);
    bool removeFeature(int featureId);
    ParametricFeature *feature(int featureId);
    const QVector<ParametricFeature> &features() const;

    // ── Parameter Modification (triggers rebuild cascade) ──
    bool setParameter(int featureId, const QString &paramName, double value);
    bool setParameterExpr(int featureId, const QString &paramName,
                          const QString &expr);
    bool suppressFeature(int featureId, bool suppressed);

    // ── Rebuild ──
    /// Rebuild all dirty features in dependency order.
    /// Returns number of features rebuilt.
    int rebuildAll(Scene3dDocument &scene);

    /// Mark a feature and all dependents as dirty.
    void markDirty(int featureId);

    // ── Sketch-to-3D Operations ──
    /// Extrude a closed 2D profile into a 3D solid.
    static TriangleMesh extrudeProfile(const QPainterPath &profile,
                                       double depth,
                                       bool midPlane = false);

    /// Revolve a closed 2D profile around an axis.
    static TriangleMesh revolveProfile(const QPainterPath &profile,
                                       const QVector3D &axis,
                                       double angleDeg = 360.0,
                                       int segments = 36);

    /// Loft between two profiles.
    static TriangleMesh loftProfiles(const QPainterPath &profileA,
                                     const QPainterPath &profileB,
                                     int steps = 20);

    /// Sweep a profile along a 3D path.
    static TriangleMesh sweepProfile(const QPainterPath &profile,
                                     const QVector<QVector3D> &pathPoints,
                                     int segments = 16);

    /// Shell a solid mesh (remove interior, keep wall thickness).
    static TriangleMesh shellMesh(const TriangleMesh &mesh,
                                  double wallThickness);

    /// Apply fillet to edges of a mesh.
    static TriangleMesh filletEdges(const TriangleMesh &mesh,
                                    double radius, int segments = 8);

    /// Apply chamfer to edges.
    static TriangleMesh chamferEdges(const TriangleMesh &mesh,
                                     double distance);

    // ── GLTF Export ──
    /// Export scene to GLTF 2.0 binary (.glb).
    static QByteArray exportGLTF(const Scene3dDocument &scene);

    // ── Serialization ──
    QJsonObject toJson() const;
    static ParametricFeatureEngine fromJson(const QJsonObject &obj);

private:
    QVector<ParametricFeature> features_;
    int nextFeatureId_ = 1;

    /// Topological sort of feature dependency graph.
    QVector<int> topologicalOrder() const;

    /// Rebuild a single feature, producing its mesh.
    TriangleMesh rebuildFeature(ParametricFeature &feat,
                                const Scene3dDocument &scene);

    /// Resolve parameter expressions using blueprint expression evaluator.
    double resolveParam(const ParametricFeature &feat,
                        const QString &paramName) const;
};

} // namespace laserapp
