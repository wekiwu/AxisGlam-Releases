// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "design_3d_dialog.h"


#include "mesh_ops.h"
#include "mesh_import.h"
#include "gl_3d_preview.h"

#include <QTreeWidget>
#include <QDoubleSpinBox>
#include <QSpinBox>
#include <QComboBox>
#include <QLabel>
#include <QFileDialog>
#include <QMessageBox>
#include <QDataStream>
#include <QFile>
#include <QDir>

namespace laserapp {

// ═══════════════════════════════════════════════════════════════════
// Constructor / Destructor
// ═══════════════════════════════════════════════════════════════════

Design3dDialog::Design3dDialog(QWidget *parent)
    : QDialog(parent)
{
    buildUi();
}

Design3dDialog::~Design3dDialog() = default;

// ═══════════════════════════════════════════════════════════════════
// Primitive creation slots
// ═══════════════════════════════════════════════════════════════════

void Design3dDialog::addBox()
{
    SceneObject obj;
    obj.primitiveType = QStringLiteral("box");
    obj.paramA = primParamA_->value(); // width
    obj.paramB = primParamB_->value(); // depth
    obj.paramC = primParamC_->value(); // height
    obj.originalMesh = mesh_ops::createBox(
        QVector3D(static_cast<float>(obj.paramA),
                  static_cast<float>(obj.paramB),
                  static_cast<float>(obj.paramC)));
    obj.name = QStringLiteral("Box %1").arg(++nameCounter_);
    addObject(std::move(obj));
}

void Design3dDialog::addCylinder()
{
    SceneObject obj;
    obj.primitiveType = QStringLiteral("cylinder");
    obj.paramA = primParamA_->value(); // height
    obj.paramB = primParamB_->value(); // radius
    obj.segments = primSegments_->value();
    obj.originalMesh = mesh_ops::createCylinder(obj.paramA, obj.paramB, obj.segments);
    obj.name = QStringLiteral("Cylinder %1").arg(++nameCounter_);
    addObject(std::move(obj));
}

void Design3dDialog::addSphere()
{
    SceneObject obj;
    obj.primitiveType = QStringLiteral("sphere");
    obj.paramA = primParamA_->value(); // radius
    obj.segments = primSegments_->value();
    obj.originalMesh = mesh_ops::createSphere(obj.paramA, obj.segments);
    obj.name = QStringLiteral("Sphere %1").arg(++nameCounter_);
    addObject(std::move(obj));
}

void Design3dDialog::addCone()
{
    SceneObject obj;
    obj.primitiveType = QStringLiteral("cone");
    obj.paramA = primParamA_->value(); // height
    obj.paramB = primParamB_->value(); // bottom radius
    obj.paramC = primParamC_->value(); // top radius
    obj.segments = primSegments_->value();
    obj.originalMesh = mesh_ops::createCone(obj.paramA, obj.paramB, obj.paramC, obj.segments);
    obj.name = QStringLiteral("Cone %1").arg(++nameCounter_);
    addObject(std::move(obj));
}

void Design3dDialog::addTorus()
{
    SceneObject obj;
    obj.primitiveType = QStringLiteral("torus");
    obj.paramA = primParamA_->value(); // major radius
    obj.paramB = primParamB_->value(); // minor radius
    obj.segments = primSegments_->value();
    obj.originalMesh = mesh_ops::createTorus(obj.paramA, obj.paramB, obj.segments, obj.segments / 2);
    obj.name = QStringLiteral("Torus %1").arg(++nameCounter_);
    addObject(std::move(obj));
}

void Design3dDialog::importMesh()
{
    const QString path = QFileDialog::getOpenFileName(
        this, QStringLiteral("Import 3D Model"),
        QString(),
        QStringLiteral("3D Models (*.stl *.obj);;All Files (*)"));
    if (path.isEmpty())
        return;

    auto result = loadMeshFromFile(path);
    if (!result.ok()) {
        QMessageBox::warning(this, QStringLiteral("Import Error"), result.error);
        return;
    }

    SceneObject obj;
    obj.primitiveType = QStringLiteral("imported");
    obj.originalMesh = std::move(result.mesh);
    obj.name = QStringLiteral("Import %1").arg(++nameCounter_);
    if (!result.warning.isEmpty())
        infoLabel_->setText(result.warning);
    addObject(std::move(obj));
}

// ═══════════════════════════════════════════════════════════════════
// Object management
// ═══════════════════════════════════════════════════════════════════

void Design3dDialog::deleteSelected()
{
    auto sel = selectedIndices();
    if (sel.isEmpty())
        return;

    // Remove from back to front to keep indices valid
    std::sort(sel.begin(), sel.end(), std::greater<int>());
    for (int idx : sel)
        objects_.remove(idx);

    // Rebuild tree
    objectTree_->clear();
    for (int i = 0; i < objects_.size(); ++i) {
        auto *item = new QTreeWidgetItem(objectTree_);
        item->setText(0, objects_[i].name);
        item->setText(1, objects_[i].primitiveType);
        item->setData(0, Qt::UserRole, i);
    }
    rebuildPreview();
}

void Design3dDialog::duplicateSelected()
{
    int idx = selectedIndex();
    if (idx < 0)
        return;

    SceneObject copy = objects_[idx];
    copy.name = QStringLiteral("%1 Copy").arg(copy.name);
    // Offset slightly so it's visible
    copy.position += QVector3D(5, 5, 0);
    applyTransformToObject(copy);
    addObject(std::move(copy));
}

// ═══════════════════════════════════════════════════════════════════
// Boolean operations
// ═══════════════════════════════════════════════════════════════════

void Design3dDialog::boolUnion()
{
    auto sel = selectedIndices();
    if (sel.size() != 2) {
        QMessageBox::information(this, QStringLiteral("Boolean Union"),
                                 QStringLiteral("Select exactly 2 objects in the Scene tab."));
        return;
    }
    const auto &a = objects_[sel[0]];
    const auto &b = objects_[sel[1]];
    auto result = mesh_ops::meshUnion(a.transformedMesh, b.transformedMesh);
    if (!result.isValid()) {
        QMessageBox::warning(this, QStringLiteral("Boolean Error"),
                             QStringLiteral("Union operation failed."));
        return;
    }

    SceneObject obj;
    obj.primitiveType = QStringLiteral("boolean");
    obj.originalMesh = std::move(result);
    obj.transformedMesh = obj.originalMesh;
    obj.name = QStringLiteral("Union %1").arg(++nameCounter_);

    // Remove sources (back to front)
    int hi = std::max(sel[0], sel[1]);
    int lo = std::min(sel[0], sel[1]);
    objects_.remove(hi);
    objects_.remove(lo);
    addObject(std::move(obj));
}

void Design3dDialog::boolDifference()
{
    auto sel = selectedIndices();
    if (sel.size() != 2) {
        QMessageBox::information(this, QStringLiteral("Boolean Difference"),
                                 QStringLiteral("Select exactly 2 objects.\nFirst = A, Second = B.\nResult = A − B."));
        return;
    }
    const auto &a = objects_[sel[0]];
    const auto &b = objects_[sel[1]];
    auto result = mesh_ops::meshDifference(a.transformedMesh, b.transformedMesh);
    if (!result.isValid()) {
        QMessageBox::warning(this, QStringLiteral("Boolean Error"),
                             QStringLiteral("Difference operation failed."));
        return;
    }

    SceneObject obj;
    obj.primitiveType = QStringLiteral("boolean");
    obj.originalMesh = std::move(result);
    obj.transformedMesh = obj.originalMesh;
    obj.name = QStringLiteral("Diff %1").arg(++nameCounter_);

    int hi = std::max(sel[0], sel[1]);
    int lo = std::min(sel[0], sel[1]);
    objects_.remove(hi);
    objects_.remove(lo);
    addObject(std::move(obj));
}

void Design3dDialog::boolIntersection()
{
    auto sel = selectedIndices();
    if (sel.size() != 2) {
        QMessageBox::information(this, QStringLiteral("Boolean Intersection"),
                                 QStringLiteral("Select exactly 2 objects."));
        return;
    }
    const auto &a = objects_[sel[0]];
    const auto &b = objects_[sel[1]];
    auto result = mesh_ops::meshIntersection(a.transformedMesh, b.transformedMesh);
    if (!result.isValid()) {
        QMessageBox::warning(this, QStringLiteral("Boolean Error"),
                             QStringLiteral("Intersection operation failed."));
        return;
    }

    SceneObject obj;
    obj.primitiveType = QStringLiteral("boolean");
    obj.originalMesh = std::move(result);
    obj.transformedMesh = obj.originalMesh;
    obj.name = QStringLiteral("Isect %1").arg(++nameCounter_);

    int hi = std::max(sel[0], sel[1]);
    int lo = std::min(sel[0], sel[1]);
    objects_.remove(hi);
    objects_.remove(lo);
    addObject(std::move(obj));
}

// ═══════════════════════════════════════════════════════════════════
// Selection & transform
// ═══════════════════════════════════════════════════════════════════

void Design3dDialog::onSelectionChanged()
{
    updateTransformUi();
}

void Design3dDialog::onTransformChanged()
{
    if (blockTransformSignals_)
        return;

    int idx = selectedIndex();
    if (idx < 0)
        return;

    auto &obj = objects_[idx];
    obj.position = QVector3D(
        static_cast<float>(posX_->value()),
        static_cast<float>(posY_->value()),
        static_cast<float>(posZ_->value()));
    obj.rotation = QVector3D(
        static_cast<float>(rotX_->value()),
        static_cast<float>(rotY_->value()),
        static_cast<float>(rotZ_->value()));
    obj.scaleFactors = QVector3D(
        static_cast<float>(sclX_->value()),
        static_cast<float>(sclY_->value()),
        static_cast<float>(sclZ_->value()));

    applyTransformToObject(obj);
    rebuildPreview();
}

void Design3dDialog::onPrimitiveParamChanged()
{
    // Reserved for live-update of primitive parameters
}

void Design3dDialog::updateTransformUi()
{
    int idx = selectedIndex();
    blockTransformSignals_ = true;
    if (idx >= 0) {
        const auto &obj = objects_[idx];
        posX_->setValue(static_cast<double>(obj.position.x()));
        posY_->setValue(static_cast<double>(obj.position.y()));
        posZ_->setValue(static_cast<double>(obj.position.z()));
        rotX_->setValue(static_cast<double>(obj.rotation.x()));
        rotY_->setValue(static_cast<double>(obj.rotation.y()));
        rotZ_->setValue(static_cast<double>(obj.rotation.z()));
        sclX_->setValue(static_cast<double>(obj.scaleFactors.x()));
        sclY_->setValue(static_cast<double>(obj.scaleFactors.y()));
        sclZ_->setValue(static_cast<double>(obj.scaleFactors.z()));

        // Update info
        QVector3D bmin, bmax;
        mesh_ops::boundingBox(obj.transformedMesh, bmin, bmax);
        const auto sz = bmax - bmin;
        infoLabel_->setText(QStringLiteral("%1: %2 tris • %3 × %4 × %5 mm")
                                .arg(obj.name)
                                .arg(obj.transformedMesh.triangleCount())
                                .arg(static_cast<double>(sz.x()), 0, 'f', 1)
                                .arg(static_cast<double>(sz.y()), 0, 'f', 1)
                                .arg(static_cast<double>(sz.z()), 0, 'f', 1));
    } else {
        posX_->setValue(0); posY_->setValue(0); posZ_->setValue(0);
        rotX_->setValue(0); rotY_->setValue(0); rotZ_->setValue(0);
        sclX_->setValue(1); sclY_->setValue(1); sclZ_->setValue(1);
        infoLabel_->setText(QStringLiteral("%1 object(s) in scene").arg(objects_.size()));
    }
    blockTransformSignals_ = false;
}

// ═══════════════════════════════════════════════════════════════════
// Export
// ═══════════════════════════════════════════════════════════════════

void Design3dDialog::exportStl()
{
    if (objects_.isEmpty()) {
        QMessageBox::information(this, QStringLiteral("Export"),
                                 QStringLiteral("No objects to export."));
        return;
    }

    const QString path = QFileDialog::getSaveFileName(
        this, QStringLiteral("Export STL"),
        QStringLiteral("design.stl"),
        QStringLiteral("STL Files (*.stl)"));
    if (path.isEmpty())
        return;

    TriangleMesh merged = mergeAllObjects();
    if (!merged.isValid()) {
        QMessageBox::warning(this, QStringLiteral("Export Error"),
                             QStringLiteral("Failed to merge objects."));
        return;
    }

    // Write binary STL
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        QMessageBox::warning(this, QStringLiteral("Export Error"),
                             QStringLiteral("Cannot write file: %1").arg(file.errorString()));
        return;
    }

