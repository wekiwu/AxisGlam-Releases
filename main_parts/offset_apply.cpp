// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "main_parts/offset_apply.h"

#include <QtCore/QPointF>
#include <QtGui/QTransform>

namespace main_parts::offset_apply {

ApplyResult applyOffsetPreviews(const laserapp::SvgDocument &before, laserapp::SvgDocument &after,
                                const QVector<QPainterPath> &previewPaths, const QVector<int> &previewShapeIndices,
                                bool replaceMode, int startIndex) {
    ApplyResult res;
    res.added = 0;
    res.replaced = 0;
    res.pendingReselectIndices.clear();

    for (qsizetype k = 0; k < previewPaths.size() && k < previewShapeIndices.size(); ++k) {
        const int idx = previewShapeIndices.value(int(k), -1);
        if (idx < 0 || idx >= before.shapes.size() || idx >= after.shapes.size()) continue;
        const laserapp::SvgShape &src = before.shapes[idx];
        if (src.type == laserapp::SvgShapeType::Image || src.type == laserapp::SvgShapeType::Text) continue;
        const QPainterPath &p = previewPaths[int(k)];
        if (p.isEmpty()) continue;
        laserapp::SvgShape out;
        out.type = laserapp::SvgShapeType::Path;
        out.style = src.style;
        out.layerIndex = src.layerIndex;
        out.translate = QPointF(0, 0);
        out.transform = QTransform();
        out.path = p;
        if (replaceMode) {
            after.shapes[idx] = out;
            res.pendingReselectIndices.push_back(idx);
            res.replaced++;
        } else {
            after.shapes.push_back(out);
            res.pendingReselectIndices.push_back(startIndex + res.added);
            res.added++;
        }
    }
    return res;
}

} // namespace main_parts::offset_apply
