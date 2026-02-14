#pragma once

#include <QVector>
#include <QPointF>
#include "svg_structured.h"

namespace geargen {

// Generate internal gear ring as a single SvgShape (outer circle + inner toothed contour)
laserapp::SvgShape makeInternalGearRing(int teeth,
                                       double moduleMm,
                                       double pressureAngleDeg,
                                       double backlashMm,
                                       double clearanceMm,
                                       double rimMm);

} // namespace geargen
