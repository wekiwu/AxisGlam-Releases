// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include <QPointF>

namespace map_helpers {
    double clampLat(double lat);
    double wrapLon(double lon);
    QPointF latLonToPixel(double lat, double lon, int zoom);
    QPointF pixelToLatLon(const QPointF &p, int zoom);
}

// Backwards-compatible global inline wrappers
inline double clampLat(double lat) { return map_helpers::clampLat(lat); }
inline double wrapLon(double lon) { return map_helpers::wrapLon(lon); }
inline QPointF latLonToPixel(double lat, double lon, int zoom) { return map_helpers::latLonToPixel(lat, lon, zoom); }
inline QPointF pixelToLatLon(const QPointF &p, int zoom) { return map_helpers::pixelToLatLon(p, zoom); }
