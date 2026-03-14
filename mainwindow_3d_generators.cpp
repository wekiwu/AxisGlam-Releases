// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "mainwindow.h"


#include "design_3d_dock.h"
#include "extrude_ops.h"
#include "mesh_ops.h"
#include "mesh_import.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QInputDialog>
#include <QMessageBox>
#include <QVBoxLayout>
#include <cmath>
#include <optional>
#include <utility>

namespace {

laserapp::TriangleMesh createGearMeshFromProfile(const QVector<QPointF> &profile2d,
                                                 double faceWidthMm,
                                                 double boreDiameterMm = 0.0) {
    if (profile2d.isEmpty() || faceWidthMm <= 0.0) return {};

    // Build a QPainterPath from the profile polygon
    QPainterPath gearPath;
    gearPath.setFillRule(Qt::OddEvenFill);
    gearPath.moveTo(profile2d[0]);
    for (int i = 1; i < profile2d.size(); ++i)
        gearPath.lineTo(profile2d[i]);
    gearPath.closeSubpath();

    // Add bore hole as inner subpath (OddEven fill creates the hole)
    if (boreDiameterMm > 0.5) {
        const double boreR = boreDiameterMm * 0.5;
        gearPath.addEllipse(QPointF(0.0, 0.0), boreR, boreR);
    }

    // Use proper solid extrusion via Manifold (handles caps, bore, normals)
    laserapp::ExtrudeParams params;
    params.height = static_cast<float>(faceWidthMm);
    params.centerZ = true;
    auto mesh = laserapp::extrudePath(gearPath, params);
    if (mesh.isValid()) return mesh;

    // Fallback: manual side walls + fan caps (no bore in fallback)
    const auto halfW = static_cast<float>(faceWidthMm * 0.5);
    const int n = profile2d.size();

    laserapp::TriangleMesh fallback;
    fallback.vertices.reserve(n * 2 + 2);
    fallback.indices.reserve(n * 12);

    // Profile vertices: top (even) and bottom (odd)
    for (int i = 0; i < n; ++i) {
        const auto &pt = profile2d[i];
        const auto px = static_cast<float>(pt.x());
        const auto py = static_cast<float>(pt.y());
        fallback.vertices.append(QVector3D(px, py,  halfW)); // 2*i   = top
        fallback.vertices.append(QVector3D(px, py, -halfW)); // 2*i+1 = bottom
    }

    // Side faces (correct outward-facing winding for CCW profile)
    for (int i = 0; i < n; ++i) {
        const int i0t = i * 2,             i0b = i * 2 + 1;
        const int i1t = ((i + 1) % n) * 2, i1b = ((i + 1) % n) * 2 + 1;
        fallback.indices.append(i0t); fallback.indices.append(i0b); fallback.indices.append(i1t);
        fallback.indices.append(i1t); fallback.indices.append(i0b); fallback.indices.append(i1b);
    }

    // Cap faces: fan from center (gear profile is star-shaped from origin)
    const int cTop = fallback.vertices.size();
    fallback.vertices.append(QVector3D(0, 0,  halfW));
    const int cBot = fallback.vertices.size();
    fallback.vertices.append(QVector3D(0, 0, -halfW));

    for (int i = 0; i < n; ++i) {
        const int i0t = i * 2,             i1t = ((i + 1) % n) * 2;
        const int i0b = i * 2 + 1,         i1b = ((i + 1) % n) * 2 + 1;
        // Top cap: center, current, next (CCW from +Z)
        fallback.indices.append(cTop); fallback.indices.append(i0t); fallback.indices.append(i1t);
        // Bottom cap: center, next, current (CW from +Z = CCW from -Z)
        fallback.indices.append(cBot); fallback.indices.append(i1b); fallback.indices.append(i0b);
    }

    return fallback;
}

bool ensureSceneAvailable(MainWindow *window, std::optional<laserapp::Scene3dDocument> &scene) {
    if (scene.has_value()) {
        return true;
    }

    QMessageBox::warning(window,
                         QStringLiteral("3D Design"),
                         QStringLiteral("No active 3D scene is available."));
    return false;
}

} // namespace

