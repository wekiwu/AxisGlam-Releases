#include "pch.h"
#include "canvas_3d_widget.h"

#include <QAction>
#include <QActionGroup>
#include <QGraphicsDropShadowEffect>
#include <QHBoxLayout>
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

static QIcon makeSketchIcon(const QColor &c) {
    return makeIconFrame([c](QPainter &p) {
        p.setRenderHint(QPainter::Antialiasing, true);
        p.setPen(QPen(c, 1.6));
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(QRectF(7, 7, 18, 18), 3, 3);
        p.drawLine(QPointF(10, 22), QPointF(21, 11));
        p.drawLine(QPointF(18.5, 10), QPointF(22, 13.5));
        p.drawLine(QPointF(9, 23), QPointF(12.5, 19.5));
    });
}

void Canvas3dWidget::createOverlayCompartments() {
    if (viewportCompartment_) return;

    const qreal uiScale = qBound<qreal>(1.0, devicePixelRatioF(), 1.45);
    const auto S = [uiScale](int px) { return qMax(1, int(qRound(px * uiScale))); };

    viewportCompartment_ = new QWidget(this);
    viewportCompartment_->setObjectName(QStringLiteral("Canvas3dViewportCompartment"));
    viewportCompartment_->setAttribute(Qt::WA_StyledBackground, true);
    viewportCompartment_->setProperty("compartmentIgnoreDismiss", true);
    viewportCompartment_->setStyleSheet(QStringLiteral(
        "QWidget#Canvas3dViewportCompartment {"
        " background: qlineargradient(x1:0, y1:0, x2:0, y2:1,"
        "   stop:0 rgba(18, 22, 32, 0.95), stop:0.5 rgba(12, 16, 24, 0.93),"
        "   stop:1 rgba(8, 10, 18, 0.90));"
        " border: 1px solid rgba(64, 180, 255, 0.18);"
        " border-top: 1px solid rgba(100, 200, 255, 0.25);"
        " border-radius: 10px;"
        "}"
    ));

    auto *shadow = new QGraphicsDropShadowEffect(viewportCompartment_);
    shadow->setBlurRadius(18);
    shadow->setOffset(0, 2);
    shadow->setColor(QColor(0, 0, 0, 90));
    viewportCompartment_->setGraphicsEffect(shadow);

    auto *layout = new QHBoxLayout(viewportCompartment_);
    layout->setContentsMargins(S(4), S(3), S(4), S(3));
    layout->setSpacing(0);

    viewportToolbar_ = new QToolBar(viewportCompartment_);
    viewportToolbar_->setMovable(false);
    viewportToolbar_->setFloatable(false);
    viewportToolbar_->setIconSize(QSize(S(16), S(16)));
    viewportToolbar_->setToolButtonStyle(Qt::ToolButtonIconOnly);
    viewportToolbar_->setStyleSheet(QStringLiteral(
        "QToolBar { spacing: %1px; padding: %2px; background: transparent; border: none; }"
        "QToolBar::separator { width: %3px; background: rgba(64,180,255,0.20); margin: %4px %5px; }"
        "QToolButton {"
        "  padding: %6px; border-radius: %7px; min-width: %8px; min-height: %9px;"
        "  border: 1px solid transparent;"
        "}"
        "QToolButton:hover {"
        "  background: rgba(64,180,255,0.10); border: 1px solid rgba(64,180,255,0.28);"
        "}"
        "QToolButton:checked {"
        "  background: rgba(64,180,255,0.18); border: 1px solid rgba(64,180,255,0.56);"
        "}"
    ).arg(S(2)).arg(S(2)).arg(S(8)).arg(S(3)).arg(S(2)).arg(S(3)).arg(S(7)).arg(S(26)).arg(S(26)));
    layout->addWidget(viewportToolbar_);

    const QColor accent(130, 205, 255);
    const QColor soft(150, 165, 188);

    viewAllOverlayAction_ = viewportToolbar_->addAction(makeCubeIcon(accent), QStringLiteral("View All"));
    connect(viewAllOverlayAction_, &QAction::triggered, this, &Canvas3dWidget::viewAll);

    focusOverlayAction_ = viewportToolbar_->addAction(makeTargetIcon(accent), QStringLiteral("Focus Selection"));
    connect(focusOverlayAction_, &QAction::triggered, this, &Canvas3dWidget::focusSelected);

    manufactureOverlayAction_ = viewportToolbar_->addAction(makeManufactureIcon(accent), QStringLiteral("Manufacture"));
    connect(manufactureOverlayAction_, &QAction::triggered, this, [this]() {
        emit manufactureOverlayRequested();
    });

    modeOverlayAction_ = viewportToolbar_->addAction(makeModeIcon(false, accent), QStringLiteral("Toggle Edit Mode"));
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

    viewportToolbar_->addSeparator();

    viewFrontOverlayAction_ = viewportToolbar_->addAction(makeViewAxisIcon(QPointF(0.0, -1.0), accent), QStringLiteral("Front View"));
    connect(viewFrontOverlayAction_, &QAction::triggered, this, &Canvas3dWidget::viewFront);

    viewRightOverlayAction_ = viewportToolbar_->addAction(makeViewAxisIcon(QPointF(1.0, 0.0), accent), QStringLiteral("Right View"));
    connect(viewRightOverlayAction_, &QAction::triggered, this, &Canvas3dWidget::viewRight);

    viewTopOverlayAction_ = viewportToolbar_->addAction(makeViewAxisIcon(QPointF(0.0, -1.0), QColor(170, 220, 255)), QStringLiteral("Top View"));
    connect(viewTopOverlayAction_, &QAction::triggered, this, &Canvas3dWidget::viewTop);

    projectionOverlayAction_ = viewportToolbar_->addAction(makeProjectionIcon(false, soft), QStringLiteral("Toggle Perspective / Orthographic"));
    projectionOverlayAction_->setCheckable(true);
    connect(projectionOverlayAction_, &QAction::triggered, this, &Canvas3dWidget::toggleOrthoPersp);

    viewportToolbar_->addSeparator();

    auto *shadeGroup = new QActionGroup(viewportToolbar_);
    shadeGroup->setExclusive(true);

    wireOverlayAction_ = viewportToolbar_->addAction(makeShadingIcon(ViewportShading::Wireframe, soft), QStringLiteral("Wireframe Shading"));
    wireOverlayAction_->setCheckable(true);
    shadeGroup->addAction(wireOverlayAction_);
    connect(wireOverlayAction_, &QAction::triggered, this, [this]() { setViewportShading(ViewportShading::Wireframe); });

    solidOverlayAction_ = viewportToolbar_->addAction(makeShadingIcon(ViewportShading::Solid, soft), QStringLiteral("Solid Shading"));
    solidOverlayAction_->setCheckable(true);
    shadeGroup->addAction(solidOverlayAction_);
    connect(solidOverlayAction_, &QAction::triggered, this, [this]() { setViewportShading(ViewportShading::Solid); });

    materialOverlayAction_ = viewportToolbar_->addAction(makeShadingIcon(ViewportShading::Material, soft), QStringLiteral("Material Shading"));
    materialOverlayAction_->setCheckable(true);
    shadeGroup->addAction(materialOverlayAction_);
    connect(materialOverlayAction_, &QAction::triggered, this, [this]() { setViewportShading(ViewportShading::Material); });

    viewportToolbar_->addSeparator();

    stressOverlayAction_ = viewportToolbar_->addAction(makeStressIcon(soft), QStringLiteral("Stress Overlay"));
    stressOverlayAction_->setCheckable(true);
    connect(stressOverlayAction_, &QAction::toggled, this, [this](bool checked) {
        setStressOverlayEnabled(checked);
    });

    stressAnimateAction_ = viewportToolbar_->addAction(makeTargetIcon(soft), QStringLiteral("Animate Stress"));
    stressAnimateAction_->setCheckable(true);
    connect(stressAnimateAction_, &QAction::toggled, this, [this](bool checked) {
        setStressAnimationEnabled(checked);
    });

    stressPresetAction_ = viewportToolbar_->addAction(makeCubeIcon(soft), QStringLiteral("Stress Preset"));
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

    if (!sceneOverlayButton_) {
        sceneOverlayButton_ = new QToolButton(this);
        sceneOverlayButton_->setObjectName(QStringLiteral("Canvas3dSceneOverlayButton"));
        sceneOverlayButton_->setText(QStringLiteral("Scene"));
        sceneOverlayButton_->setIcon(makeCubeIcon(accent));
        sceneOverlayButton_->setToolTip(QStringLiteral("Toggle Scene Compartment"));
        sceneOverlayButton_->setCursor(Qt::PointingHandCursor);
        sceneOverlayButton_->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        sceneOverlayButton_->setIconSize(QSize(S(14), S(14)));
        sceneOverlayButton_->setStyleSheet(QStringLiteral(
            "QToolButton#Canvas3dSceneOverlayButton {"
            "  color: rgba(188, 210, 236, 0.95);"
            "  background: rgba(10, 14, 22, 0.84);"
            "  border: 1px solid rgba(64, 180, 255, 0.34);"
            "  border-radius: %1px;"
            "  padding: %2px %3px;"
            "}"
            "QToolButton#Canvas3dSceneOverlayButton:hover {"
            "  background: rgba(18, 26, 40, 0.92);"
            "  border: 1px solid rgba(96, 198, 255, 0.54);"
            "}"
            "QToolButton#Canvas3dSceneOverlayButton:pressed {"
            "  background: rgba(24, 34, 52, 0.95);"
            "}"
        ).arg(S(7)).arg(S(3)).arg(S(7)));
        connect(sceneOverlayButton_, &QToolButton::clicked, this, [this]() {
            emit sceneOverlayRequested();
        });
    }

    if (!sketchOverlayButton_) {
        sketchOverlayButton_ = new QToolButton(this);
        sketchOverlayButton_->setObjectName(QStringLiteral("Canvas3dSketchOverlayButton"));
        sketchOverlayButton_->setText(QStringLiteral("Sketch"));
        sketchOverlayButton_->setIcon(makeSketchIcon(accent));
        sketchOverlayButton_->setToolTip(QStringLiteral("Open Sketch Compartment"));
        sketchOverlayButton_->setCursor(Qt::PointingHandCursor);
        sketchOverlayButton_->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        sketchOverlayButton_->setIconSize(QSize(S(14), S(14)));
        sketchOverlayButton_->setStyleSheet(QStringLiteral(
            "QToolButton#Canvas3dSketchOverlayButton {"
            "  color: rgba(188, 210, 236, 0.95);"
            "  background: rgba(10, 14, 22, 0.84);"
            "  border: 1px solid rgba(64, 180, 255, 0.34);"
            "  border-radius: %1px;"
            "  padding: %2px %3px;"
            "}"
            "QToolButton#Canvas3dSketchOverlayButton:hover {"
            "  background: rgba(18, 26, 40, 0.92);"
            "  border: 1px solid rgba(96, 198, 255, 0.54);"
            "}"
            "QToolButton#Canvas3dSketchOverlayButton:pressed {"
            "  background: rgba(24, 34, 52, 0.95);"
            "}"
        ).arg(S(7)).arg(S(3)).arg(S(7)));
        connect(sketchOverlayButton_, &QToolButton::clicked, this, [this]() {
            emit sketchOverlayRequested();
        });
    }

    viewportCompartment_->show();
    viewportCompartment_->raise();
}

