#include "pch.h"
#include "canvas_3d_widget.h"

#include <QAction>
#include <QActionGroup>
#include <QGraphicsDropShadowEffect>
#include <QHBoxLayout>
#include <QMenu>
#include <QPainter>
#include <QToolBar>
#include <QToolButton>
#include <functional>
#include <cmath>

#if !defined(__ANDROID__)

namespace laserapp {

static QIcon makeIconFrame(const std::function<void(QPainter&)> &drawFn) {
    QPixmap pix(32, 32);
    pix.fill(Qt::transparent);
    QPainter painter(&pix);
    painter.setRenderHint(QPainter::Antialiasing, true);
    drawFn(painter);
    return QIcon(pix);
}

static QIcon makeCubeIcon(const QColor &c) {
    return makeIconFrame([c](QPainter &p) {
        p.setPen(QPen(c, 1.7));
        p.setBrush(QColor(c.red(), c.green(), c.blue(), 28));
        QPolygonF top;
        top << QPointF(9, 10) << QPointF(16, 6) << QPointF(23, 10) << QPointF(16, 14);
        QPolygonF front;
        front << QPointF(9, 10) << QPointF(16, 14) << QPointF(16, 22) << QPointF(9, 18);
        QPolygonF side;
        side << QPointF(16, 14) << QPointF(23, 10) << QPointF(23, 18) << QPointF(16, 22);
        p.drawPolygon(top);
        p.drawPolygon(front);
        p.drawPolygon(side);
    });
}

static QIcon makeTargetIcon(const QColor &c) {
    return makeIconFrame([c](QPainter &p) {
        p.setPen(QPen(c, 1.8));
        p.setBrush(Qt::NoBrush);
        p.drawEllipse(QPointF(16, 16), 8, 8);
        p.drawEllipse(QPointF(16, 16), 4, 4);
        p.drawLine(QPointF(16, 5), QPointF(16, 10));
        p.drawLine(QPointF(16, 22), QPointF(16, 27));
        p.drawLine(QPointF(5, 16), QPointF(10, 16));
        p.drawLine(QPointF(22, 16), QPointF(27, 16));
    });
}

static QIcon makeManufactureIcon(const QColor &c) {
    return makeIconFrame([c](QPainter &p) {
        p.setPen(QPen(c, 1.6));
        p.setBrush(Qt::NoBrush);

        p.drawRect(QRectF(7, 15, 18, 10));
        p.drawRect(QRectF(9, 17, 3, 6));
        p.drawRect(QRectF(14, 17, 3, 6));
        p.drawRect(QRectF(19, 17, 3, 6));

        p.drawRect(QRectF(10, 9, 4, 4));
        p.drawLine(QPointF(12, 9), QPointF(12, 6));
        p.drawLine(QPointF(16, 9), QPointF(16, 6));
        p.drawLine(QPointF(20, 9), QPointF(20, 6));
    });
}

static QIcon makeModeIcon(bool faceMode, const QColor &c) {
    return makeIconFrame([faceMode, c](QPainter &p) {
        p.setPen(QPen(c, 1.7));
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(QRectF(7, 7, 18, 18), 3, 3);
        if (faceMode) {
            p.drawLine(QPointF(9, 23), QPointF(23, 9));
            p.drawLine(QPointF(11, 9), QPointF(23, 9));
            p.drawLine(QPointF(23, 9), QPointF(23, 21));
        } else {
            p.drawRect(QRectF(10, 10, 12, 12));
            p.drawLine(QPointF(10, 16), QPointF(22, 16));
            p.drawLine(QPointF(16, 10), QPointF(16, 22));
        }
    });
}

static QIcon makeViewAxisIcon(const QPointF &dir, const QColor &c) {
    return makeIconFrame([dir, c](QPainter &p) {
        p.setPen(QPen(c, 1.8));
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(QRectF(7, 7, 18, 18), 3, 3);
        const QPointF center(16, 16);
        QPointF tip = center + dir * 8.0;
        QPointF from = center - dir * 5.0;
        p.drawLine(from, tip);
        const qreal angle = std::atan2(-(tip.y() - from.y()), tip.x() - from.x());
        const qreal h = 4.0;
        QPointF a = tip - QPointF(std::cos(angle - 0.55) * h, -std::sin(angle - 0.55) * h);
        QPointF b = tip - QPointF(std::cos(angle + 0.55) * h, -std::sin(angle + 0.55) * h);
        QPolygonF tri;
        tri << tip << a << b;
        p.setBrush(c);
        p.drawPolygon(tri);
    });
}

static QIcon makeProjectionIcon(bool ortho, const QColor &c) {
    return makeIconFrame([ortho, c](QPainter &p) {
        p.setPen(QPen(c, 1.7));
        p.setBrush(Qt::NoBrush);
        if (ortho) {
            p.drawRect(QRectF(8, 8, 16, 16));
            p.drawLine(QPointF(8, 8), QPointF(24, 8));
            p.drawLine(QPointF(8, 24), QPointF(24, 24));
        } else {
            QPolygonF frustum;
            frustum << QPointF(11, 8) << QPointF(21, 8) << QPointF(25, 24) << QPointF(7, 24);
            p.drawPolygon(frustum);
            p.drawLine(QPointF(16, 4), QPointF(16, 8));
        }
    });
}

static QIcon makeShadingIcon(ViewportShading mode, const QColor &c) {
    return makeIconFrame([mode, c](QPainter &p) {
        p.setPen(QPen(c, 1.6));
        if (mode == ViewportShading::Wireframe) {
            p.setBrush(Qt::NoBrush);
            p.drawRect(QRectF(8, 8, 16, 16));
            p.drawLine(QPointF(8, 16), QPointF(24, 16));
            p.drawLine(QPointF(16, 8), QPointF(16, 24));
        } else if (mode == ViewportShading::Solid) {
            p.setBrush(QColor(c.red(), c.green(), c.blue(), 80));
            p.drawRoundedRect(QRectF(8, 8, 16, 16), 3, 3);
        } else {
            QLinearGradient grad(8, 8, 24, 24);
            grad.setColorAt(0, QColor(210, 220, 240));
            grad.setColorAt(1, QColor(c.red(), c.green(), c.blue(), 110));
            p.setBrush(grad);
            p.drawRoundedRect(QRectF(8, 8, 16, 16), 3, 3);
            p.setPen(QPen(QColor(240, 245, 255, 180), 1.2));
            p.drawLine(QPointF(10, 12), QPointF(14, 10));
        }
    });
}

static QIcon makeStressIcon(const QColor &c) {
    return makeIconFrame([c](QPainter &p) {
        p.setRenderHint(QPainter::Antialiasing, true);
        QLinearGradient grad(8, 8, 24, 24);
        grad.setColorAt(0.0, QColor(36, 102, 245));
        grad.setColorAt(0.5, QColor(240, 216, 72));
        grad.setColorAt(1.0, QColor(224, 68, 54));
        p.setBrush(grad);
        p.setPen(QPen(c, 1.2));
        p.drawRoundedRect(QRectF(8, 8, 16, 16), 3, 3);
    });
}

void Canvas3dWidget::createOverlayCompartments() {
    if (sceneOverlayButton_) return;

    const qreal uiScale = qBound<qreal>(1.0, devicePixelRatioF(), 1.45);
    const auto S = [uiScale](int px) { return qMax(1, int(qRound(px * uiScale))); };

    const QColor accent(130, 205, 255);
    const QColor soft(150, 165, 188);

    viewAllOverlayAction_ = new QAction(makeCubeIcon(accent), QStringLiteral("View All"), this);
    connect(viewAllOverlayAction_, &QAction::triggered, this, &Canvas3dWidget::viewAll);

    focusOverlayAction_ = new QAction(makeTargetIcon(accent), QStringLiteral("Focus Selection"), this);
    connect(focusOverlayAction_, &QAction::triggered, this, &Canvas3dWidget::focusSelected);

    manufactureOverlayAction_ = new QAction(makeManufactureIcon(accent), QStringLiteral("Manufacture"), this);
    connect(manufactureOverlayAction_, &QAction::triggered, this, [this]() {
        emit manufactureOverlayRequested();
    });

    modeOverlayAction_ = new QAction(makeModeIcon(false, accent), QStringLiteral("Toggle Edit Mode"), this);
    modeOverlayAction_->setCheckable(true);
    connect(modeOverlayAction_, &QAction::triggered, this, [this]() {
        if (faceMode_) {
            exitFaceMode();
            setActiveTool(Tool3d::Select);
            return;
        }

        if (scene_ && !scene_->selectedIndices().isEmpty()) {
            enterFaceMode(scene_->selectedIndices().first());
            setActiveTool(Tool3d::FaceSelect);
        }
    });

    viewFrontOverlayAction_ = new QAction(makeViewAxisIcon(QPointF(0.0, -1.0), accent), QStringLiteral("Front View"), this);
    connect(viewFrontOverlayAction_, &QAction::triggered, this, &Canvas3dWidget::viewFront);

    viewTopOverlayAction_ = new QAction(makeViewAxisIcon(QPointF(0.0, -1.0), QColor(170, 220, 255)), QStringLiteral("Top View"), this);
    connect(viewTopOverlayAction_, &QAction::triggered, this, &Canvas3dWidget::viewTop);

    projectionOverlayAction_ = new QAction(makeProjectionIcon(false, soft), QStringLiteral("Toggle Perspective / Orthographic"), this);
    projectionOverlayAction_->setCheckable(true);
    connect(projectionOverlayAction_, &QAction::triggered, this, &Canvas3dWidget::toggleOrthoPersp);

    viewRightOverlayAction_ = new QAction(makeViewAxisIcon(QPointF(1.0, 0.0), accent), QStringLiteral("Right View"), this);
    connect(viewRightOverlayAction_, &QAction::triggered, this, &Canvas3dWidget::viewRight);

    auto *shadeGroup = new QActionGroup(this);
    shadeGroup->setExclusive(true);

    wireOverlayAction_ = new QAction(makeShadingIcon(ViewportShading::Wireframe, soft), QStringLiteral("Wireframe Shading"), this);
    wireOverlayAction_->setCheckable(true);
    shadeGroup->addAction(wireOverlayAction_);
    connect(wireOverlayAction_, &QAction::triggered, this, [this]() { setViewportShading(ViewportShading::Wireframe); });

    solidOverlayAction_ = new QAction(makeShadingIcon(ViewportShading::Solid, soft), QStringLiteral("Solid Shading"), this);
    solidOverlayAction_->setCheckable(true);
    shadeGroup->addAction(solidOverlayAction_);
    connect(solidOverlayAction_, &QAction::triggered, this, [this]() { setViewportShading(ViewportShading::Solid); });

    materialOverlayAction_ = new QAction(makeShadingIcon(ViewportShading::Material, soft), QStringLiteral("Material Shading"), this);
    materialOverlayAction_->setCheckable(true);
    shadeGroup->addAction(materialOverlayAction_);
    connect(materialOverlayAction_, &QAction::triggered, this, [this]() { setViewportShading(ViewportShading::Material); });

    stressOverlayAction_ = new QAction(makeStressIcon(soft), QStringLiteral("Stress Overlay"), this);
    stressOverlayAction_->setCheckable(true);
    connect(stressOverlayAction_, &QAction::toggled, this, [this](bool checked) {
        setStressOverlayEnabled(checked);
        if (!checked) {
            setStressAnimationEnabled(false);
        } else {
            emit sceneOverlayRequested();
        }
        syncOverlayState();
    });

    stressAnimateAction_ = new QAction(makeTargetIcon(soft), QStringLiteral("Animate Stress"), this);
    stressAnimateAction_->setCheckable(true);
    connect(stressAnimateAction_, &QAction::toggled, this, [this](bool checked) {
        setStressAnimationEnabled(checked);
    });

    stressPresetAction_ = new QAction(makeCubeIcon(soft), QStringLiteral("Stress Preset"), this);
    connect(stressPresetAction_, &QAction::triggered, this, [this]() {
        StressMaterialPreset next = StressMaterialPreset::Acrylic;
        switch (stressMaterialPreset_) {
        case StressMaterialPreset::Acrylic:
            next = StressMaterialPreset::Aluminum;
            break;
        case StressMaterialPreset::Aluminum:
            next = StressMaterialPreset::Steel;
            break;
        case StressMaterialPreset::Steel:
            next = StressMaterialPreset::Acrylic;
            break;
        }
        setStressMaterialPreset(next);
    });

    syncOverlayState();

    auto *gizmoMenu = new QMenu(this);
    auto *generatorsMenu = gizmoMenu->addMenu(makeCubeIcon(accent), QStringLiteral("Parametric Generators"));
    auto *fastenersMenu = generatorsMenu->addMenu(QStringLiteral("Fasteners"));
    auto *fixturesMenu = generatorsMenu->addMenu(QStringLiteral("Fixtures"));
    auto *enclosuresMenu = generatorsMenu->addMenu(QStringLiteral("Enclosures"));
    generatorsMenu->addSeparator();

    fastenersMenu->addAction(QStringLiteral("Tube Spacer…"), this, [this]() {
        emit parametricGeneratorRequested(QStringLiteral("tube_spacer"));
    });
    fastenersMenu->addAction(QStringLiteral("Standoff Pillar…"), this, [this]() {
        emit parametricGeneratorRequested(QStringLiteral("standoff_pillar"));
    });
    fastenersMenu->addAction(QStringLiteral("Pulley Blank…"), this, [this]() {
        emit parametricGeneratorRequested(QStringLiteral("pulley_blank"));
    });

    fixturesMenu->addAction(QStringLiteral("Corner Bracket…"), this, [this]() {
        emit parametricGeneratorRequested(QStringLiteral("corner_bracket"));
    });
    fixturesMenu->addAction(QStringLiteral("Cable Clip…"), this, [this]() {
        emit parametricGeneratorRequested(QStringLiteral("cable_clip"));
    });
    fixturesMenu->addAction(QStringLiteral("Knob Grip…"), this, [this]() {
        emit parametricGeneratorRequested(QStringLiteral("knob_grip"));
    });
    fixturesMenu->addAction(QStringLiteral("Camera Riser Block…"), this, [this]() {
        emit parametricGeneratorRequested(QStringLiteral("camera_riser_block"));
    });

    auto *mechanicalMenu = generatorsMenu->addMenu(QStringLiteral("Mechanical"));
    mechanicalMenu->addAction(QStringLiteral("Spur Gear…"), this, [this]() {
        emit parametricGeneratorRequested(QStringLiteral("spur_gear"));
    });
    mechanicalMenu->addAction(QStringLiteral("Helical Gear…"), this, [this]() {
        emit parametricGeneratorRequested(QStringLiteral("helical_gear"));
    });
    mechanicalMenu->addAction(QStringLiteral("Worm Gear…"), this, [this]() {
        emit parametricGeneratorRequested(QStringLiteral("worm_gear"));
    });
    mechanicalMenu->addAction(QStringLiteral("Bevel Gear…"), this, [this]() {
        emit parametricGeneratorRequested(QStringLiteral("bevel_gear"));
    });

    enclosuresMenu->addAction(QStringLiteral("Vent Panel…"), this, [this]() {
        emit parametricGeneratorRequested(QStringLiteral("vent_panel"));
    });
    enclosuresMenu->addAction(QStringLiteral("Domed Cap…"), this, [this]() {
        emit parametricGeneratorRequested(QStringLiteral("domed_cap"));
    });

    generatorsMenu->addAction(makeManufactureIcon(accent), QStringLiteral("Plate with Center Hole…"), this, [this]() {
        emit plateWithCenterHoleRequested();
    });
    generatorsMenu->addAction(makeStressIcon(accent), QStringLiteral("Mekiwu Idea: Bloom Coaster (Generate + Print)…"), this, [this]() {
        emit mekiwuParametricIdeaRequested();
    });

    gizmoMenu->addAction(makeTargetIcon(accent), QStringLiteral("Viewport Sketch Workspace…"), this, [this]() {
        emit viewportSketchWorkspaceRequested();
    });
    gizmoMenu->addSeparator();
    gizmoMenu->addAction(makeStressIcon(accent), QStringLiteral("Mekiwu Idea: Bloom Coaster (Generate + Print)…"), this, [this]() {
        emit mekiwuParametricIdeaRequested();
    });
    gizmoMenu->addAction(makeManufactureIcon(accent), QStringLiteral("Create Plate with Center Hole…"), this, [this]() {
        emit plateWithCenterHoleRequested();
    });
    gizmoMenu->addSeparator();
    gizmoMenu->addAction(makeCubeIcon(accent), QStringLiteral("Scene / Properties Panel"), this, [this]() {
        emit sceneOverlayRequested();
    });
    gizmoMenu->addAction(makeTargetIcon(accent), QStringLiteral("Sketch Panel"), this, [this]() {
        emit sketchOverlayRequested();
    });
    gizmoMenu->addSeparator();
    gizmoMenu->addSection(QStringLiteral("View"));
    gizmoMenu->addAction(viewAllOverlayAction_);
    gizmoMenu->addAction(focusOverlayAction_);
    gizmoMenu->addAction(viewFrontOverlayAction_);
    gizmoMenu->addAction(viewRightOverlayAction_);
    gizmoMenu->addAction(viewTopOverlayAction_);
    gizmoMenu->addAction(projectionOverlayAction_);
    gizmoMenu->addAction(modeOverlayAction_);
    gizmoMenu->addSeparator();
    gizmoMenu->addSection(QStringLiteral("Shading"));
    gizmoMenu->addAction(wireOverlayAction_);
    gizmoMenu->addAction(solidOverlayAction_);
    gizmoMenu->addAction(materialOverlayAction_);
    gizmoMenu->addSeparator();
    gizmoMenu->addSection(QStringLiteral("Stress"));
    gizmoMenu->addAction(stressOverlayAction_);
    gizmoMenu->addAction(stressAnimateAction_);
    gizmoMenu->addAction(stressPresetAction_);
    gizmoMenu->addSeparator();
    gizmoMenu->addSection(QStringLiteral("Workspace"));
    gizmoMenu->addAction(manufactureOverlayAction_);

    sceneOverlayButton_ = new QToolButton(this);
    sceneOverlayButton_->setObjectName(QStringLiteral("Canvas3dSceneOverlayButton"));
    sceneOverlayButton_->setIcon(makeCubeIcon(accent));
    sceneOverlayButton_->setToolTip(QStringLiteral("Gizmo Menu"));
    sceneOverlayButton_->setCursor(Qt::PointingHandCursor);
    sceneOverlayButton_->setToolButtonStyle(Qt::ToolButtonIconOnly);
    sceneOverlayButton_->setIconSize(QSize(S(14), S(14)));
    sceneOverlayButton_->setPopupMode(QToolButton::InstantPopup);
    sceneOverlayButton_->setMenu(gizmoMenu);
    sceneOverlayButton_->setStyleSheet(QStringLiteral(
        "QToolButton#Canvas3dSceneOverlayButton {"
        "  color: rgba(188, 210, 236, 0.95);"
        "  background: rgba(10, 14, 22, 0.76);"
        "  border: 1px solid rgba(64, 180, 255, 0.28);"
        "  border-radius: %1px;"
        "  min-width: %2px;"
        "  min-height: %3px;"
        "  padding: %4px;"
        "}"
        "QToolButton#Canvas3dSceneOverlayButton:hover {"
        "  background: rgba(18, 26, 40, 0.88);"
        "  border: 1px solid rgba(96, 198, 255, 0.42);"
        "}"
        "QToolButton#Canvas3dSceneOverlayButton:pressed {"
        "  background: rgba(24, 34, 52, 0.95);"
        "}"
    ).arg(S(8)).arg(S(30)).arg(S(30)).arg(S(4)));
    sceneOverlayButton_->show();
    sceneOverlayButton_->raise();
}

void Canvas3dWidget::layoutOverlayCompartments() {
    if (toolCompartment_) {
        const int topOffset = qMax(8, hudReservedTop_ + 6);
        const int bottomMargin = qMax(10, hudReservedBottom_ + 8);
        const int availableHeight = qMax(120, height() - topOffset - bottomMargin);
        toolCompartment_->setGeometry(8, topOffset, toolCompartment_->width(), availableHeight);
        toolCompartment_->raise();
    }

    if (viewportCompartment_) {
        viewportCompartment_->adjustSize();
        const int compartmentW = viewportCompartment_->width();
        const int compartmentH = viewportCompartment_->height();
        const int topOffset = qMax(8, hudReservedTop_ + 6);
        const int sideMargin = 10;
        int x = (width() - compartmentW) / 2;
        int y = topOffset;

        if (toolCompartment_ && toolCompartment_->isVisible()) {
            const QRect viewportRect(x, y, compartmentW, compartmentH);
            const QRect toolRect = toolCompartment_->geometry();
            if (viewportRect.intersects(toolRect)) {
                const int rightOfTool = toolRect.right() + 10;
                if (rightOfTool + compartmentW <= width() - sideMargin) {
                    x = rightOfTool;
                } else {
                    y = toolRect.bottom() + 10;
                }
            }
        }

        x = qBound(sideMargin, x, qMax(sideMargin, width() - compartmentW - sideMargin));
        y = qBound(topOffset, y, qMax(topOffset, height() - compartmentH - sideMargin));
        viewportCompartment_->move(x, y);
        viewportCompartment_->raise();
    }

    if (sceneOverlayButton_) {
        sceneOverlayButton_->adjustSize();

        const int margin = 14;
        int topClearance = qMax(36, hudReservedTop_);
        if (viewportCompartment_ && viewportCompartment_->isVisible()) {
            topClearance = qMax(topClearance, viewportCompartment_->geometry().bottom() + 10);
        }

        int x = width() - hudReservedRight_ - sceneOverlayButton_->width() - margin;
        int y = topClearance + margin;

        x = qBound(margin, x, qMax(margin, width() - sceneOverlayButton_->width() - margin));
        y = qBound(margin, y, qMax(margin, height() - sceneOverlayButton_->height() - margin));

        sceneOverlayButton_->move(x, y);
        sceneOverlayButton_->raise();
        sceneOverlayButton_->show();
    }
}

void Canvas3dWidget::syncOverlayState() {
    if (modeOverlayAction_) {
        modeOverlayAction_->setChecked(faceMode_);
        modeOverlayAction_->setIcon(makeModeIcon(faceMode_, QColor(150, 165, 188)));
        modeOverlayAction_->setToolTip(faceMode_
            ? QStringLiteral("Exit Face Mode (Tab)")
            : QStringLiteral("Enter Face Mode (Tab)"));
    }

    if (projectionOverlayAction_) {
        const bool ortho = orthoProjection_;
        projectionOverlayAction_->setChecked(ortho);
        projectionOverlayAction_->setIcon(makeProjectionIcon(ortho, QColor(150, 165, 188)));
    }

    if (wireOverlayAction_) wireOverlayAction_->setChecked(viewportShading_ == ViewportShading::Wireframe);
    if (solidOverlayAction_) solidOverlayAction_->setChecked(viewportShading_ == ViewportShading::Solid);
    if (materialOverlayAction_) materialOverlayAction_->setChecked(viewportShading_ == ViewportShading::Material);
    if (stressOverlayAction_) stressOverlayAction_->setChecked(stressOverlayEnabled_);
    if (stressAnimateAction_) stressAnimateAction_->setChecked(stressAnimationEnabled_);
    const bool stressDetailsVisible = stressOverlayEnabled_;
    if (stressAnimateAction_) stressAnimateAction_->setVisible(stressDetailsVisible);
    if (stressPresetAction_) stressPresetAction_->setVisible(stressDetailsVisible);
    if (stressPresetAction_) {
        QString presetLabel = QStringLiteral("Aluminum");
        switch (stressMaterialPreset_) {
        case StressMaterialPreset::Acrylic:
            presetLabel = QStringLiteral("Acrylic");
            break;
        case StressMaterialPreset::Aluminum:
            presetLabel = QStringLiteral("Aluminum");
            break;
        case StressMaterialPreset::Steel:
            presetLabel = QStringLiteral("Steel");
            break;
        }
        stressPresetAction_->setToolTip(QStringLiteral("Stress Preset (default / apply to selection): %1 (click to cycle)").arg(presetLabel));
    }
}

} // namespace laserapp

#endif // !defined(__ANDROID__)
