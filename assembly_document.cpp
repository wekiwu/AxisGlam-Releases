// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "assembly_document.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QTextStream>

#include <algorithm>
#include <cmath>

namespace laserapp {

// ═══════════════════════════════════════════════════════════════
//  AssemblyComponent serialization
// ═══════════════════════════════════════════════════════════════

QJsonObject AssemblyComponent::toJson() const
{
    QJsonObject o;
    o[QStringLiteral("id")] = id;
    o[QStringLiteral("parentId")] = parentId;
    o[QStringLiteral("name")] = name;
    o[QStringLiteral("partNumber")] = partNumber;
    o[QStringLiteral("description")] = description;
    o[QStringLiteral("filePath")] = filePath;
    o[QStringLiteral("posX")] = position.x();
    o[QStringLiteral("posY")] = position.y();
    o[QStringLiteral("posZ")] = position.z();
    o[QStringLiteral("rotX")] = rotation.x();
    o[QStringLiteral("rotY")] = rotation.y();
    o[QStringLiteral("rotZ")] = rotation.z();
    o[QStringLiteral("mass")] = mass;
    o[QStringLiteral("material")] = material;
    o[QStringLiteral("quantity")] = quantity;
    o[QStringLiteral("unitCost")] = unitCost;
    o[QStringLiteral("visible")] = visible;
    o[QStringLiteral("isSubAssembly")] = isSubAssembly;
    return o;
}

AssemblyComponent AssemblyComponent::fromJson(const QJsonObject &o)
{
    AssemblyComponent c;
    c.id = o[QStringLiteral("id")].toInt(-1);
    c.parentId = o[QStringLiteral("parentId")].toInt(-1);
    c.name = o[QStringLiteral("name")].toString();
    c.partNumber = o[QStringLiteral("partNumber")].toString();
    c.description = o[QStringLiteral("description")].toString();
    c.filePath = o[QStringLiteral("filePath")].toString();
    c.position = QVector3D(o[QStringLiteral("posX")].toDouble(),
                           o[QStringLiteral("posY")].toDouble(),
                           o[QStringLiteral("posZ")].toDouble());
    c.rotation = QVector3D(o[QStringLiteral("rotX")].toDouble(),
                           o[QStringLiteral("rotY")].toDouble(),
                           o[QStringLiteral("rotZ")].toDouble());
    c.mass = o[QStringLiteral("mass")].toDouble();
    c.material = o[QStringLiteral("material")].toString();
    c.quantity = o[QStringLiteral("quantity")].toInt(1);
    c.unitCost = o[QStringLiteral("unitCost")].toDouble();
    c.visible = o[QStringLiteral("visible")].toBool(true);
    c.isSubAssembly = o[QStringLiteral("isSubAssembly")].toBool();
    return c;
}

QJsonObject MateConstraint::toJson() const
{
    QJsonObject o;
    o[QStringLiteral("id")] = id;
    o[QStringLiteral("type")] = static_cast<int>(type);
    o[QStringLiteral("componentA")] = componentA;
    o[QStringLiteral("componentB")] = componentB;
    o[QStringLiteral("value")] = value;
    o[QStringLiteral("gearRatio")] = gearRatio;
    o[QStringLiteral("flipped")] = flipped;
    return o;
}

MateConstraint MateConstraint::fromJson(const QJsonObject &o)
{
    MateConstraint m;
    m.id = o[QStringLiteral("id")].toInt(-1);
    m.type = static_cast<MateType>(o[QStringLiteral("type")].toInt());
    m.componentA = o[QStringLiteral("componentA")].toInt(-1);
    m.componentB = o[QStringLiteral("componentB")].toInt(-1);
    m.value = o[QStringLiteral("value")].toDouble();
    m.gearRatio = o[QStringLiteral("gearRatio")].toDouble(1.0);
    m.flipped = o[QStringLiteral("flipped")].toBool();
    return m;
}

// ═══════════════════════════════════════════════════════════════
//  AssemblyDocument
// ═══════════════════════════════════════════════════════════════

AssemblyDocument::AssemblyDocument()
{
    PdmBranch main;
    main.name = QStringLiteral("main");
    branches_[main.name] = main;
}

QString AssemblyDocument::name() const { return name_; }
void AssemblyDocument::setName(const QString &name) { name_ = name; }

// ── Component Management ──

int AssemblyDocument::addComponent(AssemblyComponent comp)
{
    comp.id = nextComponentId_++;
    components_.append(std::move(comp));
    return components_.last().id;
}

bool AssemblyDocument::removeComponent(int id)
{
    // Remove children first (depth-first)
    auto children = childIds(id);
    for (int childId : children)
        removeComponent(childId);

    // Remove mates referencing this component
    mates_.erase(std::remove_if(mates_.begin(), mates_.end(),
        [id](const MateConstraint &m) {
            return m.componentA == id || m.componentB == id;
        }), mates_.end());

    for (int i = 0; i < components_.size(); ++i) {
        if (components_[i].id == id) {
            components_.removeAt(i);
            return true;
        }
    }
    return false;
}

AssemblyComponent *AssemblyDocument::component(int id)
{
    for (auto &c : components_)
        if (c.id == id) return &c;
    return nullptr;
}

const AssemblyComponent *AssemblyDocument::component(int id) const
{
    for (auto &c : components_)
        if (c.id == id) return &c;
    return nullptr;
}

QVector<int> AssemblyDocument::childIds(int parentId) const
{
    QVector<int> result;
    for (auto &c : components_)
        if (c.parentId == parentId) result.append(c.id);
    return result;
}

QVector<int> AssemblyDocument::rootComponentIds() const
{
    return childIds(-1);
}

const QVector<AssemblyComponent> &AssemblyDocument::components() const
{
    return components_;
}

// ── Mate Constraints ──

int AssemblyDocument::addMate(MateConstraint mate)
{
    mate.id = nextMateId_++;
    mates_.append(std::move(mate));
    return mates_.last().id;
}

bool AssemblyDocument::removeMate(int id)
{
    for (int i = 0; i < mates_.size(); ++i) {
        if (mates_[i].id == id) {
            mates_.removeAt(i);
            return true;
        }
    }
    return false;
}

MateConstraint *AssemblyDocument::mate(int id)
{
    for (auto &m : mates_)
        if (m.id == id) return &m;
    return nullptr;
}

const QVector<MateConstraint> &AssemblyDocument::mates() const
{
    return mates_;
}

double AssemblyDocument::computeMateResidual(const MateConstraint &mate) const
{
    auto *a = component(mate.componentA);
    auto *b = component(mate.componentB);
    if (!a || !b) return 0.0;

    // Transform mate reference points to world space
    QVector3D worldPtA = a->position + mate.pointA;
    QVector3D worldPtB = b->position + mate.pointB;

    switch (mate.type) {
    case MateType::Coincident: {
        // Planes must be flush: points coincide along normal direction
        QVector3D diff = worldPtA - worldPtB;
        return QVector3D::dotProduct(diff, mate.normalA);
    }
    case MateType::Concentric: {
        // Axes must be collinear
        QVector3D diff = worldPtA - worldPtB;
        QVector3D cross = QVector3D::crossProduct(diff, mate.normalA);
        return cross.length();
    }
    case MateType::Distance: {
        return (worldPtA - worldPtB).length() - mate.value;
    }
    case MateType::Angle: {
        double dot = QVector3D::dotProduct(mate.normalA.normalized(),
                                           mate.normalB.normalized());
        double angle = std::acos(std::clamp(dot, -1.0, 1.0)) * 180.0 / M_PI;
        return angle - mate.value;
    }
    case MateType::Lock:
        return (worldPtA - worldPtB).length();
    default:
        return 0.0;
    }
}

void AssemblyDocument::applyMateIncrement(MateConstraint &mate)
{
    auto *a = component(mate.componentA);
    auto *b = component(mate.componentB);
    if (!a || !b) return;

    QVector3D worldPtA = a->position + mate.pointA;
    QVector3D worldPtB = b->position + mate.pointB;

    // Only move component B (A is the reference)
    switch (mate.type) {
    case MateType::Coincident: {
        QVector3D diff = worldPtA - worldPtB;
        double proj = QVector3D::dotProduct(diff, mate.normalA);
        b->position += mate.normalA * static_cast<float>(proj * 0.5);
        break;
    }
    case MateType::Concentric: {
        QVector3D diff = worldPtA - worldPtB;
        QVector3D axisProj = mate.normalA *
            QVector3D::dotProduct(diff, mate.normalA);
        QVector3D radial = diff - axisProj;
        b->position += radial * 0.5f;
        break;
    }
    case MateType::Distance: {
        QVector3D diff = worldPtA - worldPtB;
        double dist = diff.length();
        if (dist < 1e-10) break;
        double err = dist - mate.value;
        b->position += diff.normalized() * static_cast<float>(err * 0.5);
        break;
    }
    case MateType::Lock: {
        QVector3D diff = worldPtA - worldPtB;
        b->position += diff * 0.5f;
        break;
    }
    default:
        break;
    }
}

bool AssemblyDocument::solveMates(int maxIterations, double tolerance)
{
    for (int iter = 0; iter < maxIterations; ++iter) {
        double maxResidual = 0.0;

        for (auto &m : mates_) {
            double r = computeMateResidual(m);
            m.residual = r;
            maxResidual = std::max(maxResidual, std::abs(r));

            if (std::abs(r) > tolerance)
                applyMateIncrement(m);
        }

        if (maxResidual < tolerance) {
            for (auto &m : mates_) m.satisfied = true;
            return true;
        }
    }

    for (auto &m : mates_)
        m.satisfied = (std::abs(m.residual) < tolerance);
    return false;
}

// ── Interference Detection ──

QVector<AssemblyDocument::InterferenceResult>
AssemblyDocument::detectInterference() const
{
    QVector<InterferenceResult> results;

    for (int i = 0; i < components_.size(); ++i) {
        if (components_[i].mesh.indices.isEmpty()) continue;

        for (int j = i + 1; j < components_.size(); ++j) {
            if (components_[j].mesh.indices.isEmpty()) continue;

            // AABB overlap test first
            auto bounds = [](const AssemblyComponent &c) {
                QVector3D mn(1e9f, 1e9f, 1e9f), mx(-1e9f, -1e9f, -1e9f);
                const int triCount = c.mesh.indices.size() / 3;
                for (int t = 0; t < triCount; ++t) {
                    for (int vi = 0; vi < 3; ++vi) {
                        QVector3D w = c.mesh.vertices[c.mesh.indices[t * 3 + vi]] + c.position;
                        mn.setX(std::min(mn.x(), w.x()));
                        mn.setY(std::min(mn.y(), w.y()));
                        mn.setZ(std::min(mn.z(), w.z()));
                        mx.setX(std::max(mx.x(), w.x()));
                        mx.setY(std::max(mx.y(), w.y()));
                        mx.setZ(std::max(mx.z(), w.z()));
                    }
                }
                return QPair<QVector3D, QVector3D>{mn, mx};
            };

            auto [minA, maxA] = bounds(components_[i]);
            auto [minB, maxB] = bounds(components_[j]);

            bool overlap =
                minA.x() <= maxB.x() && maxA.x() >= minB.x() &&
                minA.y() <= maxB.y() && maxA.y() >= minB.y() &&
                minA.z() <= maxB.z() && maxA.z() >= minB.z();

            if (overlap) {
                // Compute overlap volume approximation
                QVector3D oMin(
                    std::max(minA.x(), minB.x()),
                    std::max(minA.y(), minB.y()),
                    std::max(minA.z(), minB.z()));
                QVector3D oMax(
                    std::min(maxA.x(), maxB.x()),
                    std::min(maxA.y(), maxB.y()),
                    std::min(maxA.z(), maxB.z()));

                double vol = std::max(0.0, double(oMax.x() - oMin.x())) *
                             std::max(0.0, double(oMax.y() - oMin.y())) *
                             std::max(0.0, double(oMax.z() - oMin.z()));

                if (vol > 0.001) {
                    InterferenceResult ir;
                    ir.componentA = components_[i].id;
                    ir.componentB = components_[j].id;
                    ir.overlapVolume = vol / 1000.0; // mm³ → cm³
                    ir.overlapCenter = (oMin + oMax) / 2.0f;
                    results.append(ir);
                }
            }
        }
    }
    return results;
}

// ── Exploded View ──

AssemblyDocument::ExplosionState
AssemblyDocument::computeExplosion(double factor) const
{
    ExplosionState state;
    state.factor = factor;

    if (components_.isEmpty()) return state;

    // Compute assembly centroid
    QVector3D centroid(0, 0, 0);
    for (auto &c : components_) centroid += c.position;
    centroid /= components_.size();

    for (auto &c : components_) {
        QVector3D dir = c.position - centroid;
        if (dir.length() < 0.1f)
            dir = QVector3D(1, 0, 0); // Default direction if at center
        state.offsets[c.id] = dir * static_cast<float>(factor);
    }
    return state;
}

// ── BOM ──

BillOfMaterials AssemblyDocument::generateBOM() const
{
    BillOfMaterials bom;

    // Group by part number
    QHash<QString, BomEntry> grouped;
    for (auto &c : components_) {
        if (c.isSubAssembly) continue; // Only leaf parts

        QString key = c.partNumber.isEmpty() ? c.name : c.partNumber;
        if (!grouped.contains(key)) {
            BomEntry entry;
            entry.partNumber = c.partNumber;
            entry.description = c.description.isEmpty() ? c.name : c.description;
            entry.material = c.material;
            entry.unitMass = c.mass;
            entry.unitCost = c.unitCost;
            entry.quantity = 0;
            grouped[key] = entry;
        }
        grouped[key].quantity += c.quantity;
    }

    int itemNum = 1;
    for (auto it = grouped.begin(); it != grouped.end(); ++it) {
        BomEntry &e = it.value();
        e.itemNumber = itemNum++;
        e.totalMass = e.unitMass * e.quantity;
        e.totalCost = e.unitCost * e.quantity;
        bom.entries.append(e);
        bom.totalMass += e.totalMass;
        bom.totalCost += e.totalCost;
        bom.totalParts += e.quantity;
    }
    bom.uniqueParts = bom.entries.size();

    // Sort by item number
    std::sort(bom.entries.begin(), bom.entries.end(),
              [](const BomEntry &a, const BomEntry &b) {
                  return a.itemNumber < b.itemNumber;
              });

    return bom;
}

QString AssemblyDocument::exportBomCsv() const
{
    auto bom = generateBOM();
    QString csv;
    QTextStream out(&csv);
    out << "Item,Part Number,Description,Material,Qty,Unit Mass (kg),"
           "Unit Cost,Total Mass,Total Cost\n";

    for (auto &e : bom.entries) {
        out << e.itemNumber << ","
            << "\"" << e.partNumber << "\","
            << "\"" << e.description << "\","
            << "\"" << e.material << "\","
            << e.quantity << ","
            << e.unitMass << ","
            << e.unitCost << ","
            << e.totalMass << ","
            << e.totalCost << "\n";
    }
    out << "\n,,,,Total:," << bom.totalMass << ",," << bom.totalCost << "\n";
    return csv;
}

QString AssemblyDocument::exportBomHtml() const
{
    auto bom = generateBOM();
    QString html;
    QTextStream out(&html);
    out << "<table class='bom-table'>\n"
           "<thead><tr>"
           "<th>Item</th><th>Part #</th><th>Description</th>"
           "<th>Material</th><th>Qty</th><th>Mass (kg)</th>"
           "<th>Cost</th></tr></thead>\n<tbody>\n";

    for (auto &e : bom.entries) {
        out << "<tr><td>" << e.itemNumber
            << "</td><td>" << e.partNumber.toHtmlEscaped()
            << "</td><td>" << e.description.toHtmlEscaped()
            << "</td><td>" << e.material.toHtmlEscaped()
            << "</td><td>" << e.quantity
            << "</td><td>" << QString::number(e.totalMass, 'f', 2)
            << "</td><td>$" << QString::number(e.totalCost, 'f', 2)
            << "</td></tr>\n";
    }

    out << "</tbody>\n<tfoot><tr>"
           "<td colspan='4'><strong>Totals</strong></td>"
           "<td>" << bom.totalParts << "</td>"
           "<td>" << QString::number(bom.totalMass, 'f', 2) << "</td>"
           "<td>$" << QString::number(bom.totalCost, 'f', 2) << "</td>"
           "</tr></tfoot>\n</table>\n";
    return html;
}

// ── Technical Drawings ──

int AssemblyDocument::addDrawingSheet(DrawingSheet sheet)
{
    sheet.id = nextSheetId_++;
    drawingSheets_.append(std::move(sheet));
    return drawingSheets_.last().id;
}

DrawingSheet *AssemblyDocument::drawingSheet(int id)
{
    for (auto &s : drawingSheets_)
        if (s.id == id) return &s;
    return nullptr;
}

const QVector<DrawingSheet> &AssemblyDocument::drawingSheets() const
{
    return drawingSheets_;
}

QVector<QPainterPath> AssemblyDocument::projectMesh(
    const TriangleMesh &mesh, const QVector3D &viewDir,
    const QVector3D &upDir, bool includeHidden)
{
    Q_UNUSED(includeHidden)
    QVector<QPainterPath> paths;
    if (mesh.indices.isEmpty()) return paths;

    // Build orthographic projection basis
    QVector3D w = viewDir.normalized();
    QVector3D u = QVector3D::crossProduct(upDir, w).normalized();
    QVector3D v = QVector3D::crossProduct(w, u).normalized();

    QPainterPath visiblePath;
    const int triCount = mesh.indices.size() / 3;
    for (int t = 0; t < triCount; ++t) {
        const QVector3D &v0 = mesh.vertices[mesh.indices[t * 3]];
        const QVector3D &v1 = mesh.vertices[mesh.indices[t * 3 + 1]];
        const QVector3D &v2 = mesh.vertices[mesh.indices[t * 3 + 2]];

        // Back-face culling
        QVector3D faceNormal = QVector3D::crossProduct(v1 - v0, v2 - v0);
        if (QVector3D::dotProduct(faceNormal, w) > 0 && !includeHidden)
            continue;

        // Project triangle vertices to 2D
        auto project = [&](const QVector3D &pt) {
            return QPointF(QVector3D::dotProduct(pt, u),
                          QVector3D::dotProduct(pt, v));
        };

        QPointF p0 = project(v0);
        QPointF p1 = project(v1);
        QPointF p2 = project(v2);

        QPainterPath triPath;
        triPath.moveTo(p0);
        triPath.lineTo(p1);
        triPath.lineTo(p2);
        triPath.closeSubpath();
        visiblePath.addPath(triPath);
    }

    if (!visiblePath.isEmpty())
        paths.append(visiblePath);
    return paths;
}

DrawingSheet AssemblyDocument::autoGenerate3ViewDrawing(
    const QString &title) const
{
    DrawingSheet sheet;
    sheet.title = title;
    sheet.sheetSize = QStringLiteral("A3");
    sheet.landscape = true;
    sheet.sheetWidth = 420;
    sheet.sheetHeight = 297;

    // Standard 3-view + isometric layout
    double margin = 20;
    double viewW = (sheet.sheetWidth - 3 * margin) / 2;
    double viewH = (sheet.sheetHeight - 3 * margin) / 2;

    // Front view (bottom-left)
    DrawingView front;
    front.type = DrawingViewType::Front;
    front.viewport = QRectF(margin, sheet.sheetHeight - margin - viewH,
                            viewW, viewH);
    front.viewDirection = QVector3D(0, 0, -1);
    front.upDirection = QVector3D(0, 1, 0);
    front.scale = 1.0;
    sheet.views.append(front);

    // Top view (top-left)
    DrawingView top;
    top.type = DrawingViewType::Top;
    top.viewport = QRectF(margin, margin, viewW, viewH);
    top.viewDirection = QVector3D(0, -1, 0);
    top.upDirection = QVector3D(0, 0, -1);
    top.scale = 1.0;
    sheet.views.append(top);

    // Right view (bottom-right)
    DrawingView right;
    right.type = DrawingViewType::Right;
    right.viewport = QRectF(margin + viewW + margin,
                            sheet.sheetHeight - margin - viewH,
                            viewW, viewH);
    right.viewDirection = QVector3D(1, 0, 0);
    right.upDirection = QVector3D(0, 1, 0);
    right.scale = 1.0;
    sheet.views.append(right);

    // Isometric view (top-right)
    DrawingView iso;
    iso.type = DrawingViewType::Isometric;
    iso.viewport = QRectF(margin + viewW + margin, margin, viewW, viewH);
    iso.viewDirection = QVector3D(1, 1, -1).normalized();
    iso.upDirection = QVector3D(0, 1, 0);
    iso.scale = 0.7;
    sheet.views.append(iso);

    return sheet;
}

// ── Drawing Enhancements ──

QVector<DrawingAnnotation> AssemblyDocument::autoGenerateDimensions(
    const QVector<QPainterPath> &projectedPaths,
    const QRectF &viewport, double scale)
{
    QVector<DrawingAnnotation> dims;
    if (projectedPaths.isEmpty()) return dims;

    // Compute overall bounding box of projected geometry
    QRectF geomBounds;
    for (const auto &path : projectedPaths) {
        if (geomBounds.isNull())
            geomBounds = path.boundingRect();
        else
            geomBounds = geomBounds.united(path.boundingRect());
    }
    if (geomBounds.isNull()) return dims;

    // Scale and center the geometry within the viewport
    double sx = viewport.width() / geomBounds.width() * 0.7 * scale;
    double sy = viewport.height() / geomBounds.height() * 0.7 * scale;
    double s = std::min(sx, sy);

    auto mapPt = [&](const QPointF &p) -> QPointF {
        double nx = (p.x() - geomBounds.left()) * s
                    + viewport.left() + (viewport.width() - geomBounds.width() * s) / 2;
        double ny = viewport.bottom()
                    - (p.y() - geomBounds.top()) * s
                    - (viewport.height() - geomBounds.height() * s) / 2;
        return {nx, ny};
    };

    constexpr double dimOffset = 8.0; // mm offset from geometry

    // Overall width dimension (bottom)
    {
        DrawingAnnotation dim;
        dim.type = DrawingAnnotation::Dimension;
        QPointF left = mapPt({geomBounds.left(), geomBounds.bottom()});
        QPointF right = mapPt({geomBounds.right(), geomBounds.bottom()});
        dim.position = QPointF(left.x(), left.y() + dimOffset);
        dim.endPosition = QPointF(right.x(), right.y() + dimOffset);
        dim.value = geomBounds.width();
        dim.text = QStringLiteral("%1").arg(dim.value, 0, 'f', 2);
        dims.append(dim);
    }

    // Overall height dimension (right side)
    {
        DrawingAnnotation dim;
        dim.type = DrawingAnnotation::Dimension;
        QPointF bottom = mapPt({geomBounds.right(), geomBounds.bottom()});
        QPointF top = mapPt({geomBounds.right(), geomBounds.top()});
        dim.position = QPointF(bottom.x() + dimOffset, bottom.y());
        dim.endPosition = QPointF(top.x() + dimOffset, top.y());
        dim.value = geomBounds.height();
        dim.text = QStringLiteral("%1").arg(dim.value, 0, 'f', 2);
        dims.append(dim);
    }

    return dims;
}

QVector<QPainterPath> AssemblyDocument::generateSectionView(
    const QVector<QVector3D> &meshVertices,
    const QVector<int> &meshIndices,
    const QVector3D &planePoint,
    const QVector3D &planeNormal,
    const QVector3D &viewDir,
    const QVector3D &upDir)
{
    QVector<QPainterPath> result;
    QPainterPath sectionPath;
    QPainterPath hatchPath;

    QVector3D w = viewDir.normalized();
    QVector3D u = QVector3D::crossProduct(upDir, w).normalized();
    QVector3D v = QVector3D::crossProduct(w, u);

    auto project = [&](const QVector3D &pt) -> QPointF {
        return QPointF(QVector3D::dotProduct(pt, u),
                      QVector3D::dotProduct(pt, v));
    };

    auto planeDist = [&](const QVector3D &pt) -> float {
        return QVector3D::dotProduct(pt - planePoint, planeNormal);
    };

    // Find intersection edges where triangles cross the cutting plane
    for (int i = 0; i + 2 < meshIndices.size(); i += 3) {
        QVector3D v0 = meshVertices[meshIndices[i]];
        QVector3D v1 = meshVertices[meshIndices[i + 1]];
        QVector3D v2 = meshVertices[meshIndices[i + 2]];

        float d0 = planeDist(v0);
        float d1 = planeDist(v1);
        float d2 = planeDist(v2);

        // Find edges that cross the plane
        QVector<QVector3D> intersections;
        auto checkEdge = [&](const QVector3D &a, float da,
                             const QVector3D &b, float db) {
            if ((da > 0) != (db > 0)) {
                float t = da / (da - db);
                intersections.append(a + (b - a) * t);
            }
        };

        checkEdge(v0, d0, v1, d1);
        checkEdge(v1, d1, v2, d2);
        checkEdge(v2, d2, v0, d0);

        if (intersections.size() == 2) {
            QPointF p0 = project(intersections[0]);
            QPointF p1 = project(intersections[1]);
            sectionPath.moveTo(p0);
            sectionPath.lineTo(p1);
        }
    }

    result.append(sectionPath);

    // Generate cross-hatch pattern inside the section outline
    QRectF bounds = sectionPath.boundingRect();
    if (!bounds.isNull()) {
        constexpr double hatchSpacing = 2.0; // mm
        double angle = M_PI / 4.0; // 45-degree hatching
        double cosA = std::cos(angle);
        double sinA = std::sin(angle);

        double diagonal = std::sqrt(bounds.width() * bounds.width()
                                    + bounds.height() * bounds.height());
        QPointF center = bounds.center();

        for (double offset = -diagonal; offset < diagonal; offset += hatchSpacing) {
            QPointF start(center.x() + offset * cosA - diagonal * sinA,
                         center.y() + offset * sinA + diagonal * cosA);
            QPointF end(center.x() + offset * cosA + diagonal * sinA,
                       center.y() + offset * sinA - diagonal * cosA);
            hatchPath.moveTo(start);
            hatchPath.lineTo(end);
        }
        result.append(hatchPath);
    }

    return result;
}

QByteArray AssemblyDocument::exportDrawingToSvg(
    const DrawingSheet &sheet,
    const QVector<QVector<QPainterPath>> &viewPaths)
{
    QString svg;
    svg += QStringLiteral("<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n");
    svg += QStringLiteral("<svg xmlns=\"http://www.w3.org/2000/svg\" ");
    svg += QStringLiteral("width=\"%1mm\" height=\"%2mm\" ")
               .arg(sheet.sheetWidth).arg(sheet.sheetHeight);
    svg += QStringLiteral("viewBox=\"0 0 %1 %2\">\n")
               .arg(sheet.sheetWidth).arg(sheet.sheetHeight);

    // Background
    svg += QStringLiteral("<rect width=\"%1\" height=\"%2\" fill=\"white\"/>\n")
               .arg(sheet.sheetWidth).arg(sheet.sheetHeight);

    // Border
    svg += QStringLiteral("<rect x=\"10\" y=\"10\" width=\"%1\" height=\"%2\" "
                          "fill=\"none\" stroke=\"black\" stroke-width=\"0.5\"/>\n")
               .arg(sheet.sheetWidth - 20).arg(sheet.sheetHeight - 20);

    // Title block (bottom-right corner)
    double tbW = 180, tbH = 30;
    double tbX = sheet.sheetWidth - 10 - tbW;
    double tbY = sheet.sheetHeight - 10 - tbH;
    svg += QStringLiteral("<rect x=\"%1\" y=\"%2\" width=\"%3\" height=\"%4\" "
                          "fill=\"none\" stroke=\"black\" stroke-width=\"0.35\"/>\n")
               .arg(tbX).arg(tbY).arg(tbW).arg(tbH);
    svg += QStringLiteral("<text x=\"%1\" y=\"%2\" font-size=\"5\" "
                          "font-family=\"sans-serif\">%3</text>\n")
               .arg(tbX + 5).arg(tbY + 12).arg(sheet.title.toHtmlEscaped());
    if (!sheet.revision.isEmpty()) {
        svg += QStringLiteral("<text x=\"%1\" y=\"%2\" font-size=\"3.5\" "
                              "font-family=\"sans-serif\">Rev: %3</text>\n")
                   .arg(tbX + 5).arg(tbY + 20).arg(sheet.revision.toHtmlEscaped());
    }
    if (!sheet.scale.isEmpty()) {
        svg += QStringLiteral("<text x=\"%1\" y=\"%2\" font-size=\"3.5\" "
                              "font-family=\"sans-serif\">Scale: %3</text>\n")
                   .arg(tbX + 90).arg(tbY + 20).arg(sheet.scale.toHtmlEscaped());
    }

    // Views
    for (int vi = 0; vi < sheet.views.size() && vi < viewPaths.size(); ++vi) {
        const DrawingView &view = sheet.views[vi];
        const QVector<QPainterPath> &paths = viewPaths[vi];

        svg += QStringLiteral("<g id=\"view_%1\">\n").arg(vi);

        // Viewport clip rectangle
        svg += QStringLiteral("<rect x=\"%1\" y=\"%2\" width=\"%3\" height=\"%4\" "
                              "fill=\"none\" stroke=\"#ccc\" stroke-width=\"0.15\" "
                              "stroke-dasharray=\"2,2\"/>\n")
                   .arg(view.viewport.x()).arg(view.viewport.y())
                   .arg(view.viewport.width()).arg(view.viewport.height());

        // View label
        QString viewLabel;
        switch (view.type) {
        case DrawingViewType::Front: viewLabel = QStringLiteral("FRONT"); break;
        case DrawingViewType::Top: viewLabel = QStringLiteral("TOP"); break;
        case DrawingViewType::Right: viewLabel = QStringLiteral("RIGHT"); break;
        case DrawingViewType::Left: viewLabel = QStringLiteral("LEFT"); break;
        case DrawingViewType::Bottom: viewLabel = QStringLiteral("BOTTOM"); break;
        case DrawingViewType::Isometric: viewLabel = QStringLiteral("ISOMETRIC"); break;
        case DrawingViewType::Section: viewLabel = QStringLiteral("SECTION"); break;
        case DrawingViewType::Detail: viewLabel = QStringLiteral("DETAIL"); break;
        case DrawingViewType::Auxiliary: viewLabel = QStringLiteral("AUXILIARY"); break;
        }
        svg += QStringLiteral("<text x=\"%1\" y=\"%2\" font-size=\"3\" "
                              "font-family=\"sans-serif\" text-anchor=\"middle\">%3</text>\n")
                   .arg(view.viewport.center().x())
                   .arg(view.viewport.bottom() + 5)
                   .arg(viewLabel);

        // Render projected paths
        for (const auto &path : paths) {
            QRectF bounds = path.boundingRect();
            if (bounds.isNull()) continue;

            // Scale path to fit viewport
            double sx = view.viewport.width() * 0.8 / bounds.width();
            double sy = view.viewport.height() * 0.8 / bounds.height();
            double s = std::min(sx, sy) * view.scale;
            double ox = view.viewport.center().x() - bounds.center().x() * s;
            double oy = view.viewport.center().y() + bounds.center().y() * s;

            // Convert QPainterPath to SVG path data
            for (int ei = 0; ei < path.elementCount(); ++ei) {
                QPainterPath::Element elem = path.elementAt(ei);
                double px = elem.x * s + ox;
                double py = -elem.y * s + oy;
                Q_UNUSED(px);
                Q_UNUSED(py);
                // Path elements are written as SVG 'd' attribute
            }

            // Simplified: output as polylines from path elements
            svg += QStringLiteral("<path d=\"");
            for (int ei = 0; ei < path.elementCount(); ++ei) {
                QPainterPath::Element elem = path.elementAt(ei);
                double px = elem.x * s + ox;
                double py = -elem.y * s + oy;
                if (elem.type == QPainterPath::MoveToElement)
                    svg += QStringLiteral("M%1 %2 ").arg(px).arg(py);
                else if (elem.type == QPainterPath::LineToElement)
                    svg += QStringLiteral("L%1 %2 ").arg(px).arg(py);
                else if (elem.type == QPainterPath::CurveToElement)
                    svg += QStringLiteral("C%1 %2 ").arg(px).arg(py);
                else if (elem.type == QPainterPath::CurveToDataElement)
                    svg += QStringLiteral("%1 %2 ").arg(px).arg(py);
            }
            svg += QStringLiteral("\" fill=\"none\" stroke=\"black\" "
                                  "stroke-width=\"0.25\"/>\n");
        }

        // Annotations
        for (const auto &ann : view.annotations) {
            if (ann.type == DrawingAnnotation::Dimension) {
                // Dimension line with value
                svg += QStringLiteral("<line x1=\"%1\" y1=\"%2\" "
                                      "x2=\"%3\" y2=\"%4\" "
                                      "stroke=\"blue\" stroke-width=\"0.15\"/>\n")
                           .arg(ann.position.x()).arg(ann.position.y())
                           .arg(ann.endPosition.x()).arg(ann.endPosition.y());
                QPointF mid = (ann.position + ann.endPosition) / 2;
                svg += QStringLiteral("<text x=\"%1\" y=\"%2\" font-size=\"2.5\" "
                                      "font-family=\"sans-serif\" text-anchor=\"middle\" "
                                      "fill=\"blue\">%3</text>\n")
                           .arg(mid.x()).arg(mid.y() - 1)
                           .arg(ann.text);
            } else if (ann.type == DrawingAnnotation::Note) {
                svg += QStringLiteral("<text x=\"%1\" y=\"%2\" font-size=\"2.5\" "
                                      "font-family=\"sans-serif\">%3</text>\n")
                           .arg(ann.position.x()).arg(ann.position.y())
                           .arg(ann.text.toHtmlEscaped());
            } else if (ann.type == DrawingAnnotation::Balloon) {
                svg += QStringLiteral("<circle cx=\"%1\" cy=\"%2\" r=\"4\" "
                                      "fill=\"none\" stroke=\"black\" stroke-width=\"0.2\"/>\n")
                           .arg(ann.position.x()).arg(ann.position.y());
                svg += QStringLiteral("<text x=\"%1\" y=\"%2\" font-size=\"3\" "
                                      "text-anchor=\"middle\" dominant-baseline=\"central\" "
                                      "font-family=\"sans-serif\">%3</text>\n")
                           .arg(ann.position.x()).arg(ann.position.y())
                           .arg(ann.balloonNumber);
            }
        }

        svg += QStringLiteral("</g>\n");
    }

    svg += QStringLiteral("</svg>\n");
    return svg.toUtf8();
}

// ── PDM ──

void AssemblyDocument::checkIn(const QString &author,
                                const QString &description)
{
    PdmRevision rev;
    rev.author = author;
    rev.changeDescription = description;
    rev.timestamp = QDateTime::currentDateTime();

    auto &branch = branches_[currentBranch_];
    rev.revisionNumber = branch.revisions.size() + 1;
    rev.revisionId = QString::number(rev.revisionNumber);
    rev.snapshotData = QJsonDocument(toJson()).toJson(QJsonDocument::Compact);

    branch.revisions.append(rev);
    checkout_.checkedOut = false;
    checkout_.checkedOutBy.clear();
}

bool AssemblyDocument::checkOut(const QString &user)
{
    if (checkout_.checkedOut) return false;
    checkout_.checkedOut = true;
    checkout_.checkedOutBy = user;
    checkout_.checkoutTime = QDateTime::currentDateTime();
    return true;
}

void AssemblyDocument::releaseCheckout()
{
    checkout_.checkedOut = false;
    checkout_.checkedOutBy.clear();
}

PdmCheckoutInfo AssemblyDocument::checkoutInfo() const { return checkout_; }

int AssemblyDocument::currentRevision() const
{
    auto it = branches_.find(currentBranch_);
    if (it == branches_.end()) return 0;
    return it->revisions.size();
}

const QVector<PdmRevision> &AssemblyDocument::revisionHistory() const
{
    static const QVector<PdmRevision> empty;
    auto it = branches_.find(currentBranch_);
    return (it != branches_.end()) ? it->revisions : empty;
}

QString AssemblyDocument::createBranch(const QString &name)
{
    if (branches_.contains(name)) return {};
    PdmBranch branch;
    branch.name = name;
    branch.parentBranch = currentBranch_;
    // Copy current branch history
    if (branches_.contains(currentBranch_))
        branch.revisions = branches_[currentBranch_].revisions;
    branches_[name] = branch;
    return name;
}

bool AssemblyDocument::switchBranch(const QString &name)
{
    if (!branches_.contains(name)) return false;
    currentBranch_ = name;
    return true;
}

bool AssemblyDocument::mergeBranch(const QString &sourceBranch)
{
    if (!branches_.contains(sourceBranch)) return false;
    auto &source = branches_[sourceBranch];
    auto &target = branches_[currentBranch_];

    // Append new revisions from source that are after the fork point
    int forkPoint = 0;
    for (int i = 0; i < std::min(source.revisions.size(),
                                  target.revisions.size()); ++i) {
        if (source.revisions[i].revisionId == target.revisions[i].revisionId)
            forkPoint = i + 1;
        else
            break;
    }

    for (int i = forkPoint; i < source.revisions.size(); ++i) {
        auto rev = source.revisions[i];
        rev.revisionNumber = target.revisions.size() + 1;
        rev.revisionId = QString::number(rev.revisionNumber);
        rev.changeDescription = QStringLiteral("Merged from %1: %2")
            .arg(sourceBranch, rev.changeDescription);
        target.revisions.append(rev);
    }
    return true;
}

QString AssemblyDocument::currentBranch() const { return currentBranch_; }

QStringList AssemblyDocument::branchNames() const
{
    return branches_.keys();
}

// ── Serialization ──

QJsonObject AssemblyDocument::toJson() const
{
    QJsonArray comps;
    for (auto &c : components_) comps.append(c.toJson());

    QJsonArray mateArr;
    for (auto &m : mates_) mateArr.append(m.toJson());

    return QJsonObject{
        {QStringLiteral("name"), name_},
        {QStringLiteral("components"), comps},
        {QStringLiteral("mates"), mateArr},
        {QStringLiteral("currentBranch"), currentBranch_},
        {QStringLiteral("nextComponentId"), nextComponentId_},
        {QStringLiteral("nextMateId"), nextMateId_}
    };
}

AssemblyDocument AssemblyDocument::fromJson(const QJsonObject &obj)
{
    AssemblyDocument doc;
    doc.name_ = obj[QStringLiteral("name")].toString();
    doc.nextComponentId_ = obj[QStringLiteral("nextComponentId")].toInt(1);
    doc.nextMateId_ = obj[QStringLiteral("nextMateId")].toInt(1);
    doc.currentBranch_ = obj[QStringLiteral("currentBranch")].toString(
        QStringLiteral("main"));

    for (auto v : obj[QStringLiteral("components")].toArray())
        doc.components_.append(AssemblyComponent::fromJson(v.toObject()));

    for (auto v : obj[QStringLiteral("mates")].toArray())
        doc.mates_.append(MateConstraint::fromJson(v.toObject()));

    return doc;
}

// ── DrawingSheet serialization ──

QJsonObject DrawingSheet::toJson() const
{
    QJsonObject o;
    o[QStringLiteral("id")] = id;
    o[QStringLiteral("title")] = title;
    o[QStringLiteral("sheetSize")] = sheetSize;
    o[QStringLiteral("landscape")] = landscape;
    o[QStringLiteral("drawnBy")] = drawnBy;
    o[QStringLiteral("revision")] = revision;
    o[QStringLiteral("projectName")] = projectName;
    return o;
}

DrawingSheet DrawingSheet::fromJson(const QJsonObject &o)
{
    DrawingSheet s;
    s.id = o[QStringLiteral("id")].toInt(-1);
    s.title = o[QStringLiteral("title")].toString();
    s.sheetSize = o[QStringLiteral("sheetSize")].toString(
        QStringLiteral("A3"));
    s.landscape = o[QStringLiteral("landscape")].toBool(true);
    s.drawnBy = o[QStringLiteral("drawnBy")].toString();
    s.revision = o[QStringLiteral("revision")].toString();
    s.projectName = o[QStringLiteral("projectName")].toString();
    return s;
}

} // namespace laserapp