    // 80-byte header
    QByteArray header(80, '\0');
    file.write(header);

    // Triangle count (uint32)
    const uint32_t triCount = static_cast<uint32_t>(merged.triangleCount());
    file.write(reinterpret_cast<const char *>(&triCount), 4);

    // Triangles
    for (int t = 0; t < merged.triangleCount(); ++t) {
        const auto &v0 = merged.vertices[merged.indices[t * 3 + 0]];
        const auto &v1 = merged.vertices[merged.indices[t * 3 + 1]];
        const auto &v2 = merged.vertices[merged.indices[t * 3 + 2]];

        // Compute normal
        QVector3D edge1 = v1 - v0;
        QVector3D edge2 = v2 - v0;
        QVector3D normal = QVector3D::crossProduct(edge1, edge2).normalized();

        auto writeVec = [&](const QVector3D &v) {
            float xyz[3] = {v.x(), v.y(), v.z()};
            file.write(reinterpret_cast<const char *>(xyz), 12);
        };
        writeVec(normal);
        writeVec(v0);
        writeVec(v1);
        writeVec(v2);

        uint16_t attrByteCount = 0;
        file.write(reinterpret_cast<const char *>(&attrByteCount), 2);
    }

    file.close();

    QMessageBox::information(this, QStringLiteral("Export Complete"),
                             QStringLiteral("Exported %1 triangles to:\n%2")
                                 .arg(triCount)
                                 .arg(path));
}

