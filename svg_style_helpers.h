#pragma once

#include "svg_structured.h"
#include <QString>

namespace svg_style_helpers {
    bool svgStyleEqual(const laserapp::SvgStyle &a, const laserapp::SvgStyle &b);
    QString svgStyleKey(const laserapp::SvgStyle &s);
}

inline bool svgStyleEqual(const laserapp::SvgStyle &a, const laserapp::SvgStyle &b) { return svg_style_helpers::svgStyleEqual(a,b); }
inline QString svgStyleKey(const laserapp::SvgStyle &s) { return svg_style_helpers::svgStyleKey(s); }
