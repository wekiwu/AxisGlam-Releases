// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include <QtCore/QVector>
#include <QtGui/QPainterPath>
#include "svg_structured.h"

namespace main_parts::offset_apply {

struct ApplyResult {
    QVector<int> pendingReselectIndices;
    int added = 0;
    int replaced = 0;
};

ApplyResult applyOffsetPreviews(const laserapp::SvgDocument &before, laserapp::SvgDocument &after,
                                const QVector<QPainterPath> &previewPaths, const QVector<int> &previewShapeIndices,
                                bool replaceMode, int startIndex);

} // namespace main_parts::offset_apply
