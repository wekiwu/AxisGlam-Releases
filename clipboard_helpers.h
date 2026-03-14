// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include <QByteArray>
#include <QVector>

namespace laserapp { struct SvgShape; }

namespace clipboard_helpers {
    QByteArray serializeShapesToClipboard(const QVector<laserapp::SvgShape> &shapes);
}

// Backwards-compatible global wrapper
inline QByteArray serializeShapesToClipboard(const QVector<laserapp::SvgShape> &shapes) {
    return clipboard_helpers::serializeShapesToClipboard(shapes);
}