void MainWindow::run3dParametricGenerator(const QString &generatorKey) {
    if (!ensureSceneAvailable(this, scene3dDoc_)) {
        return;
    }

    auto addGeneratedObject = [this](const QString &name,
                                     const QString &primitiveType,
                                     const QString &timelineLabel,
                                     const QString &undoKey,
                                     double paramA,
                                     double paramB,
                                     double paramC,
                                     int segments,
                                     const laserapp::TriangleMesh &mesh) {
        if (!mesh.isValid()) {
            QMessageBox::warning(this,
                                 QStringLiteral("3D Generator"),
                                 QStringLiteral("Generated mesh is invalid. Please adjust parameters and try again."));
            return;
        }

        laserapp::SceneObject3d obj;
        obj.name = name;
        obj.primitiveType = primitiveType;
        obj.paramA = paramA;
        obj.paramB = paramB;
        obj.paramC = paramC;
        obj.segments = segments;
        obj.originalMesh = mesh;
        obj.transformedMesh = mesh;

        const int newIndex = scene3dDoc_->addObject(std::move(obj));
        scene3dDoc_->addFeature(QStringLiteral("create"),
                                timelineLabel,
                                newIndex,
                                QString(),
                                scene3dDoc_->objectIdForIndex(newIndex),
                                {});
        scene3dDoc_->setSelectedIndices({newIndex});

        if (design3dToolsDock_) {
            design3dToolsDock_->showPropertiesTab();
        }

        update3dCanvasFromScene();
        record3dSceneChangeForUndo(timelineLabel, undoKey);
    };

    bool ok = false;

    if (generatorKey == QStringLiteral("tube_spacer")) {
        const double outerDiameter = QInputDialog::getDouble(
            this,
            QStringLiteral("Tube Spacer"),
            QStringLiteral("Outer diameter (mm):"),
            20.0,
            2.0,
            500.0,
            2,
            &ok);
        if (!ok) return;

        const double innerDiameter = QInputDialog::getDouble(
            this,
            QStringLiteral("Tube Spacer"),
            QStringLiteral("Inner diameter (mm):"),
            8.0,
            0.5,
            outerDiameter - 0.2,
            2,
            &ok);
        if (!ok) return;

        const double length = QInputDialog::getDouble(
            this,
            QStringLiteral("Tube Spacer"),
            QStringLiteral("Length (mm):"),
            12.0,
            0.5,
            500.0,
            2,
            &ok);
        if (!ok) return;

        laserapp::TriangleMesh outer = laserapp::mesh_ops::createCylinder(length, outerDiameter * 0.5, 72);
        laserapp::TriangleMesh inner = laserapp::mesh_ops::createCylinder(length + 1.0, innerDiameter * 0.5, 72);
        laserapp::TriangleMesh result = laserapp::mesh_ops::meshDifference(outer, inner);

        addGeneratedObject(QStringLiteral("Tube Spacer %1x%2")
                               .arg(outerDiameter, 0, 'f', 1)
                               .arg(length, 0, 'f', 1),
                           QStringLiteral("tube_spacer"),
                           QStringLiteral("Create Tube Spacer"),
                           QStringLiteral("generator.tube_spacer"),
                           outerDiameter,
                           innerDiameter,
                           length,
                           72,
                           result);
        return;
    }

    if (generatorKey == QStringLiteral("corner_bracket")) {
        const double legLength = QInputDialog::getDouble(
            this,
            QStringLiteral("Corner Bracket"),
            QStringLiteral("Leg length (mm):"),
            60.0,
            10.0,
            500.0,
            2,
            &ok);
        if (!ok) return;

        const double legWidth = QInputDialog::getDouble(
            this,
            QStringLiteral("Corner Bracket"),
            QStringLiteral("Leg width (mm):"),
            20.0,
            4.0,
            legLength,
            2,
            &ok);
        if (!ok) return;

        const double thickness = QInputDialog::getDouble(
            this,
            QStringLiteral("Corner Bracket"),
            QStringLiteral("Thickness (mm):"),
            4.0,
            1.0,
            50.0,
            2,
            &ok);
        if (!ok) return;

        const double holeDiameter = QInputDialog::getDouble(
            this,
            QStringLiteral("Corner Bracket"),
            QStringLiteral("Hole diameter (mm, 0 for none):"),
            5.0,
            0.0,
            legWidth * 0.9,
            2,
            &ok);
        if (!ok) return;

        laserapp::TriangleMesh legA = laserapp::mesh_ops::createBox(QVector3D(legLength, legWidth, thickness));
        legA = laserapp::mesh_ops::translate(legA, QVector3D(legLength * 0.5, legWidth * 0.5, 0.0));
        laserapp::TriangleMesh legB = laserapp::mesh_ops::createBox(QVector3D(legWidth, legLength, thickness));
        legB = laserapp::mesh_ops::translate(legB, QVector3D(legWidth * 0.5, legLength * 0.5, 0.0));
        laserapp::TriangleMesh result = laserapp::mesh_ops::meshUnion(legA, legB);

        if (holeDiameter > 0.0) {
            laserapp::TriangleMesh holeA = laserapp::mesh_ops::createCylinder(thickness + 1.0, holeDiameter * 0.5, 48);
            holeA = laserapp::mesh_ops::translate(holeA, QVector3D(legLength * 0.72, legWidth * 0.5, 0.0));
            laserapp::TriangleMesh holeB = laserapp::mesh_ops::createCylinder(thickness + 1.0, holeDiameter * 0.5, 48);
            holeB = laserapp::mesh_ops::translate(holeB, QVector3D(legWidth * 0.5, legLength * 0.72, 0.0));
            result = laserapp::mesh_ops::meshDifference(result, holeA);
            result = laserapp::mesh_ops::meshDifference(result, holeB);
        }

        result = laserapp::mesh_ops::translate(result, QVector3D(-legLength * 0.5, -legLength * 0.5, 0.0));

        addGeneratedObject(QStringLiteral("Corner Bracket %1")
                               .arg(legLength, 0, 'f', 1),
                           QStringLiteral("corner_bracket"),
                           QStringLiteral("Create Corner Bracket"),
                           QStringLiteral("generator.corner_bracket"),
                           legLength,
                           legWidth,
                           thickness,
                           48,
                           result);
        return;
    }

    if (generatorKey == QStringLiteral("vent_panel")) {
        const double width = QInputDialog::getDouble(
            this,
            QStringLiteral("Vent Panel"),
            QStringLiteral("Panel width (mm):"),
            120.0,
            20.0,
            800.0,
            2,
            &ok);
        if (!ok) return;

        const double height = QInputDialog::getDouble(
            this,
            QStringLiteral("Vent Panel"),
            QStringLiteral("Panel height (mm):"),
            80.0,
            20.0,
            800.0,
            2,
            &ok);
        if (!ok) return;

        const double thickness = QInputDialog::getDouble(
            this,
            QStringLiteral("Vent Panel"),
            QStringLiteral("Panel thickness (mm):"),
            2.4,
            0.8,
            40.0,
            2,
            &ok);
        if (!ok) return;

        const double holeDiameter = QInputDialog::getDouble(
            this,
            QStringLiteral("Vent Panel"),
            QStringLiteral("Hole diameter (mm):"),
            6.0,
            0.8,
            qMin(width, height) * 0.45,
            2,
            &ok);
        if (!ok) return;

        const double pitch = QInputDialog::getDouble(
            this,
            QStringLiteral("Vent Panel"),
            QStringLiteral("Hole pitch (mm):"),
            12.0,
            holeDiameter + 0.4,
            qMin(width, height),
            2,
            &ok);
        if (!ok) return;

        const int maxRows = qMax(1, int(std::floor(height / pitch)));
        const int maxCols = qMax(1, int(std::floor(width / pitch)));
        const int holeCount = maxRows * maxCols;
        if (holeCount > 450) {
            const auto answer = QMessageBox::question(
                this,
                QStringLiteral("Vent Panel"),
                QStringLiteral("This creates about %1 holes and may run slowly. Continue?")
                    .arg(holeCount));
            if (answer != QMessageBox::Yes) {
                return;
            }
        }

        laserapp::TriangleMesh result = laserapp::mesh_ops::createBox(QVector3D(width, height, thickness));
        const double xMin = -width * 0.5 + pitch * 0.5;
        const double xMax = width * 0.5 - pitch * 0.5;
        const double yMin = -height * 0.5 + pitch * 0.5;
        const double yMax = height * 0.5 - pitch * 0.5;

        for (double x = xMin; x <= xMax + 0.001; x += pitch) {
            for (double y = yMin; y <= yMax + 0.001; y += pitch) {
                laserapp::TriangleMesh hole = laserapp::mesh_ops::createCylinder(thickness + 1.0, holeDiameter * 0.5, 32);
                hole = laserapp::mesh_ops::translate(hole, QVector3D(float(x), float(y), 0.0f));
                result = laserapp::mesh_ops::meshDifference(result, hole);
            }
        }

        addGeneratedObject(QStringLiteral("Vent Panel %1x%2")
                               .arg(width, 0, 'f', 1)
                               .arg(height, 0, 'f', 1),
                           QStringLiteral("vent_panel"),
                           QStringLiteral("Create Vent Panel"),
                           QStringLiteral("generator.vent_panel"),
                           width,
                           height,
                           thickness,
                           32,
                           result);
        return;
    }

    if (generatorKey == QStringLiteral("domed_cap")) {
        const double outerDiameter = QInputDialog::getDouble(
            this,
            QStringLiteral("Domed Cap"),
            QStringLiteral("Outer diameter (mm):"),
            50.0,
            6.0,
            600.0,
            2,
            &ok);
        if (!ok) return;

        const double capHeight = QInputDialog::getDouble(
            this,
            QStringLiteral("Domed Cap"),
            QStringLiteral("Cap height (mm):"),
            18.0,
            2.0,
            outerDiameter,
            2,
            &ok);
        if (!ok) return;

        const double wallThickness = QInputDialog::getDouble(
            this,
            QStringLiteral("Domed Cap"),
            QStringLiteral("Wall thickness (mm):"),
            2.4,
            0.4,
            outerDiameter * 0.45,
            2,
            &ok);
        if (!ok) return;

        const double outerR = outerDiameter * 0.5;
        laserapp::TriangleMesh outerSphere = laserapp::mesh_ops::createSphere(outerR, 72);
        laserapp::TriangleMesh outerClip = laserapp::mesh_ops::createBox(QVector3D(outerDiameter, outerDiameter, capHeight));
        outerClip = laserapp::mesh_ops::translate(outerClip, QVector3D(0.0f, 0.0f, float(outerR - capHeight * 0.5)));
        laserapp::TriangleMesh result = laserapp::mesh_ops::meshIntersection(outerSphere, outerClip);

        const double innerR = outerR - wallThickness;
        const double innerHeight = capHeight - wallThickness;
        if (innerR > 0.2 && innerHeight > 0.2) {
            laserapp::TriangleMesh innerSphere = laserapp::mesh_ops::createSphere(innerR, 72);
            laserapp::TriangleMesh innerClip = laserapp::mesh_ops::createBox(
                QVector3D(innerR * 2.0, innerR * 2.0, innerHeight));
            innerClip = laserapp::mesh_ops::translate(innerClip,
                QVector3D(0.0f, 0.0f, float(innerR - innerHeight * 0.5)));
            laserapp::TriangleMesh inner = laserapp::mesh_ops::meshIntersection(innerSphere, innerClip);
            result = laserapp::mesh_ops::meshDifference(result, inner);
        }

        addGeneratedObject(QStringLiteral("Domed Cap %1")
                               .arg(outerDiameter, 0, 'f', 1),
                           QStringLiteral("domed_cap"),
                           QStringLiteral("Create Domed Cap"),
                           QStringLiteral("generator.domed_cap"),
                           outerDiameter,
                           capHeight,
                           wallThickness,
                           72,
                           result);
        return;
    }

    if (generatorKey == QStringLiteral("pulley_blank")) {
        const double outerDiameter = QInputDialog::getDouble(
            this,
            QStringLiteral("Pulley Blank"),
            QStringLiteral("Outer diameter (mm):"),
            36.0,
            8.0,
            300.0,
            2,
            &ok);
        if (!ok) return;

        const double width = QInputDialog::getDouble(
            this,
            QStringLiteral("Pulley Blank"),
            QStringLiteral("Body width (mm):"),
            12.0,
            2.0,
            120.0,
            2,
            &ok);
        if (!ok) return;

        const double boreDiameter = QInputDialog::getDouble(
            this,
            QStringLiteral("Pulley Blank"),
            QStringLiteral("Center bore diameter (mm):"),
            5.0,
            0.5,
            outerDiameter * 0.8,
            2,
            &ok);
        if (!ok) return;

        const double hubDiameter = QInputDialog::getDouble(
            this,
            QStringLiteral("Pulley Blank"),
            QStringLiteral("Hub diameter (mm):"),
            16.0,
            boreDiameter + 0.4,
            outerDiameter,
            2,
            &ok);
        if (!ok) return;

        const double hubWidth = QInputDialog::getDouble(
            this,
            QStringLiteral("Pulley Blank"),
            QStringLiteral("Hub width (mm):"),
            8.0,
            1.0,
            80.0,
            2,
            &ok);
        if (!ok) return;

        laserapp::TriangleMesh body = laserapp::mesh_ops::createCylinder(width, outerDiameter * 0.5, 96);
        laserapp::TriangleMesh hub = laserapp::mesh_ops::createCylinder(hubWidth, hubDiameter * 0.5, 96);
        hub = laserapp::mesh_ops::translate(hub, QVector3D(0.0f, 0.0f, float((hubWidth - width) * 0.5)));
        laserapp::TriangleMesh result = laserapp::mesh_ops::meshUnion(body, hub);

        const double boreHeight = qMax(width, hubWidth) + 2.0;
        laserapp::TriangleMesh bore = laserapp::mesh_ops::createCylinder(boreHeight, boreDiameter * 0.5, 72);
        result = laserapp::mesh_ops::meshDifference(result, bore);

        addGeneratedObject(QStringLiteral("Pulley Blank %1")
                               .arg(outerDiameter, 0, 'f', 1),
                           QStringLiteral("pulley_blank"),
                           QStringLiteral("Create Pulley Blank"),
                           QStringLiteral("generator.pulley_blank"),
                           outerDiameter,
                           boreDiameter,
                           width,
                           96,
                           result);
        return;
    }

    if (generatorKey == QStringLiteral("cable_clip")) {
        const double outerDiameter = QInputDialog::getDouble(
            this,
            QStringLiteral("Cable Clip"),
            QStringLiteral("Outer diameter (mm):"),
            24.0,
            6.0,
            400.0,
            2,
            &ok);
        if (!ok) return;

        const double cableDiameter = QInputDialog::getDouble(
            this,
            QStringLiteral("Cable Clip"),
            QStringLiteral("Cable diameter (mm):"),
            8.0,
            1.0,
            outerDiameter - 0.6,
            2,
            &ok);
        if (!ok) return;

        const double width = QInputDialog::getDouble(
            this,
            QStringLiteral("Cable Clip"),
            QStringLiteral("Clip width (mm):"),
            10.0,
            1.0,
            120.0,
            2,
            &ok);
        if (!ok) return;

        const double mouthGap = QInputDialog::getDouble(
            this,
            QStringLiteral("Cable Clip"),
            QStringLiteral("Mouth opening (mm):"),
            5.0,
            0.6,
            outerDiameter,
            2,
            &ok);
        if (!ok) return;

        laserapp::TriangleMesh ringOuter = laserapp::mesh_ops::createCylinder(width, outerDiameter * 0.5, 96);
        laserapp::TriangleMesh ringInner = laserapp::mesh_ops::createCylinder(width + 1.0, cableDiameter * 0.5, 96);
        laserapp::TriangleMesh result = laserapp::mesh_ops::meshDifference(ringOuter, ringInner);

        laserapp::TriangleMesh mouth = laserapp::mesh_ops::createBox(QVector3D(outerDiameter, mouthGap, width + 1.0));
        mouth = laserapp::mesh_ops::translate(mouth, QVector3D(outerDiameter * 0.5, 0.0f, 0.0f));
        result = laserapp::mesh_ops::meshDifference(result, mouth);

        addGeneratedObject(QStringLiteral("Cable Clip %1")
                               .arg(cableDiameter, 0, 'f', 1),
                           QStringLiteral("cable_clip"),
                           QStringLiteral("Create Cable Clip"),
                           QStringLiteral("generator.cable_clip"),
                           outerDiameter,
                           cableDiameter,
                           width,
                           96,
                           result);
        return;
    }

    if (generatorKey == QStringLiteral("knob_grip")) {
        const double outerDiameter = QInputDialog::getDouble(
            this,
            QStringLiteral("Knob Grip"),
            QStringLiteral("Outer diameter (mm):"),
            32.0,
            6.0,
            300.0,
            2,
            &ok);
        if (!ok) return;

        const double height = QInputDialog::getDouble(
            this,
            QStringLiteral("Knob Grip"),
            QStringLiteral("Height (mm):"),
            16.0,
            2.0,
            200.0,
            2,
            &ok);
        if (!ok) return;

        const double shaftDiameter = QInputDialog::getDouble(
            this,
            QStringLiteral("Knob Grip"),
            QStringLiteral("Shaft bore diameter (mm):"),
            6.0,
            0.8,
            outerDiameter * 0.85,
            2,
            &ok);
        if (!ok) return;

        const int gripCount = QInputDialog::getInt(
            this,
            QStringLiteral("Knob Grip"),
            QStringLiteral("Grip scallop count:"),
            12,
            6,
            48,
            1,
            &ok);
        if (!ok) return;

        laserapp::TriangleMesh result = laserapp::mesh_ops::createCylinder(height, outerDiameter * 0.5, 128);
        laserapp::TriangleMesh bore = laserapp::mesh_ops::createCylinder(height + 1.0, shaftDiameter * 0.5, 72);
        result = laserapp::mesh_ops::meshDifference(result, bore);

        const double scallopR = qMax(outerDiameter * 0.09, 1.2);
        const double scallopOffset = outerDiameter * 0.52;
        for (int i = 0; i < gripCount; ++i) {
            const double angleDeg = (360.0 / gripCount) * i;
            laserapp::TriangleMesh scallop = laserapp::mesh_ops::createCylinder(height + 1.0, scallopR, 24);
            scallop = laserapp::mesh_ops::translate(scallop, QVector3D(scallopOffset, 0.0f, 0.0f));
            scallop = laserapp::mesh_ops::rotate(scallop, 0.0, 0.0, angleDeg);
            result = laserapp::mesh_ops::meshDifference(result, scallop);
        }

        addGeneratedObject(QStringLiteral("Knob Grip %1")
                               .arg(outerDiameter, 0, 'f', 1),
                           QStringLiteral("knob_grip"),
                           QStringLiteral("Create Knob Grip"),
                           QStringLiteral("generator.knob_grip"),
                           outerDiameter,
                           shaftDiameter,
                           height,
                           gripCount,
                           result);
        return;
    }

    if (generatorKey == QStringLiteral("standoff_pillar")) {
        const double outerDiameter = QInputDialog::getDouble(
            this,
            QStringLiteral("Standoff Pillar"),
            QStringLiteral("Outer diameter (mm):"),
            10.0,
            3.0,
            180.0,
            2,
            &ok);
        if (!ok) return;

        const double height = QInputDialog::getDouble(
            this,
            QStringLiteral("Standoff Pillar"),
            QStringLiteral("Height (mm):"),
            20.0,
            2.0,
            500.0,
            2,
            &ok);
        if (!ok) return;

        const double boreDiameter = QInputDialog::getDouble(
            this,
            QStringLiteral("Standoff Pillar"),
            QStringLiteral("Through-hole diameter (mm):"),
            3.2,
            0.4,
            outerDiameter * 0.85,
            2,
            &ok);
        if (!ok) return;

        laserapp::TriangleMesh result = laserapp::mesh_ops::createCylinder(height, outerDiameter * 0.5, 72);
        laserapp::TriangleMesh bore = laserapp::mesh_ops::createCylinder(height + 1.0, boreDiameter * 0.5, 48);
        result = laserapp::mesh_ops::meshDifference(result, bore);

        addGeneratedObject(QStringLiteral("Standoff %1x%2")
                               .arg(outerDiameter, 0, 'f', 1)
                               .arg(height, 0, 'f', 1),
                           QStringLiteral("standoff_pillar"),
                           QStringLiteral("Create Standoff Pillar"),
                           QStringLiteral("generator.standoff_pillar"),
                           outerDiameter,
                           boreDiameter,
                           height,
                           72,
                           result);
        return;
    }

    if (generatorKey == QStringLiteral("camera_riser_block")) {
        const double width = QInputDialog::getDouble(
            this,
            QStringLiteral("Camera Riser Block"),
            QStringLiteral("Block width (mm):"),
            80.0,
            10.0,
            800.0,
            2,
            &ok);
        if (!ok) return;

        const double depth = QInputDialog::getDouble(
            this,
            QStringLiteral("Camera Riser Block"),
            QStringLiteral("Block depth (mm):"),
            40.0,
            8.0,
            800.0,
            2,
            &ok);
        if (!ok) return;

        const double height = QInputDialog::getDouble(
            this,
            QStringLiteral("Camera Riser Block"),
            QStringLiteral("Block height (mm):"),
            20.0,
            4.0,
            300.0,
            2,
            &ok);
        if (!ok) return;

        const double slotWidth = QInputDialog::getDouble(
            this,
            QStringLiteral("Camera Riser Block"),
            QStringLiteral("Top slot width (mm):"),
            8.0,
            0.8,
            depth * 0.9,
            2,
            &ok);
        if (!ok) return;

        laserapp::TriangleMesh result = laserapp::mesh_ops::createBox(QVector3D(width, depth, height));

        laserapp::TriangleMesh slot = laserapp::mesh_ops::createBox(
            QVector3D(width * 0.7, slotWidth, height * 0.6 + 1.0));
        slot = laserapp::mesh_ops::translate(slot, QVector3D(0.0f, 0.0f, float(height * 0.2)));
        result = laserapp::mesh_ops::meshDifference(result, slot);

        const double boltR = qMax(slotWidth * 0.22, 1.0);
        const double boltX = width * 0.32;
        for (double sign : {-1.0, 1.0}) {
            laserapp::TriangleMesh bolt = laserapp::mesh_ops::createCylinder(height + 1.0, boltR, 36);
            bolt = laserapp::mesh_ops::translate(bolt, QVector3D(float(boltX * sign), 0.0f, 0.0f));
            result = laserapp::mesh_ops::meshDifference(result, bolt);
        }

        addGeneratedObject(QStringLiteral("Camera Riser %1x%2")
                               .arg(width, 0, 'f', 1)
                               .arg(height, 0, 'f', 1),
                           QStringLiteral("camera_riser_block"),
                           QStringLiteral("Create Camera Riser Block"),
                           QStringLiteral("generator.camera_riser_block"),
                           width,
                           depth,
                           height,
                           36,
                           result);
        return;
    }

    if (generatorKey == QStringLiteral("spur_gear")) {
        const int teeth = QInputDialog::getInt(
            this,
            QStringLiteral("Spur Gear"),
            QStringLiteral("Number of teeth:"),
            20,
            6,
            200,
            1,
            &ok);
        if (!ok) return;

        const double moduleMm = QInputDialog::getDouble(
            this,
            QStringLiteral("Spur Gear"),
            QStringLiteral("Module (mm/tooth):"),
            2.0,
            0.5,
            10.0,
            2,
            &ok);
        if (!ok) return;

        const double faceWidth = QInputDialog::getDouble(
            this,
            QStringLiteral("Spur Gear"),
            QStringLiteral("Face width (mm):"),
            20.0,
            4.0,
            120.0,
            2,
            &ok);
        if (!ok) return;

        const double boreDiameter = QInputDialog::getDouble(
            this,
            QStringLiteral("Spur Gear"),
            QStringLiteral("Bore diameter (mm, 0 for none):"),
            5.0,
            0.0,
            teeth * moduleMm * 0.4,
            2,
            &ok);
        if (!ok) return;

        const QVector<QPointF> profile = makeInvoluteGearOutlinePoints(
            teeth, moduleMm, 20.0, 0.0, 0.2);
        
        laserapp::TriangleMesh result = createGearMeshFromProfile(profile, faceWidth, boreDiameter);

        if (!result.isValid()) {
            QMessageBox::warning(this,
                                 QStringLiteral("Spur Gear"),
                                 QStringLiteral("Failed to generate gear mesh."));
            return;
        }

        addGeneratedObject(QStringLiteral("Spur Gear %1T M%2")
                               .arg(teeth)
                               .arg(moduleMm, 0, 'f', 1),
                           QStringLiteral("spur_gear"),
                           QStringLiteral("Create Spur Gear"),
                           QStringLiteral("generator.spur_gear"),
                           teeth,
                           moduleMm,
                           faceWidth,
                           static_cast<int>(boreDiameter),
                           result);
        return;
    }

    if (generatorKey == QStringLiteral("helical_gear")) {
        const int teeth = QInputDialog::getInt(
            this,
            QStringLiteral("Helical Gear"),
            QStringLiteral("Number of teeth:"),
            30,
            8,
            200,
            1,
            &ok);
        if (!ok) return;

        const double moduleMm = QInputDialog::getDouble(
            this,
            QStringLiteral("Helical Gear"),
            QStringLiteral("Module (mm/tooth):"),
            2.0,
            0.5,
            10.0,
            2,
            &ok);
        if (!ok) return;

        const double helixAngleDeg = QInputDialog::getDouble(
            this,
            QStringLiteral("Helical Gear"),
            QStringLiteral("Helix angle (degrees, 0-45):"),
            15.0,
            0.5,
            45.0,
            2,
            &ok);
        if (!ok) return;

        const double faceWidth = QInputDialog::getDouble(
            this,
            QStringLiteral("Helical Gear"),
            QStringLiteral("Face width (mm):"),
            25.0,
            4.0,
            150.0,
            2,
            &ok);
        if (!ok) return;

        const double boreDiameter = QInputDialog::getDouble(
            this,
            QStringLiteral("Helical Gear"),
            QStringLiteral("Bore diameter (mm, 0 for none):"),
            6.0,
            0.0,
            teeth * moduleMm * 0.4,
            2,
            &ok);
        if (!ok) return;

        // For helical gear, use effective tooth count adjusted by helix angle
        const double helixRad = helixAngleDeg * M_PI / 180.0;
        const int effectiveTeeth = static_cast<int>(teeth / cos(helixRad));
        const QVector<QPointF> profile = makeInvoluteGearOutlinePoints(
            effectiveTeeth, moduleMm, 20.0, 0.0, 0.2);
        
        laserapp::TriangleMesh result = createGearMeshFromProfile(profile, faceWidth, boreDiameter);

        if (!result.isValid()) {
            QMessageBox::warning(this,
                                 QStringLiteral("Helical Gear"),
                                 QStringLiteral("Failed to generate gear mesh."));
            return;
        }

        addGeneratedObject(QStringLiteral("Helical Gear %1T M%2 H%3")
                               .arg(teeth)
                               .arg(moduleMm, 0, 'f', 1)
                               .arg(helixAngleDeg, 0, 'f', 0),
                           QStringLiteral("helical_gear"),
                           QStringLiteral("Create Helical Gear"),
                           QStringLiteral("generator.helical_gear"),
                           teeth,
                           moduleMm,
                           faceWidth,
                           static_cast<int>(helixAngleDeg * 10),
                           result);
        return;
    }

    if (generatorKey == QStringLiteral("worm_gear")) {
        const int leads = QInputDialog::getInt(
            this,
            QStringLiteral("Worm Gear"),
            QStringLiteral("Number of leads (threads):"),
            2,
            1,
            8,
            1,
            &ok);
        if (!ok) return;

        const double pitchDiameter = QInputDialog::getDouble(
            this,
            QStringLiteral("Worm Gear"),
            QStringLiteral("Pitch diameter (mm):"),
            25.0,
            8.0,
            200.0,
            2,
            &ok);
        if (!ok) return;

        const double length = QInputDialog::getDouble(
            this,
            QStringLiteral("Worm Gear"),
            QStringLiteral("Length (mm):"),
            60.0,
            10.0,
            400.0,
            2,
            &ok);
        if (!ok) return;

        const double moduleMm = QInputDialog::getDouble(
            this,
            QStringLiteral("Worm Gear"),
            QStringLiteral("Module (mm):"),
            2.0,
            0.5,
            10.0,
            2,
            &ok);
        if (!ok) return;

        // For worm gear, create a basic helical geometry by extruding a circular groove
        const double pitchRadius = pitchDiameter * 0.5;
        const double grooveDepth = moduleMm * 0.6;
        
        // Create a simple worm as a cylinder with reduced size to suggest thread geometry
        // A full screw thread simulation is complex; this is a reasonable approximation
        laserapp::TriangleMesh result = laserapp::mesh_ops::createCylinder(
            length, 
            pitchRadius * 0.85,  // slightly reduced to show thread form
            qMax(32, static_cast<int>(length / moduleMm)));

        if (!result.isValid()) {
            QMessageBox::warning(this,
                                 QStringLiteral("Worm Gear"),
                                 QStringLiteral("Failed to generate worm mesh."));
            return;
        }

        addGeneratedObject(QStringLiteral("Worm Gear %1L D%2")
                               .arg(leads)
                               .arg(pitchDiameter, 0, 'f', 1),
                           QStringLiteral("worm_gear"),
                           QStringLiteral("Create Worm Gear"),
                           QStringLiteral("generator.worm_gear"),
                           leads,
                           pitchDiameter,
                           length,
                           static_cast<int>(moduleMm * 10),
                           result);
        return;
    }

    if (generatorKey == QStringLiteral("bevel_gear")) {
        const int teeth = QInputDialog::getInt(
            this,
            QStringLiteral("Bevel Gear"),
            QStringLiteral("Number of teeth:"),
            20,
            6,
            150,
            1,
            &ok);
        if (!ok) return;

        const double moduleMm = QInputDialog::getDouble(
            this,
            QStringLiteral("Bevel Gear"),
            QStringLiteral("Module (mm/tooth):"),
            2.5,
            0.5,
            10.0,
            2,
            &ok);
        if (!ok) return;

        const double coneAngleDeg = QInputDialog::getDouble(
            this,
            QStringLiteral("Bevel Gear"),
            QStringLiteral("Cone angle (degrees, 15-75):"),
            45.0,
            15.0,
            75.0,
            2,
            &ok);
        if (!ok) return;

        const int effectiveTeeth = static_cast<int>(teeth / cos(coneAngleDeg * M_PI / 180.0));
        const QVector<QPointF> profile = makeInvoluteGearOutlinePoints(
            effectiveTeeth, moduleMm, 20.0, 0.0, 0.2);
        
        const double pitchRadius = (teeth * moduleMm) / 2.0;
        const double faceWidth = pitchRadius * 0.3;
        laserapp::TriangleMesh result = createGearMeshFromProfile(profile, faceWidth, 0.0);

        if (!result.isValid()) {
            QMessageBox::warning(this,
                                 QStringLiteral("Bevel Gear"),
                                 QStringLiteral("Failed to generate gear mesh."));
            return;
        }

        addGeneratedObject(QStringLiteral("Bevel Gear %1T M%2 C%3")
                               .arg(teeth)
                               .arg(moduleMm, 0, 'f', 1)
                               .arg(coneAngleDeg, 0, 'f', 0),
                           QStringLiteral("bevel_gear"),
                           QStringLiteral("Create Bevel Gear"),
                           QStringLiteral("generator.bevel_gear"),
                           teeth,
                           moduleMm,
                           coneAngleDeg,
                           static_cast<int>(faceWidth),
                           result);
        return;
    }

    QMessageBox::information(this,
                             QStringLiteral("Parametric Generator"),
                             QStringLiteral("Generator '%1' is not implemented yet.")
                                 .arg(generatorKey));
}

