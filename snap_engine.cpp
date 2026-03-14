// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "snap_engine.h"
#include "svg_structured.h"

#include <QJsonArray>
#include <QtMath>
#include <algorithm>
#include <cmath>

namespace laserapp {

// ═══════════════════════════════════════════════════════════════════
// GridSettings JSON
// ═══════════════════════════════════════════════════════════════════

QJsonObject GridSettings::toJson() const
{
    QJsonObject obj;
    obj[QStringLiteral("majorSpacing")] = majorSpacing;
    obj[QStringLiteral("minorDivisions")] = minorDivisions;
    obj[QStringLiteral("visible")] = visible;
    obj[QStringLiteral("snapToGrid")] = snapToGrid;
    obj[QStringLiteral("adaptiveSpacing")] = adaptiveSpacing;
    obj[QStringLiteral("majorColor")] = majorColor.name(QColor::HexArgb);
    obj[QStringLiteral("minorColor")] = minorColor.name(QColor::HexArgb);
    return obj;
}

GridSettings GridSettings::fromJson(const QJsonObject &obj)
{
    GridSettings g;
    g.majorSpacing = obj[QStringLiteral("majorSpacing")].toDouble(10.0);
    g.minorDivisions = obj[QStringLiteral("minorDivisions")].toInt(5);
    g.visible = obj[QStringLiteral("visible")].toBool(true);
    g.snapToGrid = obj[QStringLiteral("snapToGrid")].toBool(true);
    g.adaptiveSpacing = obj[QStringLiteral("adaptiveSpacing")].toBool(true);
    if (obj.contains(QStringLiteral("majorColor")))
        g.majorColor = QColor(obj[QStringLiteral("majorColor")].toString());
    if (obj.contains(QStringLiteral("minorColor")))
        g.minorColor = QColor(obj[QStringLiteral("minorColor")].toString());
    return g;
}

// ═══════════════════════════════════════════════════════════════════
// SnapEngine
// ═══════════════════════════════════════════════════════════════════

SnapEngine::SnapEngine()
{
    // Enable all snap types by default
    enabledTypes_[static_cast<int>(SnapPoint::Grid)] = true;
    enabledTypes_[static_cast<int>(SnapPoint::Endpoint)] = true;
    enabledTypes_[static_cast<int>(SnapPoint::Midpoint)] = true;
    enabledTypes_[static_cast<int>(SnapPoint::Center)] = true;
    enabledTypes_[static_cast<int>(SnapPoint::Intersection)] = true;
    enabledTypes_[static_cast<int>(SnapPoint::Perpendicular)] = false;
    enabledTypes_[static_cast<int>(SnapPoint::Tangent)] = false;
    enabledTypes_[static_cast<int>(SnapPoint::Quadrant)] = true;
    enabledTypes_[static_cast<int>(SnapPoint::NearestOnPath)] = false;
}

void SnapEngine::setSnapTolerance(double pixels) { tolerance_ = pixels; }
double SnapEngine::snapTolerance() const { return tolerance_; }
void SnapEngine::setGridSettings(const GridSettings &grid) { grid_ = grid; }
GridSettings SnapEngine::gridSettings() const { return grid_; }

void SnapEngine::enableSnap(SnapPoint::Type type, bool enabled)
{
    enabledTypes_[static_cast<int>(type)] = enabled;
}

bool SnapEngine::isSnapEnabled(SnapPoint::Type type) const
{
    return enabledTypes_.value(static_cast<int>(type), false);
}

// ── Object registration ─────────────────────────────────────────

void SnapEngine::clearSnapTargets() { targets_.clear(); }

void SnapEngine::addPoint(SnapPoint::Type type, const QPointF &pt, int shapeIndex)
{
    targets_.append({type, pt, shapeIndex});
}

void SnapEngine::addSnapTargetsFromShape(const SvgShape &shape, int shapeIndex)
{
    using ST = SvgShapeType;

    switch (shape.type) {
    case ST::Rect: {
        const double x = shape.rect.x(), y = shape.rect.y();
        const double w = shape.rect.width(), h = shape.rect.height();
        // Corners (endpoints)
        addPoint(SnapPoint::Endpoint, {x, y}, shapeIndex);
        addPoint(SnapPoint::Endpoint, {x + w, y}, shapeIndex);
        addPoint(SnapPoint::Endpoint, {x + w, y + h}, shapeIndex);
        addPoint(SnapPoint::Endpoint, {x, y + h}, shapeIndex);
        // Edge midpoints
        addPoint(SnapPoint::Midpoint, {x + w / 2, y}, shapeIndex);
        addPoint(SnapPoint::Midpoint, {x + w, y + h / 2}, shapeIndex);
        addPoint(SnapPoint::Midpoint, {x + w / 2, y + h}, shapeIndex);
        addPoint(SnapPoint::Midpoint, {x, y + h / 2}, shapeIndex);
        // Center
        addPoint(SnapPoint::Center, {x + w / 2, y + h / 2}, shapeIndex);
        break;
    }
    case ST::Circle: {
        const double cx = shape.rect.center().x();
        const double cy = shape.rect.center().y();
        const double r = shape.rect.width() / 2.0;
        addPoint(SnapPoint::Center, {cx, cy}, shapeIndex);
        addPoint(SnapPoint::Quadrant, {cx + r, cy}, shapeIndex);
        addPoint(SnapPoint::Quadrant, {cx - r, cy}, shapeIndex);
        addPoint(SnapPoint::Quadrant, {cx, cy + r}, shapeIndex);
        addPoint(SnapPoint::Quadrant, {cx, cy - r}, shapeIndex);
        break;
    }
    case ST::Ellipse: {
        const double cx = shape.rect.center().x();
        const double cy = shape.rect.center().y();
        const double rx = shape.rect.width() / 2.0;
        const double ry = shape.rect.height() / 2.0;
        addPoint(SnapPoint::Center, {cx, cy}, shapeIndex);
        addPoint(SnapPoint::Quadrant, {cx + rx, cy}, shapeIndex);
        addPoint(SnapPoint::Quadrant, {cx - rx, cy}, shapeIndex);
        addPoint(SnapPoint::Quadrant, {cx, cy + ry}, shapeIndex);
        addPoint(SnapPoint::Quadrant, {cx, cy - ry}, shapeIndex);
        break;
    }
    case ST::Line: {
        const double x1 = shape.p1.x(), y1 = shape.p1.y();
        const double x2 = shape.p2.x(), y2 = shape.p2.y();
        addPoint(SnapPoint::Endpoint, {x1, y1}, shapeIndex);
        addPoint(SnapPoint::Endpoint, {x2, y2}, shapeIndex);
        addPoint(SnapPoint::Midpoint, {(x1 + x2) / 2, (y1 + y2) / 2}, shapeIndex);
        break;
    }
    case ST::Polyline:
    case ST::Polygon: {
        for (int i = 0; i < shape.points.size(); ++i) {
            addPoint(SnapPoint::Endpoint, shape.points[i], shapeIndex);
            if (i > 0) {
                const auto &prev = shape.points[i - 1];
                const auto &curr = shape.points[i];
                addPoint(SnapPoint::Midpoint,
                         {(prev.x() + curr.x()) / 2, (prev.y() + curr.y()) / 2},
                         shapeIndex);
            }
        }
        // Centroid as center
        if (!shape.points.isEmpty()) {
            double cx = 0, cy = 0;
            for (const auto &pt : shape.points) { cx += pt.x(); cy += pt.y(); }
            cx /= shape.points.size();
            cy /= shape.points.size();
            addPoint(SnapPoint::Center, {cx, cy}, shapeIndex);
        }
        break;
    }
    case ST::Path: {
        // Add path bounding box center and corners
        if (!shape.path.isEmpty()) {
            const QRectF bounds = shape.path.boundingRect();
            if (!bounds.isNull()) {
                addPoint(SnapPoint::Endpoint, bounds.topLeft(), shapeIndex);
                addPoint(SnapPoint::Endpoint, bounds.topRight(), shapeIndex);
                addPoint(SnapPoint::Endpoint, bounds.bottomLeft(), shapeIndex);
                addPoint(SnapPoint::Endpoint, bounds.bottomRight(), shapeIndex);
                addPoint(SnapPoint::Center, bounds.center(), shapeIndex);
            }
        }
        break;
    }
    case ST::Text: {
        addPoint(SnapPoint::Endpoint, {shape.rect.x(), shape.rect.y()}, shapeIndex);
        break;
    }
    case ST::Image: {
        const double x = shape.rect.x(), y = shape.rect.y();
        const double w = shape.rect.width(), h = shape.rect.height();
        addPoint(SnapPoint::Endpoint, {x, y}, shapeIndex);
        addPoint(SnapPoint::Endpoint, {x + w, y}, shapeIndex);
        addPoint(SnapPoint::Endpoint, {x + w, y + h}, shapeIndex);
        addPoint(SnapPoint::Endpoint, {x, y + h}, shapeIndex);
        addPoint(SnapPoint::Center, {x + w / 2, y + h / 2}, shapeIndex);
        break;
    }
    }
}

void SnapEngine::addSnapTargetsFromAllShapes(const SvgDocument &doc)
{
    clearSnapTargets();
    for (int i = 0; i < doc.shapes.size(); ++i)
        addSnapTargetsFromShape(doc.shapes[i], i);
}

int SnapEngine::targetCount() const { return targets_.size(); }

// ── Snap computation ────────────────────────────────────────────

SnapPoint SnapEngine::findBestSnap(const QPointF &cursorPos, double viewScale) const
{
    const auto all = findAllSnaps(cursorPos, viewScale);
    if (all.isEmpty()) return {};
    return all[0]; // already sorted by distance
}

QVector<SnapPoint> SnapEngine::findAllSnaps(const QPointF &cursorPos,
                                             double viewScale) const
{
    const double worldTol = tolerance_ / std::max(viewScale, 0.001);
    QVector<SnapPoint> results;

    // Check object snap targets
    for (const auto &target : targets_) {
        if (!isSnapEnabled(target.type)) continue;
        const double dx = cursorPos.x() - target.point.x();
        const double dy = cursorPos.y() - target.point.y();
        const double dist = std::sqrt(dx * dx + dy * dy);
        if (dist <= worldTol) {
            SnapPoint sp;
            sp.type = target.type;
            sp.point = target.point;
            sp.distance = dist;
            sp.shapeIndex = target.shapeIndex;
            results.append(sp);
        }
    }

    // Check grid snap
    if (isSnapEnabled(SnapPoint::Grid) && grid_.snapToGrid && grid_.majorSpacing > 0) {
        const double minorSpacing = grid_.majorSpacing / std::max(grid_.minorDivisions, 1);
        const double gx = std::round(cursorPos.x() / minorSpacing) * minorSpacing;
        const double gy = std::round(cursorPos.y() / minorSpacing) * minorSpacing;
        const double dx = cursorPos.x() - gx;
        const double dy = cursorPos.y() - gy;
        const double dist = std::sqrt(dx * dx + dy * dy);
        if (dist <= worldTol) {
            SnapPoint sp;
            sp.type = SnapPoint::Grid;
            sp.point = QPointF(gx, gy);
            sp.distance = dist;
            results.append(sp);
        }
    }

    // Sort by distance (closest first), prefer object snaps over grid
    std::sort(results.begin(), results.end(),
              [](const SnapPoint &a, const SnapPoint &b) {
                  // Object snaps take priority over grid
                  if (a.type != SnapPoint::Grid && b.type == SnapPoint::Grid && a.distance < b.distance * 2)
                      return true;
                  if (b.type != SnapPoint::Grid && a.type == SnapPoint::Grid && b.distance < a.distance * 2)
                      return false;
                  return a.distance < b.distance;
              });

    return results;
}

// ── Smart guides ────────────────────────────────────────────────

QVector<SmartGuide> SnapEngine::computeSmartGuides(
    const QRectF &movingBounds, const QVector<QRectF> &otherBounds) const
{
    QVector<SmartGuide> guides;
    constexpr double threshold = 2.0; // mm

    const double refEdges[] = {
        movingBounds.left(), movingBounds.center().x(), movingBounds.right(),
        movingBounds.top(), movingBounds.center().y(), movingBounds.bottom()
    };

    for (const auto &other : otherBounds) {
        const double otherEdges[] = {
            other.left(), other.center().x(), other.right(),
            other.top(), other.center().y(), other.bottom()
        };

        // Vertical alignment (same X)
        for (int i = 0; i < 3; ++i) {
            for (int j = 0; j < 3; ++j) {
                if (std::abs(refEdges[i] - otherEdges[j]) < threshold) {
                    SmartGuide g;
                    g.type = SmartGuide::AlignV;
                    const double x = otherEdges[j];
                    const double yMin = std::min({movingBounds.top(), movingBounds.bottom(),
                                                   other.top(), other.bottom()});
                    const double yMax = std::max({movingBounds.top(), movingBounds.bottom(),
                                                   other.top(), other.bottom()});
                    g.line = QLineF(x, yMin - 5, x, yMax + 5);
                    g.value = x;
                    g.color = QColor(255, 0, 128, 180);
                    guides.append(g);
                }
            }
        }

        // Horizontal alignment (same Y)
        for (int i = 3; i < 6; ++i) {
            for (int j = 3; j < 6; ++j) {
                if (std::abs(refEdges[i] - otherEdges[j]) < threshold) {
                    SmartGuide g;
                    g.type = SmartGuide::AlignH;
                    const double y = otherEdges[j];
                    const double xMin = std::min({movingBounds.left(), movingBounds.right(),
                                                   other.left(), other.right()});
                    const double xMax = std::max({movingBounds.left(), movingBounds.right(),
                                                   other.left(), other.right()});
                    g.line = QLineF(xMin - 5, y, xMax + 5, y);
                    g.value = y;
                    g.color = QColor(0, 120, 215, 180);
                    guides.append(g);
                }
            }
        }

        // Spacing guides: equal horizontal gap
        const double gapLeft = movingBounds.left() - other.right();
        const double gapRight = other.left() - movingBounds.right();
        if (gapLeft > 0 && gapLeft < 200) {
            SmartGuide g;
            g.type = SmartGuide::SpacingH;
            const double y = (movingBounds.center().y() + other.center().y()) / 2;
            g.line = QLineF(other.right(), y, movingBounds.left(), y);
            g.value = gapLeft;
            g.color = QColor(255, 100, 0, 160);
            guides.append(g);
        }
        if (gapRight > 0 && gapRight < 200) {
            SmartGuide g;
            g.type = SmartGuide::SpacingH;
            const double y = (movingBounds.center().y() + other.center().y()) / 2;
            g.line = QLineF(movingBounds.right(), y, other.left(), y);
            g.value = gapRight;
            g.color = QColor(255, 100, 0, 160);
            guides.append(g);
        }
    }

    return guides;
}

QVector<SmartGuide> SnapEngine::computeAlignmentGuides(
    const QPointF &point, const QVector<QPointF> &referencePoints) const
{
    QVector<SmartGuide> guides;
    constexpr double threshold = 2.0;

    for (const auto &ref : referencePoints) {
        if (std::abs(point.x() - ref.x()) < threshold) {
            SmartGuide g;
            g.type = SmartGuide::AlignV;
            g.line = QLineF(ref.x(), std::min(point.y(), ref.y()) - 10,
                            ref.x(), std::max(point.y(), ref.y()) + 10);
            g.value = ref.x();
            guides.append(g);
        }
        if (std::abs(point.y() - ref.y()) < threshold) {
            SmartGuide g;
            g.type = SmartGuide::AlignH;
            g.line = QLineF(std::min(point.x(), ref.x()) - 10, ref.y(),
                            std::max(point.x(), ref.x()) + 10, ref.y());
            g.value = ref.y();
            guides.append(g);
        }
    }

    return guides;
}

// ── Direct snap helpers ─────────────────────────────────────────

QPointF SnapEngine::snapToGrid(const QPointF &point) const
{
    if (grid_.majorSpacing <= 0) return point;
    const double spacing = grid_.majorSpacing / std::max(grid_.minorDivisions, 1);
    return QPointF(std::round(point.x() / spacing) * spacing,
                   std::round(point.y() / spacing) * spacing);
}

QPointF SnapEngine::snapToAngle(const QPointF &origin, const QPointF &point,
                                 double angleIncrementDeg) const
{
    const double dx = point.x() - origin.x();
    const double dy = point.y() - origin.y();
    const double dist = std::sqrt(dx * dx + dy * dy);
    if (dist < 1e-10) return point;

    const double angle = qRadiansToDegrees(std::atan2(dy, dx));
    const double snapped = std::round(angle / angleIncrementDeg) * angleIncrementDeg;
    const double rad = qDegreesToRadians(snapped);
    return QPointF(origin.x() + dist * std::cos(rad),
                   origin.y() + dist * std::sin(rad));
}

// ── Serialization ───────────────────────────────────────────────

QJsonObject SnapEngine::toJson() const
{
    QJsonObject obj;
    obj[QStringLiteral("tolerance")] = tolerance_;
    obj[QStringLiteral("grid")] = grid_.toJson();
    QJsonObject enabled;
    for (auto it = enabledTypes_.cbegin(); it != enabledTypes_.cend(); ++it)
        enabled[QString::number(it.key())] = it.value();
    obj[QStringLiteral("enabledTypes")] = enabled;
    return obj;
}

SnapEngine SnapEngine::fromJson(const QJsonObject &obj)
{
    SnapEngine e;
    e.tolerance_ = obj[QStringLiteral("tolerance")].toDouble(8.0);
    e.grid_ = GridSettings::fromJson(obj[QStringLiteral("grid")].toObject());
    const auto enabled = obj[QStringLiteral("enabledTypes")].toObject();
    for (auto it = enabled.begin(); it != enabled.end(); ++it)
        e.enabledTypes_[it.key().toInt()] = it.value().toBool();
    return e;
}

} // namespace laserapp
