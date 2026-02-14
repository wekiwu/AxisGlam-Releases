#pragma once

#include <QRect>
#include <QSize>
#include <QRectF>

// Computes pixel rectangle corresponding to a normalized [0..1] crop rectangle.
QRect cropRectPixels01(const QSize &sz, const QRectF &crop01In);
