// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include <QRectF>
#include <QSizeF>
#include <QString>
#include <QVector>

struct ZintVectorResult {
	QVector<QRectF> rects;
	QSizeF logicalSize;
	QString humanReadable;
};

// Encodes `data` using Zint `symbology` (e.g. BARCODE_CODE128/BARCODE_DATAMATRIX)
// and returns vector rectangles in Zint's logical coordinate system.
//
// Notes:
// - Quiet zones are disabled in the Zint output; callers can add their own.
// - `logicalSize` is the Zint vector width/height.
bool zintEncodeToVectorRects(int symbology, const QString &data, bool showHrt, ZintVectorResult &out, QString &outErr);
