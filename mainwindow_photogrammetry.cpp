// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "mainwindow.h"
#include "photo_scan_dialog.h"
#include "design_3d_dock.h"
#include "scene_3d_document.h"

void MainWindow::onPhotogrammetryRequested()
{
    PhotoScanDialog dlg(this);
    if (dlg.exec() != QDialog::Accepted) return;

    const laserapp::TriangleMesh &mesh = dlg.resultMesh();
    if (!mesh.isValid()) return;

    laserapp::SceneObject3d obj;
    obj.name          = dlg.resultName();
    obj.primitiveType = QStringLiteral("imported");
    obj.originalMesh  = mesh;
    obj.transformedMesh = mesh;
    design3dToolsDock_->addObject(std::move(obj));

    // Ensure the 3D view is visible
    if (toggle3dViewAction_ && !toggle3dViewAction_->isChecked())
        toggle3dViewAction_->trigger();

    statusBar()->showMessage(
        tr("Photo scan imported: %n triangle(s).", nullptr, mesh.triangleCount()), 5000);
}
