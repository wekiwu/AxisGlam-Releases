// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include <QHash>
#include <QJsonObject>
#include <QLineF>
#include <QPointF>
#include <QPainterPath>
#include <QRectF>
#include <QColor>
#include <QVector>

namespace laserapp {

struct SvgShape;
struct SvgDocument;

// ═══════════════════════════════════════════════════════════════════
// Snap Point
// ═══════════════════════════════════════════════════════════════════

struct SnapPoint {
    enum Type {
        None, Grid, Endpoint, Midpoint, Center, Intersection,
        Perpendicular, Tangent, Quadrant, NearestOnPath
    };
    Type type = None;
    QPointF point;
    double distance = 0.0;
    int shapeIndex = -1;
    QString description;
};

// ═══════════════════════════════════════════════════════════════════
// Smart Guide
// ═══════════════════════════════════════════════════════════════════

struct SmartGuide {
    enum Type { AlignH, AlignV, SpacingH, SpacingV, AngleLine };
    Type type = AlignH;
    QLineF line;
    double value = 0.0;
    QColor color{0, 120, 215};
};

// ═══════════════════════════════════════════════════════════════════
// Grid Settings
// ═══════════════════════════════════════════════════════════════════

struct GridSettings {
    double majorSpacing = 10.0;
    int minorDivisions = 5;
    bool visible = true;
    bool snapToGrid = true;
    QColor majorColor{200, 200, 200, 100};
    QColor minorColor{230, 230, 230, 60};
    bool adaptiveSpacing = true; // auto-adjust based on zoom

    QJsonObject toJson() const;
    static GridSettings fromJson(const QJsonObject &obj);
};

// ═══════════════════════════════════════════════════════════════════
// Snap Engine
// ═══════════════════════════════════════════════════════════════════

class SnapEngine {
public:
    SnapEngine();

    // ── Configuration ───────────────────────────────────────────
    void setSnapTolerance(double pixels);
    double snapTolerance() const;
    void setGridSettings(const GridSettings &grid);
    GridSettings gridSettings() const;
    void enableSnap(SnapPoint::Type type, bool enabled);
    bool isSnapEnabled(SnapPoint::Type type) const;

    // ── Object registration ─────────────────────────────────────
    void clearSnapTargets();
    void addSnapTargetsFromShape(const SvgShape &shape, int shapeIndex);
    void addSnapTargetsFromAllShapes(const SvgDocument &doc);
    int targetCount() const;

    // ── Snap computation ────────────────────────────────────────
    SnapPoint findBestSnap(const QPointF &cursorPos, double viewScale) const;
    QVector<SnapPoint> findAllSnaps(const QPointF &cursorPos,
                                    double viewScale) const;

    // ── Smart guides ────────────────────────────────────────────
    QVector<SmartGuide> computeSmartGuides(
        const QRectF &movingBounds,
        const QVector<QRectF> &otherBounds) const;
    QVector<SmartGuide> computeAlignmentGuides(
        const QPointF &point,
        const QVector<QPointF> &referencePoints) const;

    // ── Direct snap helpers ─────────────────────────────────────
    QPointF snapToGrid(const QPointF &point) const;
    QPointF snapToAngle(const QPointF &origin, const QPointF &point,
                        double angleIncrementDeg = 45.0) const;

    // ── Serialization ───────────────────────────────────────────
    QJsonObject toJson() const;
    static SnapEngine fromJson(const QJsonObject &obj);

private:
    struct SnapTarget {
        SnapPoint::Type type;
        QPointF point;
        int shapeIndex = -1;
    };

    double tolerance_ = 8.0;
    GridSettings grid_;
    QHash<int, bool> enabledTypes_; // SnapPoint::Type -> enabled
    QVector<SnapTarget> targets_;

    void addPoint(SnapPoint::Type type, const QPointF &pt, int shapeIndex);
};

} // namespace laserapp
