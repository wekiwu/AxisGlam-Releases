// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include "scene_3d_document.h"
#include <QDateTime>
#include <QHash>
#include <QJsonObject>
#include <QVector>
#include <QVector3D>

namespace laserapp {

// ═══════════════════════════════════════════════════════════════
//  Assembly Hierarchy
// ═══════════════════════════════════════════════════════════════

/// One component in an assembly tree (either a part or a sub-assembly).
struct AssemblyComponent {
    int id = -1;
    int parentId = -1;           ///< -1 = root level
    QString name;
    QString partNumber;
    QString description;
    QString filePath;            ///< Path to part file (.axisglam / .stl / .obj)

    // Transform relative to parent
    QVector3D position{0, 0, 0};
    QVector3D rotation{0, 0, 0}; ///< Euler degrees
    QVector3D scale{1, 1, 1};

    // Display
    QColor color{180, 180, 220};
    bool visible = true;
    bool locked = false;
    double transparency = 0.0;   ///< 0.0 = opaque, 1.0 = fully transparent

    // Properties
    double mass = 0.0;           ///< kg
    QString material;            ///< e.g. "Aluminum 6061-T6"
    int quantity = 1;
    double unitCost = 0.0;

    // Mesh (loaded lazily)
    TriangleMesh mesh;
    bool isSubAssembly = false;

    QJsonObject toJson() const;
    static AssemblyComponent fromJson(const QJsonObject &obj);
};

// ═══════════════════════════════════════════════════════════════
//  Mate Constraints
// ═══════════════════════════════════════════════════════════════

enum class MateType {
    Coincident,     ///< Two planes/faces flush together
    Concentric,     ///< Two cylindrical faces share axis
    Distance,       ///< Fixed distance between features
    Angle,          ///< Fixed angle between planes
    Tangent,        ///< Surface tangency
    Lock,           ///< Lock all DOF between components
    GearRatio,      ///< Gear mesh ratio
    RackPinion,     ///< Linear-rotational coupling
    Screw,          ///< Helical motion coupling
    Cam,            ///< Cam follower relationship
    Slider,         ///< Prismatic joint (1 DOF translation)
    Hinge,          ///< Revolute joint (1 DOF rotation)
    BallJoint,      ///< Spherical joint (3 DOF rotation)
    Universal       ///< U-joint (2 DOF rotation)
};

struct MateConstraint {
    int id = -1;
    MateType type = MateType::Coincident;
    int componentA = -1;
    int componentB = -1;

    // Geometry references
    QVector3D pointA{0, 0, 0}, normalA{0, 0, 1};
    QVector3D pointB{0, 0, 0}, normalB{0, 0, 1};

    // Parameters
    double value = 0.0;       ///< Distance/angle value
    double gearRatio = 1.0;   ///< For gear mates
    bool flipped = false;     ///< Flip mate direction

    // State
    bool satisfied = true;
    double residual = 0.0;

    QJsonObject toJson() const;
    static MateConstraint fromJson(const QJsonObject &obj);
};

// ═══════════════════════════════════════════════════════════════
//  Bill of Materials
// ═══════════════════════════════════════════════════════════════

struct BomEntry {
    int itemNumber = 0;
    QString partNumber;
    QString description;
    QString material;
    int quantity = 1;
    double unitMass = 0.0;
    double unitCost = 0.0;
    double totalMass = 0.0;
    double totalCost = 0.0;
};

struct BillOfMaterials {
    QVector<BomEntry> entries;
    double totalMass = 0.0;
    double totalCost = 0.0;
    int totalParts = 0;
    int uniqueParts = 0;
};

// ═══════════════════════════════════════════════════════════════
//  Technical Drawings
// ═══════════════════════════════════════════════════════════════

enum class DrawingViewType {
    Front,
    Back,
    Left,
    Right,
    Top,
    Bottom,
    Isometric,
    Section,
    Detail,
    Auxiliary
};

struct DrawingAnnotation {
    enum Type { Dimension, Note, Balloon, Leader, GDT, WeldSymbol,
                SurfaceFinish, DatumTarget, RevisionCloud };
    Type type = Dimension;
    QPointF position;
    QPointF endPosition;     ///< For leaders/dimensions
    QString text;
    double value = 0.0;
    QString tolerance;       ///< e.g. "±0.05"
    int balloonNumber = 0;
    QString gdtFrame;        ///< GD&T feature control frame
};

struct DrawingView {
    DrawingViewType type = DrawingViewType::Front;
    QRectF viewport;          ///< Position on drawing sheet
    double scale = 1.0;
    QVector3D viewDirection;
    QVector3D upDirection;
    bool showHiddenLines = false;
    bool showDimensions = true;
    bool showCenterlines = true;
    int sectionPlaneIndex = -1; ///< For section views
    QVector<DrawingAnnotation> annotations;
};

struct DrawingSheet {
    int id = -1;
    QString title;
    QString sheetSize;        ///< "A4", "A3", "A2", "A1", "A0", "Letter", "Tabloid"
    bool landscape = true;
    double sheetWidth = 420;  ///< mm (A3 landscape default)
    double sheetHeight = 297;

