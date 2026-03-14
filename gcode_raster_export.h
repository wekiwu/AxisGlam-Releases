// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include <QtCore/QString>
#include <QtCore/QStringList>
#include <QtCore/QPointF>
#include "gcode_export.h"
#include "svg_structured.h"

namespace laserapp {

void emitImageRasterLaser(QStringList &lines,
						const SvgShape &shape,
						const ViewBox &vb,
						const GcodeSettings &s,
						double rapid,
						double feed,
						int maxPowerS,
						bool useM4,
						bool bidirectional,
						bool absolute,
						QPointF &curMm,
						double &curZ,
						QStringList &warnings);

QPointF mapImageLocalToSvgScene(const SvgShape &shape, const QPointF &pLocal);

} // namespace laserapp
