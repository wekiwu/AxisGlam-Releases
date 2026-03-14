// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "signed_area.h"

double signedArea(const QPolygonF &poly) {
    if (poly.size() < 3) {
        return 0.0;
    }
    double a = 0.0;
    for (int i = 0; i < poly.size(); ++i) {
        const QPointF p0 = poly[i];
        const QPointF p1 = poly[(i + 1) % poly.size()];
        a += (p0.x() * p1.y()) - (p1.x() * p0.y());
    }
    return 0.5 * a;
}
