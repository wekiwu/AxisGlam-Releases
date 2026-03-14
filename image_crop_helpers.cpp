// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "image_crop_helpers.h"
#include "crop_helpers.h"

QImage applyImageCropIfEnabled(QImage img, const laserapp::SvgShape &shape) {
    if (shape.type != laserapp::SvgShapeType::Image) {
        return img;
    }
    if (!shape.cropEnabled) {
        return img;
    }
    if (img.isNull() || img.width() <= 0 || img.height() <= 0) {
        return img;
    }
    const QRect px = cropRectPixels01(img.size(), shape.cropRect01);
    if (!px.isValid() || px.width() <= 0 || px.height() <= 0) {
        return img;
    }
    if (px == QRect(0, 0, img.width(), img.height())) {
        return img;
    }
    return img.copy(px);
}
