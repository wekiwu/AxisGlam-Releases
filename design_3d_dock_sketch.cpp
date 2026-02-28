#include "pch.h"
#include "design_3d_dock.h"

#include "canvas_3d_widget.h"
#include "scene_3d_document.h"

#include <QComboBox>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>

#if !defined(__ANDROID__)

namespace laserapp {

void Design3dDock::buildSketchUi(QVBoxLayout *sceneLayout, QWidget *sceneTab) {
    if (!sceneLayout || !sceneTab) return;

    auto *sketchGroup = new QGroupBox(QStringLiteral("Sketch"), sceneTab);
    auto *sketchLayout = new QVBoxLayout(sketchGroup);
    sketchLayout->setContentsMargins(6, 6, 6, 6);
    sketchLayout->setSpacing(4);

    auto *planeRow = new QHBoxLayout();
    planeRow->addWidget(new QLabel(QStringLiteral("Active Plane"), sketchGroup));

    sketchPlaneCombo_ = new QComboBox(sketchGroup);
    sketchPlaneCombo_->setSizeAdjustPolicy(QComboBox::AdjustToContents);
    connect(sketchPlaneCombo_, qOverload<int>(&QComboBox::currentIndexChanged),
            this, &Design3dDock::onSketchPlaneChanged);
    planeRow->addWidget(sketchPlaneCombo_, 1);

    sketchLayout->addLayout(planeRow);

    auto *buttonsRow = new QHBoxLayout();
    auto *xyBtn = new QPushButton(QStringLiteral("+XY"), sketchGroup);
    auto *xzBtn = new QPushButton(QStringLiteral("+XZ"), sketchGroup);
    auto *yzBtn = new QPushButton(QStringLiteral("+YZ"), sketchGroup);
    auto *pointBtn = new QPushButton(QStringLiteral("+Point"), sketchGroup);
    auto *lineBtn = new QPushButton(QStringLiteral("+Line"), sketchGroup);

    xyBtn->setToolTip(QStringLiteral("Ensure XY sketch plane"));
    xzBtn->setToolTip(QStringLiteral("Ensure XZ sketch plane"));
    yzBtn->setToolTip(QStringLiteral("Ensure YZ sketch plane"));
    pointBtn->setToolTip(QStringLiteral("Add point entity on active sketch plane"));
    lineBtn->setToolTip(QStringLiteral("Add line entity on active sketch plane"));

    connect(xyBtn, &QPushButton::clicked, this, &Design3dDock::addSketchPlaneXY);
    connect(xzBtn, &QPushButton::clicked, this, &Design3dDock::addSketchPlaneXZ);
    connect(yzBtn, &QPushButton::clicked, this, &Design3dDock::addSketchPlaneYZ);
    connect(pointBtn, &QPushButton::clicked, this, &Design3dDock::addSketchPoint);
    connect(lineBtn, &QPushButton::clicked, this, &Design3dDock::addSketchLine);

    buttonsRow->addWidget(xyBtn);
    buttonsRow->addWidget(xzBtn);
    buttonsRow->addWidget(yzBtn);
    buttonsRow->addWidget(pointBtn);
    buttonsRow->addWidget(lineBtn);
    sketchLayout->addLayout(buttonsRow);

    sceneLayout->addWidget(sketchGroup);
}

void Design3dDock::refreshSketchUi() {
    if (!sketchPlaneCombo_) return;

    sketchPlaneCombo_->blockSignals(true);
    sketchPlaneCombo_->clear();

    if (!scene_) {
        sketchPlaneCombo_->setEnabled(false);
        sketchPlaneCombo_->blockSignals(false);
        return;
    }

    scene_->ensureDefaultSketchPlanes();
    const auto &planes = scene_->sketches().planes();
    const int activePlaneId = scene_->activeSketchPlaneId();

    int activeIndex = -1;
    for (int i = 0; i < planes.size(); ++i) {
        const auto &plane = planes[i];
        const QString label = plane.name.isEmpty()
            ? QStringLiteral("Plane %1").arg(i + 1)
            : plane.name;
        sketchPlaneCombo_->addItem(label, plane.id);
        if (plane.id == activePlaneId) {
            activeIndex = i;
        }
    }

    sketchPlaneCombo_->setEnabled(!planes.isEmpty());
    if (activeIndex >= 0) {
        sketchPlaneCombo_->setCurrentIndex(activeIndex);
    } else if (!planes.isEmpty()) {
        sketchPlaneCombo_->setCurrentIndex(0);
    }

    sketchPlaneCombo_->blockSignals(false);
}

void Design3dDock::onSketchPlaneChanged(int index) {
    if (!scene_ || !sketchPlaneCombo_) return;
    if (index < 0 || index >= sketchPlaneCombo_->count()) return;

    bool ok = false;
    const int planeId = sketchPlaneCombo_->itemData(index).toInt(&ok);
    if (!ok) return;
    if (planeId < 0) return;
    if (!scene_->setActiveSketchPlaneId(planeId)) return;

    emit sceneModified();
}

void Design3dDock::addSketchPlaneXY() {
    if (!scene_) return;
    const int index = scene_->sketches().ensureStandardPlane(SketchPlanePreset3d::XY);
    const auto &planes = scene_->sketches().planes();
    if (index >= 0 && index < planes.size()) {
        scene_->setActiveSketchPlaneId(planes[index].id);
    }
    refreshSketchUi();
    emit sceneModified();
}

void Design3dDock::addSketchPlaneXZ() {
    if (!scene_) return;
    const int index = scene_->sketches().ensureStandardPlane(SketchPlanePreset3d::XZ);
    const auto &planes = scene_->sketches().planes();
    if (index >= 0 && index < planes.size()) {
        scene_->setActiveSketchPlaneId(planes[index].id);
    }
    refreshSketchUi();
    emit sceneModified();
}

void Design3dDock::addSketchPlaneYZ() {
    if (!scene_) return;
    const int index = scene_->sketches().ensureStandardPlane(SketchPlanePreset3d::YZ);
    const auto &planes = scene_->sketches().planes();
    if (index >= 0 && index < planes.size()) {
        scene_->setActiveSketchPlaneId(planes[index].id);
    }
    refreshSketchUi();
    emit sceneModified();
}

void Design3dDock::addSketchPoint() {
    if (!scene_) return;
    scene_->ensureDefaultSketchPlanes();

    const int activePlaneId = scene_->activeSketchPlaneId();
    QVector3D point(0, 0, 0);
    for (const auto &plane : scene_->sketches().planes()) {
        if (plane.id != activePlaneId) continue;
        point = plane.origin;
        break;
    }

    if (scene_->addSketchPointOnActivePlane(point) < 0) return;

    QJsonObject detail;
    detail[QStringLiteral("planeId")] = activePlaneId;
    detail[QStringLiteral("x")] = point.x();
    detail[QStringLiteral("y")] = point.y();
    detail[QStringLiteral("z")] = point.z();
    scene_->addFeature(QStringLiteral("sketch"), QStringLiteral("Add Sketch Point"), -1,
                       QString::fromUtf8(QJsonDocument(detail).toJson(QJsonDocument::Compact)), -1, {});

    refreshSketchUi();
    refreshTimelineUi();
    if (canvas_) canvas_->update();
    emit sceneModified();
}

void Design3dDock::addSketchLine() {
    if (!scene_) return;
    scene_->ensureDefaultSketchPlanes();

    const int activePlaneId = scene_->activeSketchPlaneId();
    QVector3D a(-10, 0, 0);
    QVector3D b(10, 0, 0);
    for (const auto &plane : scene_->sketches().planes()) {
        if (plane.id != activePlaneId) continue;
        const QVector3D axis = plane.xAxis.normalized();
        a = plane.origin - axis * 10.0f;
        b = plane.origin + axis * 10.0f;
        break;
    }

    if (scene_->addSketchLineOnActivePlane(a, b) < 0) return;

    QJsonObject detail;
    detail[QStringLiteral("planeId")] = activePlaneId;
    detail[QStringLiteral("ax")] = a.x();
    detail[QStringLiteral("ay")] = a.y();
    detail[QStringLiteral("az")] = a.z();
    detail[QStringLiteral("bx")] = b.x();
    detail[QStringLiteral("by")] = b.y();
    detail[QStringLiteral("bz")] = b.z();
    scene_->addFeature(QStringLiteral("sketch"), QStringLiteral("Add Sketch Line"), -1,
                       QString::fromUtf8(QJsonDocument(detail).toJson(QJsonDocument::Compact)), -1, {});

    refreshSketchUi();
    refreshTimelineUi();
    if (canvas_) canvas_->update();
    emit sceneModified();
}

} // namespace laserapp

#endif // !defined(__ANDROID__)