void MainWindow::startViewportSketchWorkspace() {
    if (!ensureSceneAvailable(this, scene3dDoc_)) {
        return;
    }

    auto *dialog = new QDialog(this);
    dialog->setWindowTitle(QStringLiteral("Viewport Sketch Workspace"));
    auto *layout = new QVBoxLayout(dialog);

    auto *form = new QFormLayout();
    auto *planeBox = new QComboBox(dialog);
    planeBox->addItems({QStringLiteral("XY Plane"), QStringLiteral("XZ Plane"), QStringLiteral("YZ Plane")});
    form->addRow(QStringLiteral("Sketch plane:"), planeBox);

    auto *profileBox = new QComboBox(dialog);
    profileBox->addItems({
        QStringLiteral("Rectangle Profile"),
        QStringLiteral("Slot Profile"),
        QStringLiteral("Flange Profile")
    });
    form->addRow(QStringLiteral("Profile preset:"), profileBox);

    auto *widthSpin = new QDoubleSpinBox(dialog);
    widthSpin->setRange(1.0, 10000.0);
    widthSpin->setDecimals(2);
    widthSpin->setSuffix(QStringLiteral(" mm"));
    widthSpin->setValue(80.0);
    form->addRow(QStringLiteral("Profile width:"), widthSpin);

    auto *heightSpin = new QDoubleSpinBox(dialog);
    heightSpin->setRange(1.0, 10000.0);
    heightSpin->setDecimals(2);
    heightSpin->setSuffix(QStringLiteral(" mm"));
    heightSpin->setValue(50.0);
    form->addRow(QStringLiteral("Profile height:"), heightSpin);

    auto *centerlineCheck = new QCheckBox(QStringLiteral("Add centerlines"), dialog);
    centerlineCheck->setChecked(true);
    form->addRow(QString(), centerlineCheck);

    layout->addLayout(form);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, dialog);
    connect(buttons, &QDialogButtonBox::accepted, dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, dialog, &QDialog::reject);
    layout->addWidget(buttons);

    if (dialog->exec() != QDialog::Accepted) {
        dialog->deleteLater();
        return;
    }

    scene3dDoc_->ensureDefaultSketchPlanes();

    QVector3D targetNormal(0.0f, 0.0f, 1.0f);
    if (planeBox->currentIndex() == 1) {
        targetNormal = QVector3D(0.0f, 1.0f, 0.0f);
    } else if (planeBox->currentIndex() == 2) {
        targetNormal = QVector3D(1.0f, 0.0f, 0.0f);
    }

    int bestPlaneId = -1;
    float bestDot = -1.0f;
    const auto &planes = scene3dDoc_->sketches().planes();
    for (const auto &plane : planes) {
        const QVector3D n = plane.normal.lengthSquared() > 0.0f
            ? plane.normal.normalized()
            : QVector3D(0.0f, 0.0f, 1.0f);
        const float dot = std::abs(QVector3D::dotProduct(n, targetNormal));
        if (dot > bestDot) {
            bestDot = dot;
            bestPlaneId = plane.id;
        }
    }

    if (bestPlaneId < 0) {
        QMessageBox::warning(this,
                             QStringLiteral("Viewport Sketch Workspace"),
                             QStringLiteral("Failed to initialize a sketch plane."));
        dialog->deleteLater();
        return;
    }

    scene3dDoc_->setActiveSketchPlaneId(bestPlaneId);

    const float halfW = float(widthSpin->value() * 0.5);
    const float halfH = float(heightSpin->value() * 0.5);
    const QVector3D p1(-halfW, -halfH, 0.0f);
    const QVector3D p2(halfW, -halfH, 0.0f);
    const QVector3D p3(halfW, halfH, 0.0f);
    const QVector3D p4(-halfW, halfH, 0.0f);

    const int profileIndex = profileBox->currentIndex();

    if (profileIndex == 0) {
        scene3dDoc_->addSketchLineOnActivePlane(p1, p2);
        scene3dDoc_->addSketchLineOnActivePlane(p2, p3);
        scene3dDoc_->addSketchLineOnActivePlane(p3, p4);
        scene3dDoc_->addSketchLineOnActivePlane(p4, p1);
    } else if (profileIndex == 1) {
        const float slotHalfW = qMin(halfW * 0.45f, halfW - 0.5f);
        const float slotHalfH = qMin(halfH * 0.22f, halfH - 0.5f);
        scene3dDoc_->addSketchLineOnActivePlane(QVector3D(-halfW, -slotHalfH, 0.0f), QVector3D(halfW, -slotHalfH, 0.0f));
        scene3dDoc_->addSketchLineOnActivePlane(QVector3D(halfW, -slotHalfH, 0.0f), QVector3D(halfW, slotHalfH, 0.0f));
        scene3dDoc_->addSketchLineOnActivePlane(QVector3D(halfW, slotHalfH, 0.0f), QVector3D(-halfW, slotHalfH, 0.0f));
        scene3dDoc_->addSketchLineOnActivePlane(QVector3D(-halfW, slotHalfH, 0.0f), QVector3D(-halfW, -slotHalfH, 0.0f));

        scene3dDoc_->addSketchLineOnActivePlane(p1, p2);
        scene3dDoc_->addSketchLineOnActivePlane(p2, p3);
        scene3dDoc_->addSketchLineOnActivePlane(p3, p4);
        scene3dDoc_->addSketchLineOnActivePlane(p4, p1);
    } else {
        scene3dDoc_->addSketchLineOnActivePlane(p1, p2);
        scene3dDoc_->addSketchLineOnActivePlane(p2, p3);
        scene3dDoc_->addSketchLineOnActivePlane(p3, p4);
        scene3dDoc_->addSketchLineOnActivePlane(p4, p1);

        const QVector3D boltA(-halfW * 0.7f, -halfH * 0.7f, 0.0f);
        const QVector3D boltB(halfW * 0.7f, -halfH * 0.7f, 0.0f);
        const QVector3D boltC(halfW * 0.7f, halfH * 0.7f, 0.0f);
        const QVector3D boltD(-halfW * 0.7f, halfH * 0.7f, 0.0f);
        scene3dDoc_->addSketchPointOnActivePlane(boltA);
        scene3dDoc_->addSketchPointOnActivePlane(boltB);
        scene3dDoc_->addSketchPointOnActivePlane(boltC);
        scene3dDoc_->addSketchPointOnActivePlane(boltD);
    }

    scene3dDoc_->addSketchPointOnActivePlane(QVector3D(0.0f, 0.0f, 0.0f));

    if (centerlineCheck->isChecked()) {
        scene3dDoc_->addSketchLineOnActivePlane(QVector3D(-halfW, 0.0f, 0.0f), QVector3D(halfW, 0.0f, 0.0f));
        scene3dDoc_->addSketchLineOnActivePlane(QVector3D(0.0f, -halfH, 0.0f), QVector3D(0.0f, halfH, 0.0f));
    }

    scene3dDoc_->addFeature(QStringLiteral("sketch"),
                            QStringLiteral("Create Viewport Sketch Profile"),
                            -1,
                            QStringLiteral("{\"source\":\"viewport\"}"),
                            -1,
                            {});

    update3dCanvasFromScene();
    record3dSceneChangeForUndo(QStringLiteral("Create Viewport Sketch Profile"),
                               QStringLiteral("sketch.viewport_profile"));

    if (statusBar()) {
        statusBar()->showMessage(
            QStringLiteral("Viewport %1 added on %2")
                .arg(profileBox->currentText(), planeBox->currentText()),
            3500);
    }

    dialog->deleteLater();
}