    // Title block
    QString drawnBy;
    QString checkedBy;
    QString approvedBy;
    QDateTime date;
    QString revision;
    QString projectName;
    QString partNumber;
    QString scale;

    QVector<DrawingView> views;
    QVector<DrawingAnnotation> sheetAnnotations;

    QJsonObject toJson() const;
    static DrawingSheet fromJson(const QJsonObject &obj);
};

// ═══════════════════════════════════════════════════════════════
//  PDM (Product Data Management)
// ═══════════════════════════════════════════════════════════════

struct PdmRevision {
    int revisionNumber = 0;
    QString revisionId;       ///< e.g. "A", "B", "C" or "1.0", "1.1"
    QString author;
    QDateTime timestamp;
    QString changeDescription;
    QByteArray snapshotData;  ///< Serialized document state
};

struct PdmCheckoutInfo {
    bool checkedOut = false;
    QString checkedOutBy;
    QDateTime checkoutTime;
};

struct PdmBranch {
    QString name;
    QString parentBranch;
    QVector<PdmRevision> revisions;
};

// ═══════════════════════════════════════════════════════════════
//  Assembly Document
// ═══════════════════════════════════════════════════════════════

class AssemblyDocument {
public:
    AssemblyDocument();

    // ── Component Management ──
    int addComponent(AssemblyComponent comp);
    bool removeComponent(int id);
    AssemblyComponent *component(int id);
    const AssemblyComponent *component(int id) const;
    QVector<int> childIds(int parentId) const;
    QVector<int> rootComponentIds() const;
    const QVector<AssemblyComponent> &components() const;

    // ── Mate Constraints ──
    int addMate(MateConstraint mate);
    bool removeMate(int id);
    MateConstraint *mate(int id);
    const QVector<MateConstraint> &mates() const;

    /// Solve all mate constraints. Returns true if all converged.
    bool solveMates(int maxIterations = 200, double tolerance = 1e-5);

    // ── Interference Detection ──
    struct InterferenceResult {
        int componentA = -1;
        int componentB = -1;
        double overlapVolume = 0.0; ///< Approximate cm³
        QVector3D overlapCenter;
    };
    QVector<InterferenceResult> detectInterference() const;

    // ── Exploded View ──
    struct ExplosionState {
        QHash<int, QVector3D> offsets; ///< Component ID → explosion offset
        double factor = 1.0;
    };
    ExplosionState computeExplosion(double factor = 2.0) const;

    // ── BOM ──
    BillOfMaterials generateBOM() const;
    QString exportBomCsv() const;
    QString exportBomHtml() const;

    // ── Technical Drawings ──
    int addDrawingSheet(DrawingSheet sheet);
    DrawingSheet *drawingSheet(int id);
    const QVector<DrawingSheet> &drawingSheets() const;

    /// Generate orthographic projection paths from a view direction.
    static QVector<QPainterPath> projectMesh(const TriangleMesh &mesh,
                                              const QVector3D &viewDir,
                                              const QVector3D &upDir,
                                              bool includeHidden = false);

    /// Auto-generate standard 3-view drawing (Front, Top, Right + Isometric).
    DrawingSheet autoGenerate3ViewDrawing(const QString &title) const;

    /// Generate automatic dimension annotations for a projected view.
    static QVector<DrawingAnnotation> autoGenerateDimensions(
        const QVector<QPainterPath> &projectedPaths,
        const QRectF &viewport, double scale);

    /// Generate a section view by cutting the mesh with a plane.
    static QVector<QPainterPath> generateSectionView(
        const QVector<QVector3D> &meshVertices,
        const QVector<int> &meshIndices,
        const QVector3D &planePoint,
        const QVector3D &planeNormal,
        const QVector3D &viewDir,
        const QVector3D &upDir);

    /// Export drawing sheet to SVG format (for PDF/print).
    static QByteArray exportDrawingToSvg(const DrawingSheet &sheet,
                                          const QVector<QVector<QPainterPath>> &viewPaths);

    // ── PDM ──
    void checkIn(const QString &author, const QString &description);
    bool checkOut(const QString &user);
    void releaseCheckout();
    PdmCheckoutInfo checkoutInfo() const;
    int currentRevision() const;
    const QVector<PdmRevision> &revisionHistory() const;

    // Branch management
    QString createBranch(const QString &name);
    bool switchBranch(const QString &name);
    bool mergeBranch(const QString &sourceBranch);
    QString currentBranch() const;
    QStringList branchNames() const;

    // ── Serialization ──
    QJsonObject toJson() const;
    static AssemblyDocument fromJson(const QJsonObject &obj);

    // ── Properties ──
    QString name() const;
    void setName(const QString &name);

private:
    QString name_;
    QVector<AssemblyComponent> components_;
    QVector<MateConstraint> mates_;
    QVector<DrawingSheet> drawingSheets_;

    // PDM state
    QString currentBranch_ = QStringLiteral("main");
    QHash<QString, PdmBranch> branches_;
    PdmCheckoutInfo checkout_;

    int nextComponentId_ = 1;
    int nextMateId_ = 1;
    int nextSheetId_ = 1;

    // Mate solver internals
    void applyMateIncrement(MateConstraint &mate);
    double computeMateResidual(const MateConstraint &mate) const;
};

} // namespace laserapp
