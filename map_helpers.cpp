// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "map_helpers.h"
#include <cmath>
#include <algorithm>

namespace map_helpers {

double clampLat(double lat) {
    const double lim = 85.05112878;
    return std::clamp(lat, -lim, lim);
}

double wrapLon(double lon) {
    while (lon < -180.0) lon += 360.0;
    while (lon > 180.0) lon -= 360.0;
    return lon;
}

QPointF latLonToPixel(double lat, double lon, int zoom) {
    const double PI = std::acos(-1.0);
    const double n = std::pow(2.0, zoom);
    const double x = (lon + 180.0) / 360.0 * n * 256.0;
    const double latRad = lat * PI / 180.0;
    const double y = (1.0 - std::log(std::tan(latRad) + 1.0 / std::cos(latRad)) / PI) / 2.0 * n * 256.0;
    return QPointF(x, y);
}

QPointF pixelToLatLon(const QPointF &p, int zoom) {
    const double PI = std::acos(-1.0);
    const double n = std::pow(2.0, zoom);
    const double lon = (p.x() / (n * 256.0)) * 360.0 - 180.0;
    const double y = PI * (1.0 - 2.0 * (p.y() / (n * 256.0)));
    const double lat = std::atan(std::sinh(y)) * 180.0 / PI;
    return QPointF(lon, lat);
}

} // namespace map_helpers