void Canvas3dWidget::layoutOverlayCompartments() {
    if (toolCompartment_) {
        const int topOffset = qMax(8, hudReservedTop_ + 6);
        toolCompartment_->move(8, topOffset);
        toolCompartment_->raise();
    }

    if (viewportCompartment_) {
        viewportCompartment_->adjustSize();
        const int compartmentW = viewportCompartment_->width();
        const int topOffset = qMax(8, hudReservedTop_ + 6);
        const int sideMargin = 10;
        int x = (width() - compartmentW) / 2;
        int y = topOffset;

        const int minX = sideMargin;
        const int maxX = qMax(minX, width() - compartmentW - sideMargin);
        x = qBound(minX, x, maxX);

        if (toolCompartment_ && toolCompartment_->isVisible()) {
            QRect toolRect = toolCompartment_->geometry().adjusted(-8, -8, 8, 8);
            QRect viewportRect(x, y, compartmentW, viewportCompartment_->height());
            if (viewportRect.intersects(toolRect)) {
                const int rightOfTool = toolRect.right() + 10;
                if (rightOfTool + compartmentW <= width() - sideMargin) {
                    x = rightOfTool;
                } else {
                    y = toolRect.bottom() + 10;
                }
            }
        }

        viewportCompartment_->move(x, y);
        viewportCompartment_->raise();
    }

    if (sceneOverlayButton_) {
        sceneOverlayButton_->adjustSize();

        const int gSize = qMin(80, qMin(width(), height()) / 4);
        const int margin = 14;
        const int labelHeadroom = 18;
        int topClearance = qMax(36, hudReservedTop_);
        if (viewportCompartment_ && viewportCompartment_->isVisible()) {
            topClearance = qMax(topClearance, viewportCompartment_->geometry().bottom() + 16);
        }

        int x = width() - hudReservedRight_ - sceneOverlayButton_->width() - margin;
        int y = topClearance + labelHeadroom + margin + gSize + 8;

        x = qBound(margin, x, qMax(margin, width() - sceneOverlayButton_->width() - margin));
        y = qBound(margin, y, qMax(margin, height() - sceneOverlayButton_->height() - margin));

        sceneOverlayButton_->move(x, y);
        sceneOverlayButton_->raise();
        sceneOverlayButton_->show();

        if (sketchOverlayButton_) {
            sketchOverlayButton_->adjustSize();
            const int sketchX = x;
            int sketchY = y + sceneOverlayButton_->height() + 8;
            sketchY = qBound(margin, sketchY, qMax(margin, height() - sketchOverlayButton_->height() - margin));
            sketchOverlayButton_->move(sketchX, sketchY);
            sketchOverlayButton_->raise();
            sketchOverlayButton_->show();
        }
    } else if (sketchOverlayButton_) {
        sketchOverlayButton_->hide();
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
