// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "svg_style_helpers.h"

namespace svg_style_helpers {

bool svgStyleEqual(const laserapp::SvgStyle &a, const laserapp::SvgStyle &b) {
    return a.stroke.rgba() == b.stroke.rgba()
        && std::abs(a.strokeWidth - b.strokeWidth) < 1e-9
        && a.strokeStyle == b.strokeStyle
        && a.fill.rgba() == b.fill.rgba()
        && a.fillNone == b.fillNone
        && a.fillRule == b.fillRule;
}

QString svgStyleKey(const laserapp::SvgStyle &s) {
    const qint64 sw = (qint64)std::llround(s.strokeWidth * 1000000.0);
    return QStringLiteral("st=%1|sw=%2|ss=%3|fi=%4|fn=%5|fr=%6")
        .arg(uint(s.stroke.rgba()))
        .arg(sw)
        .arg(int(s.strokeStyle))
        .arg(uint(s.fill.rgba()))
        .arg(s.fillNone ? 1 : 0)
        .arg(int(s.fillRule));
}

} // namespace svg_style_helpers