void Design3dDialog::sendToPrinter()
{
    if (objects_.isEmpty()) {
        QMessageBox::information(this, QStringLiteral("Send to Printer"),
                                 QStringLiteral("No objects to print."));
        return;
    }

    // Export to a temp STL, then open the 3D Print dialog with it
    const QString tempPath = QDir::temp().filePath(QStringLiteral("axisglam_design.stl"));

    TriangleMesh merged = mergeAllObjects();
    if (!merged.isValid()) {
        QMessageBox::warning(this, QStringLiteral("Error"),
                             QStringLiteral("Failed to merge objects."));
        return;
    }

    // Write temp STL (same logic as exportStl)
    QFile file(tempPath);
    if (!file.open(QIODevice::WriteOnly)) {
        QMessageBox::warning(this, QStringLiteral("Error"),
                             QStringLiteral("Cannot write temp file."));
        return;
    }

    QByteArray header(80, '\0');
    file.write(header);
    const uint32_t triCount = static_cast<uint32_t>(merged.triangleCount());
    file.write(reinterpret_cast<const char *>(&triCount), 4);
    for (int t = 0; t < merged.triangleCount(); ++t) {
        const auto &v0 = merged.vertices[merged.indices[t * 3 + 0]];
        const auto &v1 = merged.vertices[merged.indices[t * 3 + 1]];
        const auto &v2 = merged.vertices[merged.indices[t * 3 + 2]];
        QVector3D n = QVector3D::crossProduct(v1 - v0, v2 - v0).normalized();
        auto writeVec = [&](const QVector3D &v) {
            float xyz[3] = {v.x(), v.y(), v.z()};
            file.write(reinterpret_cast<const char *>(xyz), 12);
        };
        writeVec(n); writeVec(v0); writeVec(v1); writeVec(v2);
        uint16_t attr = 0;
        file.write(reinterpret_cast<const char *>(&attr), 2);
    }
    file.close();

    QMessageBox::information(this, QStringLiteral("Send to Printer"),
                             QStringLiteral("Exported %1 triangles.\n\n"
                                            "Open the 3D Print dialog and load:\n%2")
                                 .arg(triCount)
                                 .arg(tempPath));
}

