#include "preview_helpers.h"
#include "svg_structured.h"
#include "svg_view.h"
#include <QPainterPath>
#include <QTransform>
#include <QTimer>

namespace preview_helpers {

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
) {
    if (!preview || !preview->isStructuredMode()) return;
    if (rows <= 0 || cols <= 0 || (rows == 1 && cols == 1)) {
        preview->clearExternalPreview(owner, QStringLiteral("array"));
        return;
    }
    const double stepX = previewBounds.width() + hSpacing;
    const double stepY = previewBounds.height() + vSpacing;
    if (!(stepX > 0.0) || !(stepY > 0.0)) {
        preview->clearExternalPreview(owner, QStringLiteral("array"));
        return;
    }
    QPainterPath acc;
    for (int row = 0; row < rows; ++row) {
        for (int col = 0; col < cols; ++col) {
            if (row == 0 && col == 0) continue;
            const QPointF offset(col * stepX, row * stepY);
            const QTransform xf = QTransform::fromTranslate(offset.x(), offset.y());
            for (int idx : selIndices) {
                if (idx < 0 || idx >= doc.shapes.size()) continue;
                laserapp::SvgShape s = doc.shapes[idx];
                applyTransformFn(s, xf);
                const QPainterPath p = shapeToScenePathFn(s);
                if (!p.isEmpty()) acc.addPath(p);
            }
        }
    }
    if (acc.isEmpty()) {
        preview->clearExternalPreview(owner, QStringLiteral("array"));
        return;
    }
    QColor previewColor = highlightColor;
    previewColor.setAlpha(210);
    preview->setExternalPreview(owner, QStringLiteral("array"), QVector<QPainterPath>{acc}, QVector<QColor>{previewColor}, false);
}

std::function<void()> makePreviewScheduler(QObject *owner, const std::function<void()> &task, int delayMs) {
    QTimer *t = new QTimer(owner);
    t->setSingleShot(true);
    QObject::connect(t, &QTimer::timeout, owner, [task]() {
        if (task) task();
    });
    return [t, delayMs]() {
        if (t) t->start(delayMs);
    };
}

} // namespace preview_helpers
