// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "design_3d_dock.h"

#include "canvas_3d_widget.h"
#include "scene_3d_document.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QEvent>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>
#include <QtMath>

#include <cmath>


namespace laserapp {

namespace {

bool resolveSketchPlaneAxes(const Scene3dDocument *scene,
                           int entityId,
                           QVector3D *xAxisOut,
                           QVector3D *yAxisOut) {
    if (!scene || !xAxisOut || !yAxisOut) return false;
    const int planeId = scene->sketchPlaneIdForEntity(entityId);
    if (planeId < 0) return false;

    for (const auto &plane : scene->sketches().planes()) {
        if (plane.id != planeId) continue;
        QVector3D xAxis = plane.xAxis;
        QVector3D yAxis = plane.yAxis;
        if (xAxis.lengthSquared() < 1e-8f || yAxis.lengthSquared() < 1e-8f) return false;
        xAxis.normalize();
        yAxis.normalize();
        *xAxisOut = xAxis;
        *yAxisOut = yAxis;
        return true;
    }
    return false;
}

} // namespace

void Design3dDock::buildSketchUi(QVBoxLayout *sceneLayout, QWidget *sceneTab) {
    if (!sceneLayout || !sceneTab) return;

    auto *sketchGroup = new QGroupBox(QStringLiteral("Sketch"), sceneTab);
    sketchGroup->setToolTip(QStringLiteral(
        "Sketch editing tips:\n"
        "- Drag points/line endpoints in canvas or edit A/B/Length/Angle here.\n"
        "- Axis snap toggle: Backslash (\\).\n"
        "- After each committed sketch edit, the status bar shows: Next Undo: <label>.\n"
        "- Press Ctrl+Z to verify the undone action matches that label."));
    auto *sketchLayout = new QVBoxLayout(sketchGroup);
    sketchLayout->setContentsMargins(6, 6, 6, 6);
    sketchLayout->setSpacing(4);

    sketchModeLabel_ = new QLabel(QStringLiteral("Sketch Mode: Idle"), sketchGroup);
    sketchLayout->addWidget(sketchModeLabel_);

    sketchShortcutHintLabel_ = new QLabel(
        QStringLiteral("Fast keys: P Point · L Line · Q Next Plane · \\ Axis Snap · Esc Cancel"),
        sketchGroup);
    sketchShortcutHintLabel_->setWordWrap(true);
    sketchLayout->addWidget(sketchShortcutHintLabel_);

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

    sketchUndoHintLabel_ = new QLabel(
        QStringLiteral("Undo check: after a committed sketch edit, status shows 'Next Undo: <label>' — press Ctrl+Z to verify."),
        sketchGroup);
    sketchUndoHintLabel_->setWordWrap(true);
    sketchUndoHintLabel_->setVisible(false);
    sketchLayout->addWidget(sketchUndoHintLabel_);

        auto *snapRow = new QHBoxLayout();
        sketchGridSnapCheck_ = new QCheckBox(QStringLiteral("Grid Snap"), sketchGroup);
        sketchGridSnapStep_ = new QDoubleSpinBox(sketchGroup);
        sketchGridSnapStep_->setRange(0.001, 9999.0);
        sketchGridSnapStep_->setDecimals(3);
        sketchGridSnapStep_->setSingleStep(0.1);
        sketchGridSnapStep_->setSuffix(QStringLiteral(" mm"));
        connect(sketchGridSnapCheck_, &QCheckBox::toggled,
            this, &Design3dDock::onSketchSnapSettingsChanged);
        connect(sketchGridSnapStep_, qOverload<double>(&QDoubleSpinBox::valueChanged),
            this, &Design3dDock::onSketchSnapSettingsChanged);
        snapRow->addWidget(sketchGridSnapCheck_);
        snapRow->addWidget(sketchGridSnapStep_, 1);
        sketchLayout->addLayout(snapRow);

    auto *selectedGroup = new QGroupBox(QStringLiteral("Selected Entity"), sketchGroup);
    auto *selectedForm = new QFormLayout(selectedGroup);
    selectedForm->setContentsMargins(6, 6, 6, 6);
    selectedForm->setSpacing(4);

    sketchEntityLabel_ = new QLabel(QStringLiteral("none"), selectedGroup);
    selectedForm->addRow(QStringLiteral("Type"), sketchEntityLabel_);

    auto makeCoordSpin = [this, selectedGroup]() {
        auto *s = new QDoubleSpinBox(selectedGroup);
        s->setRange(-99999.0, 99999.0);
        s->setDecimals(3);
        s->setSingleStep(0.1);
        connect(s, qOverload<double>(&QDoubleSpinBox::valueChanged),
                this, &Design3dDock::onSketchEntityCoordinatesChanged);
        connect(s, &QDoubleSpinBox::editingFinished,
            this, &Design3dDock::onSketchEntityEditingFinished);
        s->installEventFilter(this);
        return s;
    };

    auto *aRow = new QHBoxLayout();
    sketchAX_ = makeCoordSpin();
    sketchAY_ = makeCoordSpin();
    sketchAZ_ = makeCoordSpin();
    aRow->addWidget(new QLabel(QStringLiteral("X"), selectedGroup));
    aRow->addWidget(sketchAX_);
    aRow->addWidget(new QLabel(QStringLiteral("Y"), selectedGroup));
    aRow->addWidget(sketchAY_);
    aRow->addWidget(new QLabel(QStringLiteral("Z"), selectedGroup));
    aRow->addWidget(sketchAZ_);
    selectedForm->addRow(QStringLiteral("A"), aRow);

    auto *bRow = new QHBoxLayout();
    sketchBX_ = makeCoordSpin();
    sketchBY_ = makeCoordSpin();
    sketchBZ_ = makeCoordSpin();
    bRow->addWidget(new QLabel(QStringLiteral("X"), selectedGroup));
    bRow->addWidget(sketchBX_);
    bRow->addWidget(new QLabel(QStringLiteral("Y"), selectedGroup));
    bRow->addWidget(sketchBY_);
    bRow->addWidget(new QLabel(QStringLiteral("Z"), selectedGroup));
    bRow->addWidget(sketchBZ_);
    selectedForm->addRow(QStringLiteral("B"), bRow);

        auto makeLineSpin = [this, selectedGroup]() {
        auto *s = new QDoubleSpinBox(selectedGroup);
        connect(s, qOverload<double>(&QDoubleSpinBox::valueChanged),
            this, &Design3dDock::onSketchLineParametersChanged);
        connect(s, &QDoubleSpinBox::editingFinished,
            this, &Design3dDock::onSketchEntityEditingFinished);
        s->installEventFilter(this);
        return s;
        };

        sketchLineLength_ = makeLineSpin();
        sketchLineLength_->setRange(0.001, 999999.0);
        sketchLineLength_->setDecimals(3);
        sketchLineLength_->setSingleStep(0.1);
        sketchLineLength_->setSuffix(QStringLiteral(" mm"));
        selectedForm->addRow(QStringLiteral("Length"), sketchLineLength_);

        sketchLineAngleDeg_ = makeLineSpin();
        sketchLineAngleDeg_->setRange(-360.0, 360.0);
        sketchLineAngleDeg_->setDecimals(2);
        sketchLineAngleDeg_->setSingleStep(1.0);
        sketchLineAngleDeg_->setSuffix(QStringLiteral(" deg"));
        selectedForm->addRow(QStringLiteral("Angle"), sketchLineAngleDeg_);

    sketchLayout->addWidget(selectedGroup);

    sceneLayout->addWidget(sketchGroup);
}

void Design3dDock::refreshSketchUi() {
    if (!sketchPlaneCombo_) return;

    auto setSketchEditorsEnabled = [this](bool aEnabled, bool bEnabled) {
        for (auto *s : {sketchAX_, sketchAY_, sketchAZ_}) {
            if (s) s->setEnabled(aEnabled);
        }
        for (auto *s : {sketchBX_, sketchBY_, sketchBZ_}) {
            if (s) s->setEnabled(bEnabled);
        }
        if (sketchLineLength_) sketchLineLength_->setEnabled(bEnabled);
        if (sketchLineAngleDeg_) sketchLineAngleDeg_->setEnabled(bEnabled);
    };

    sketchPlaneCombo_->blockSignals(true);
    sketchPlaneCombo_->clear();

    if (!scene_) {
        sketchPlaneCombo_->setEnabled(false);
        if (sketchGridSnapCheck_) sketchGridSnapCheck_->setEnabled(false);
        if (sketchGridSnapStep_) sketchGridSnapStep_->setEnabled(false);
        if (sketchUndoHintLabel_) sketchUndoHintLabel_->setVisible(false);
        if (sketchModeLabel_) sketchModeLabel_->setText(QStringLiteral("Sketch Mode: Idle"));
        if (sketchEntityLabel_) {
            sketchEntityLabel_->setText(QStringLiteral("none"));
        }
        blockSketchSignals_ = true;
        for (auto *s : {sketchAX_, sketchAY_, sketchAZ_, sketchBX_, sketchBY_, sketchBZ_, sketchLineLength_, sketchLineAngleDeg_, sketchGridSnapStep_}) {
            if (s) s->setValue(0.0);
        }
        if (sketchGridSnapCheck_) sketchGridSnapCheck_->setChecked(false);
        blockSketchSignals_ = false;
        sketchEditDirty_ = false;
        sketchEditEntityId_ = -1;
        setSketchEditorsEnabled(false, false);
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

    blockSketchSignals_ = true;
    if (sketchGridSnapCheck_) sketchGridSnapCheck_->setEnabled(canvas_ != nullptr);
    if (sketchGridSnapStep_) sketchGridSnapStep_->setEnabled(canvas_ != nullptr && sketchGridSnapCheck_ && sketchGridSnapCheck_->isChecked());
    if (canvas_ && sketchGridSnapCheck_ && sketchGridSnapStep_) {
        sketchGridSnapCheck_->setChecked(canvas_->sketchGridSnapEnabled());
        sketchGridSnapStep_->setValue(canvas_->sketchGridSnapStep());
        sketchGridSnapStep_->setEnabled(sketchGridSnapCheck_->isChecked());
    }
    if (sketchEntityLabel_) {
        sketchEntityLabel_->setText(QStringLiteral("none"));
    }

    const int selectedSketchEntityId = scene_->selectedSketchEntityId();
    const auto *entity = selectedSketchEntityId >= 0
        ? scene_->sketchEntityById(selectedSketchEntityId)
        : nullptr;

    if (sketchModeLabel_) {
        if (entity) {
            QString typeLabel = QStringLiteral("Entity");
            switch (entity->type) {
            case SketchEntityType3d::Point: typeLabel = QStringLiteral("Point"); break;
            case SketchEntityType3d::Line: typeLabel = QStringLiteral("Line"); break;
            case SketchEntityType3d::Circle: typeLabel = QStringLiteral("Circle"); break;
            case SketchEntityType3d::Arc: typeLabel = QStringLiteral("Arc"); break;
            }
            sketchModeLabel_->setText(QStringLiteral("Sketch Mode: Editing #%1 %2").arg(selectedSketchEntityId).arg(typeLabel));
        } else {
            sketchModeLabel_->setText(QStringLiteral("Sketch Mode: Active (no entity selected)"));
        }
    }

    updateSketchUndoHintLabel();

    if (entity && sketchAX_ && sketchAY_ && sketchAZ_ && sketchBX_ && sketchBY_ && sketchBZ_) {
        QString typeLabel = QStringLiteral("Unknown");
        switch (entity->type) {
        case SketchEntityType3d::Point: typeLabel = QStringLiteral("Point"); break;
        case SketchEntityType3d::Line: typeLabel = QStringLiteral("Line"); break;
        case SketchEntityType3d::Circle: typeLabel = QStringLiteral("Circle"); break;
        case SketchEntityType3d::Arc: typeLabel = QStringLiteral("Arc"); break;
        }
        if (sketchEntityLabel_) {
            sketchEntityLabel_->setText(QStringLiteral("#%1 %2").arg(selectedSketchEntityId).arg(typeLabel));
        }

        sketchAX_->setValue(entity->a.x());
        sketchAY_->setValue(entity->a.y());
        sketchAZ_->setValue(entity->a.z());
        sketchBX_->setValue(entity->b.x());
        sketchBY_->setValue(entity->b.y());
        sketchBZ_->setValue(entity->b.z());

        if (entity->type == SketchEntityType3d::Line && sketchLineLength_ && sketchLineAngleDeg_) {
            QVector3D xAxis;
            QVector3D yAxis;
            if (resolveSketchPlaneAxes(scene_, selectedSketchEntityId, &xAxis, &yAxis)) {
                const QVector3D d = entity->b - entity->a;
                const float dx = QVector3D::dotProduct(d, xAxis);
                const float dy = QVector3D::dotProduct(d, yAxis);
                sketchLineLength_->setValue(std::sqrt(double(dx * dx + dy * dy)));
                sketchLineAngleDeg_->setValue(qRadiansToDegrees(std::atan2(double(dy), double(dx))));
            } else {
                sketchLineLength_->setValue((entity->b - entity->a).length());
                sketchLineAngleDeg_->setValue(0.0);
            }
        } else if (sketchLineLength_ && sketchLineAngleDeg_) {
            sketchLineLength_->setValue(0.0);
            sketchLineAngleDeg_->setValue(0.0);
        }

        sketchEditEntityId_ = selectedSketchEntityId;
        setSketchEditorsEnabled(true, entity->type == SketchEntityType3d::Line);
    } else {
        for (auto *s : {sketchAX_, sketchAY_, sketchAZ_, sketchBX_, sketchBY_, sketchBZ_, sketchLineLength_, sketchLineAngleDeg_}) {
            if (s) s->setValue(0.0);
        }
        sketchEditEntityId_ = -1;
        setSketchEditorsEnabled(false, false);
    }
    sketchEditDirty_ = false;
    blockSketchSignals_ = false;

    sketchPlaneCombo_->blockSignals(false);
    syncSceneSectionForContext();
}

void Design3dDock::updateSketchUndoHintLabel() {
    if (!sketchUndoHintLabel_ || !scene_) {
        if (sketchUndoHintLabel_) sketchUndoHintLabel_->setVisible(false);
        return;
    }

    const int selectedSketchEntityId = scene_->selectedSketchEntityId();
    const auto *entity = selectedSketchEntityId >= 0
        ? scene_->sketchEntityById(selectedSketchEntityId)
        : nullptr;
    const bool isEditableSelection = entity
        && (entity->type == SketchEntityType3d::Point || entity->type == SketchEntityType3d::Line);

    sketchUndoHintLabel_->setVisible(isEditableSelection);
    if (!isEditableSelection) return;

    if (entity->type == SketchEntityType3d::Point) {
        sketchUndoHintLabel_->setText(QStringLiteral("Point undo check: after moving point A, status shows 'Next Undo: <label>' — press Ctrl+Z to verify."));
        return;
    }

    const bool lengthAngleMode = (sketchLineLength_ && sketchLineLength_->hasFocus())
        || (sketchLineAngleDeg_ && sketchLineAngleDeg_->hasFocus());
    const QString modeHint = lengthAngleMode
        ? QStringLiteral("Mode: Length/Angle")
        : QStringLiteral("Mode: Endpoint Drag/Numeric");
    sketchUndoHintLabel_->setText(
        QStringLiteral("Line undo check (%1): status shows 'Next Undo: <label>' — press Ctrl+Z to verify.")
            .arg(modeHint));
}

bool Design3dDock::eventFilter(QObject *watched, QEvent *event) {
    if (event && (event->type() == QEvent::FocusIn || event->type() == QEvent::FocusOut)) {
        const bool isSketchEditor = watched == sketchAX_ || watched == sketchAY_ || watched == sketchAZ_
            || watched == sketchBX_ || watched == sketchBY_ || watched == sketchBZ_
            || watched == sketchLineLength_ || watched == sketchLineAngleDeg_;
        if (isSketchEditor) {
            updateSketchUndoHintLabel();
        }
    }
    return QWidget::eventFilter(watched, event);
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

void Design3dDock::onSketchEntityCoordinatesChanged() {
    if (blockSketchSignals_ || !scene_) return;
    if (!sketchAX_ || !sketchAY_ || !sketchAZ_ || !sketchBX_ || !sketchBY_ || !sketchBZ_) return;

    const int entityId = scene_->selectedSketchEntityId();
    if (entityId < 0) return;
    const auto *entity = scene_->sketchEntityById(entityId);
    if (!entity) return;

    QVector3D a(float(sketchAX_->value()), float(sketchAY_->value()), float(sketchAZ_->value()));
    QVector3D b = (entity->type == SketchEntityType3d::Line)
        ? QVector3D(float(sketchBX_->value()), float(sketchBY_->value()), float(sketchBZ_->value()))
        : a;

    if (!scene_->setSketchEntityEndpoints(entityId, a, b)) return;

    if (entity->type == SketchEntityType3d::Line && sketchLineLength_ && sketchLineAngleDeg_) {
        QVector3D xAxis;
        QVector3D yAxis;
        blockSketchSignals_ = true;
        if (resolveSketchPlaneAxes(scene_, entityId, &xAxis, &yAxis)) {
            const QVector3D d = b - a;
            const float dx = QVector3D::dotProduct(d, xAxis);
            const float dy = QVector3D::dotProduct(d, yAxis);
            sketchLineLength_->setValue(std::sqrt(double(dx * dx + dy * dy)));
            sketchLineAngleDeg_->setValue(qRadiansToDegrees(std::atan2(double(dy), double(dx))));
        } else {
            sketchLineLength_->setValue((b - a).length());
        }
        blockSketchSignals_ = false;
    }

    sketchEditDirty_ = true;
    sketchEditEntityId_ = entityId;
    if (canvas_) {
        canvas_->update();
    }
    emit sceneModified();
}

void Design3dDock::onSketchSnapSettingsChanged() {
    if (blockSketchSignals_ || !canvas_) return;
    if (sketchGridSnapCheck_) {
        canvas_->setSketchGridSnapEnabled(sketchGridSnapCheck_->isChecked());
    }
    if (sketchGridSnapStep_) {
        canvas_->setSketchGridSnapStep(sketchGridSnapStep_->value());
        sketchGridSnapStep_->setEnabled(sketchGridSnapCheck_ && sketchGridSnapCheck_->isChecked());
    }
}

void Design3dDock::onSketchLineParametersChanged() {
    if (blockSketchSignals_ || !scene_ || !sketchLineLength_ || !sketchLineAngleDeg_) return;
    const int entityId = scene_->selectedSketchEntityId();
    if (entityId < 0) return;
    const auto *entity = scene_->sketchEntityById(entityId);
    if (!entity || entity->type != SketchEntityType3d::Line) return;

    QVector3D xAxis;
    QVector3D yAxis;
    if (!resolveSketchPlaneAxes(scene_, entityId, &xAxis, &yAxis)) return;

    const float length = float(sketchLineLength_->value());
    const float angleRad = qDegreesToRadians(float(sketchLineAngleDeg_->value()));
    const QVector3D dir = (xAxis * std::cos(double(angleRad)) + yAxis * std::sin(double(angleRad))).normalized();
    if (dir.lengthSquared() < 1e-8f) return;

    const QVector3D a = entity->a;
    const QVector3D b = a + dir * length;
    if (!scene_->setSketchEntityEndpoints(entityId, a, b)) return;

    blockSketchSignals_ = true;
    sketchBX_->setValue(b.x());
    sketchBY_->setValue(b.y());
    sketchBZ_->setValue(b.z());
    blockSketchSignals_ = false;

    sketchEditDirty_ = true;
    sketchEditEntityId_ = entityId;
    if (canvas_) {
        canvas_->update();
    }
    emit sceneModified();
}

void Design3dDock::onSketchEntityEditingFinished() {
    if (blockSketchSignals_ || !scene_ || !sketchEditDirty_) return;

    const int entityId = sketchEditEntityId_ >= 0 ? sketchEditEntityId_ : scene_->selectedSketchEntityId();
    if (entityId < 0) {
        sketchEditDirty_ = false;
        return;
    }

    const auto *entity = scene_->sketchEntityById(entityId);
    if (!entity) {
        sketchEditDirty_ = false;
        return;
    }

    QJsonObject detail;
    detail[QStringLiteral("entityId")] = entityId;
    detail[QStringLiteral("ax")] = entity->a.x();
    detail[QStringLiteral("ay")] = entity->a.y();
    detail[QStringLiteral("az")] = entity->a.z();
    detail[QStringLiteral("bx")] = entity->b.x();
    detail[QStringLiteral("by")] = entity->b.y();
    detail[QStringLiteral("bz")] = entity->b.z();
    scene_->addFeature(QStringLiteral("sketch"),
                       entity->type == SketchEntityType3d::Line
                           ? QStringLiteral("Edit Sketch Line")
                           : QStringLiteral("Edit Sketch Point"),
                       -1,
                       QString::fromUtf8(QJsonDocument(detail).toJson(QJsonDocument::Compact)),
                       -1,
                       {});

    refreshTimelineUi();
    sketchEditDirty_ = false;
    emit sceneModified();
}

} // namespace laserapp