// ═══════════════════════════════════════════════════════════════════
// Internal helpers
// ═══════════════════════════════════════════════════════════════════

void Design3dDialog::addObject(SceneObject obj)
{
    applyTransformToObject(obj);
    objects_.append(std::move(obj));

    const auto &added = objects_.last();
    auto *item = new QTreeWidgetItem(objectTree_);
    item->setText(0, added.name);
    item->setText(1, added.primitiveType);
    item->setData(0, Qt::UserRole, objects_.size() - 1);

    objectTree_->setCurrentItem(item);
    rebuildPreview();
}

void Design3dDialog::rebuildPreview()
{
    if (!preview3d_)
        return;

    if (objects_.isEmpty()) {
        preview3d_->clearAll();
        infoLabel_->setText(QStringLiteral("No objects in scene"));
        return;
    }

    TriangleMesh merged = mergeAllObjects();
    preview3d_->setMeshMm(merged);

    int totalTris = 0;
    for (const auto &o : objects_)
        totalTris += o.transformedMesh.triangleCount();

    if (selectedIndex() < 0) {
        infoLabel_->setText(QStringLiteral("%1 object(s), %2 total triangles")
                                .arg(objects_.size())
                                .arg(totalTris));
    }
}

void Design3dDialog::applyTransformToObject(SceneObject &obj)
{
    TriangleMesh m = obj.originalMesh;

    // Scale
    if (obj.scaleFactors != QVector3D(1, 1, 1))
        m = mesh_ops::scale(m, obj.scaleFactors);

    // Rotate
    if (!obj.rotation.isNull())
        m = mesh_ops::rotate(m, static_cast<double>(obj.rotation.x()),
                             static_cast<double>(obj.rotation.y()),
                             static_cast<double>(obj.rotation.z()));

    // Translate
    if (!obj.position.isNull())
        m = mesh_ops::translate(m, obj.position);

    obj.transformedMesh = std::move(m);
}

TriangleMesh Design3dDialog::mergeAllObjects() const
{
    if (objects_.isEmpty())
        return {};

    // Simple concatenation for preview (no CSG)
    TriangleMesh merged;
    for (const auto &obj : objects_) {
        const int offset = merged.vertices.size();
        merged.vertices += obj.transformedMesh.vertices;
        for (int idx : obj.transformedMesh.indices)
            merged.indices.append(idx + offset);
    }
    return merged;
}

int Design3dDialog::selectedIndex() const
{
    auto items = objectTree_->selectedItems();
    if (items.isEmpty())
        return -1;
    return items.first()->data(0, Qt::UserRole).toInt();
}

QList<int> Design3dDialog::selectedIndices() const
{
    QList<int> result;
    for (auto *item : objectTree_->selectedItems())
        result.append(item->data(0, Qt::UserRole).toInt());
    return result;
}

void Design3dDialog::renumberNames()
{
    // Not currently used, but available for cleanup
    for (int i = 0; i < objects_.size(); ++i) {
        auto *item = objectTree_->topLevelItem(i);
        if (item)
            item->setData(0, Qt::UserRole, i);
    }
}

} // namespace laserapp

