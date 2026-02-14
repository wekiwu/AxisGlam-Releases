#pragma once

#include <QImage>
#include "svg_structured.h"

// Apply crop rectangle (if enabled) to an image for a given shape.
QImage applyImageCropIfEnabled(QImage img, const laserapp::SvgShape &shape);
