#pragma once

#include <QRectF>
#include <QVector>
#include <QPainterPath>
#include <functional>

namespace laserapp { struct SvgDocument; struct SvgShape; }
class QObject;
class SvgView;

namespace preview_helpers {
    // Update the external preview for an array/grid copy.
    void updateArrayPreview(
        SvgView *preview,
        QObject *owner,
        const laserapp::SvgDocument &doc,
        const QVector<int> &selIndices,
        const QRectF &previewBounds,
        int rows,
        int cols,
        double hSpacing,
        double vSpacing,
        const std::function<QPainterPath(const laserapp::SvgShape &)> &shapeToScenePathFn,
        const std::function<void(laserapp::SvgShape &, const QTransform &)> &applyTransformFn,
        const QColor &highlightColor
    );

    // Create a scheduling callable that starts a single-shot QTimer
    // which invokes `task` after `delayMs` milliseconds. The timer
    // is parented to `owner` so its lifetime is managed by Qt.
    std::function<void()> makePreviewScheduler(QObject *owner, const std::function<void()> &task, int delayMs);
}
