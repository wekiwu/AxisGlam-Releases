// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include <QVector3D>
#include <QVector>
#include <QString>
#include <QJsonObject>
#include <QJsonArray>
#include <QPainterPath>

namespace laserapp {

struct TriangleMesh;  // forward-declared from mesh_import.h

// ══════════════════════════════════════════════════════════════
//  Sheet-Metal Domain Types
// ══════════════════════════════════════════════════════════════

enum class BendDirection { Up, Down };
enum class BendReliefType { None, Rectangular, Round, Obround };

struct SheetMetalMaterial {
    QString   name;
    double    thickness   = 1.0;    // mm
    double    kFactor     = 0.44;   // neutral axis ratio (0.0 – 0.5)
    double    minBendRadius = 0.5;  // mm (inside radius)
    double    yieldStrength = 250;  // MPa — for min-bend computation
    double    tensileStrength = 370; // MPa

    QJsonObject toJson() const;
    static SheetMetalMaterial fromJson(const QJsonObject &obj);
};

struct BendLine {
    int       id = -1;
    QVector3D startPt;              // 3-D world coords of bend line start
    QVector3D endPt;
    double    angle       = 90.0;   // bend angle (degrees)
    double    insideRadius = -1.0;  // –1 = use material default
    BendDirection direction = BendDirection::Up;
    BendReliefType relief  = BendReliefType::Rectangular;
    double    reliefWidth  = 1.0;   // mm
    double    reliefDepth  = 1.0;   // mm
    int       bendOrder    = 0;     // sequence in multi-bend unfold
};

struct FlangeSpec {
    int       attachEdgeId = -1;    // edge index in flat pattern
    double    flangeHeight = 10.0;  // mm
    double    bendAngle    = 90.0;
    double    offset       = 0.0;   // gap between base and flange start
    bool      mitered      = false;
    double    miterGap     = 1.0;   // mm gap at miter corners
};

struct FlatPattern {
    QPainterPath outline;           // 2-D flat outline path
    QVector<QLineF> bendLines;      // 2-D positions of bend lines
    QVector<double> bendAngles;     // corresponding angle per bend line
    QVector<QRectF> tabSlots;       // tab-and-slot cut-outs
    double totalWidth  = 0;
    double totalHeight = 0;
    bool   valid       = false;

    QJsonObject toJson() const;
    static FlatPattern fromJson(const QJsonObject &obj);
};

// ══════════════════════════════════════════════════════════════
//  The Sheet-Metal Engine
// ══════════════════════════════════════════════════════════════

class SheetMetalEngine {
public:
    // ── Material library ───────────────────────────────────
    static QVector<SheetMetalMaterial> builtInMaterials();
    void setMaterial(const SheetMetalMaterial &m) { material_ = m; }
    const SheetMetalMaterial &material() const     { return material_; }

    // ── Bend calculations ──────────────────────────────────
    static double bendAllowance(double angle, double radius,
                                double thickness, double kFactor);
    static double bendDeduction(double angle, double radius,
                                double thickness, double kFactor);
    static double minimumBendRadius(double thickness, double kFactor);
    static double outsideSetback(double angle, double radius,
                                 double thickness);

    // ── Bend management ────────────────────────────────────
    void addBend(const BendLine &bend);
    void removeBend(int id);
    const QVector<BendLine> &bends() const { return bends_; }
    void reorderBends(const QVector<int> &idOrder);

    // ── Flange operations ──────────────────────────────────
    void addFlange(const FlangeSpec &flange);
    const QVector<FlangeSpec> &flanges() const { return flanges_; }

    // ── Flat pattern ───────────────────────────────────────
    FlatPattern unfold() const;

    // ── Tab-and-slot generation ────────────────────────────
    struct TabSlotParams {
        double tabWidth  = 5.0;   // mm
        double slotExtra = 0.1;   // clearance mm per side
        int    tabCount  = 0;     // 0 = auto-calculate
    };
    static QVector<QRectF> generateTabSlots(const QLineF &edge,
                                            const TabSlotParams &params,
                                            double thickness);

    // ── Serialization ──────────────────────────────────────
    QJsonObject toJson() const;
    static SheetMetalEngine fromJson(const QJsonObject &obj);

private:
    SheetMetalMaterial material_;
    QVector<BendLine>  bends_;
    QVector<FlangeSpec> flanges_;
};

} // namespace laserapp
