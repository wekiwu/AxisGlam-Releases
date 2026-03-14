// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "main_parts/offset_selection_utils.h"
#include "main_parts/offset_helpers.h"
#include "main_helpers.h"

namespace main_parts::offset_selection_utils {

SelectionOffsetInputs buildSelectionOffsetInputs(const laserapp::SvgDocument &doc,
                                                const QVector<int> &selected,
                                                bool outerOnlyEnabled,
                                                bool autoIO,
                                                double d_mm,
                                                double kerfMm,
                                                double kScale,
                                                const std::function<QPainterPath(const laserapp::SvgShape &)> &shapeToScenePathFn) {
    SelectionOffsetInputs out;
    out.perShapePolys.reserve(selected.size());
    out.selectedOrder.reserve(selected.size());

    // First pass: gather closed polygons per shape and record original indices.
    for (int idx : selected) {
        if (idx < 0 || idx >= doc.shapes.size()) continue;
        const laserapp::SvgShape &s = doc.shapes[idx];
        if (s.type == laserapp::SvgShapeType::Image || s.type == laserapp::SvgShapeType::Text) continue;
        QPainterPath scenePath = shapeToScenePathFn(s);
        const QList<QPolygonF> polys = main_helpers::pathPolygonsPreferFill(scenePath);
        QVector<QPolygonF> closedPolys;
        closedPolys.reserve(polys.size());
        for (const QPolygonF &polyIn : polys) {
            if (polyIn.size() < 3) continue;
            QPolygonF poly = polyIn;
            if (poly.first() != poly.last()) poly.push_back(poly.first());
            if (poly.size() < 4) continue;
            closedPolys.push_back(poly);
        }
        if (closedPolys.isEmpty()) continue;
                if (outerOnlyEnabled) {
                    closedPolys = main_helpers::keepOuterPolygonsOnly(closedPolys);
                    if (closedPolys.isEmpty()) continue;
                }
        out.perShapePolys.push_back(std::move(closedPolys));
        out.selectedOrder.push_back(idx);
    }

    if (out.perShapePolys.isEmpty()) return out;

    // Compute hole classification if requested.
    QVector<bool> isHole;
    if (autoIO) {
        isHole = main_parts::offset_helpers::computeIsHoleForPolygons(out.perShapePolys);
    }

    // Determine magnitude (fallback to kerf/2 if autoIO and magnitude==0)
    double magnitudeMm = std::abs(d_mm);
    if (autoIO && (magnitudeMm <= 0.0) && kerfMm > 0.0) magnitudeMm = 0.5 * kerfMm;

    // Fill deltas and fillRules vectors.
    out.deltasMm.reserve(out.perShapePolys.size());
    out.fillRules.reserve(out.perShapePolys.size());
    for (qsizetype i = 0; i < out.perShapePolys.size(); ++i) {
        double deltaForShape = d_mm;
        if (autoIO) {
            const bool hole = (i < isHole.size()) ? isHole[i] : false;
            deltaForShape = (hole ? -magnitudeMm : magnitudeMm);
        }
        out.deltasMm.push_back(deltaForShape);
        const int origIdx = out.selectedOrder.value(int(i), -1);
        if (origIdx >= 0 && origIdx < doc.shapes.size()) out.fillRules.push_back(doc.shapes[origIdx].style.fillRule);
        else out.fillRules.push_back(Qt::WindingFill);
    }

    return out;
}

} // namespace main_parts::offset_selection_utils
