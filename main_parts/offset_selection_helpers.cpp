// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "main_parts/offset_selection_helpers.h"
#include "main_parts/offset_helpers.h"

namespace main_parts::offset_selection_helpers {

QVector<QPainterPath> computeOffsetPreviews(const QVector<QVector<QPolygonF>> &perShapePolys,
                                           const QVector<double> &deltasMm,
                                           CornerStyle cornerStyle,
                                           double miterLimit,
                                           double simplifyMm,
                                           const QVector<Qt::FillRule> &fillRules,
                                           double kScale) {
    QVector<QPainterPath> out;
    const qsizetype n = perShapePolys.size();
    out.reserve(n);
    for (qsizetype i = 0; i < n; ++i) {
        double d = 0.0;
        if (i < deltasMm.size()) d = deltasMm[i];
        Qt::FillRule fr = Qt::WindingFill;
        if (i < fillRules.size()) fr = fillRules[i];
        const QPainterPath p = main_parts::offset_helpers::computeOffsetFromClosedPolygons(perShapePolys[i], d, cornerStyle, miterLimit, simplifyMm, fr, kScale);
        out.push_back(p);
    }
    return out;
}

} // namespace main_parts::offset_selection_helpers
