// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "cross2.h"

double cross2(const QPointF &a, const QPointF &b) {
    return a.x() * b.y() - a.y() * b.x();
}
