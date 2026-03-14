// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "clipboard_helpers.h"
#include "svg_structured.h"
#include <QDataStream>
#include <QIODevice>

// Local copy of clipboard constants (match values used elsewhere in main.cpp)
constexpr quint32 kClipboardMagic_local = 0x4C41534; // "LAS" + version marker
constexpr quint16 kClipboardVersion_local = 1;

namespace clipboard_helpers {

QByteArray serializeShapesToClipboard(const QVector<laserapp::SvgShape> &shapes) {
    QByteArray out;
    QDataStream ds(&out, QIODevice::WriteOnly);
    ds.setVersion(QDataStream::Qt_6_0);
    ds << kClipboardMagic_local;
    ds << kClipboardVersion_local;
    ds << quint32(shapes.size());
    for (const auto &s : shapes) {
        ds << qint32(s.type);
        ds << s.id;
        ds << s.style.stroke;
        ds << s.style.strokeWidth;
        ds << qint32(s.style.strokeStyle);
        ds << s.style.fill;
        ds << s.style.fillNone;
        ds << qint32(s.style.fillRule);
        ds << s.translate;
        ds << s.transform;
        ds << qint32(s.layerIndex);
        ds << s.hasClipPath;
        ds << s.clipPath;
        ds << s.rect;
        ds << s.p1;
        ds << s.p2;
        ds << s.points;
        ds << s.path;
        ds << s.text;
        ds << s.fontSize;
        ds << s.fontFamily;
        ds << s.textArcRadius;
        ds << s.hasTextArcCenter;
        ds << s.textArcCenter;
        ds << s.href;
        // Crop parameters (for images)
        ds << s.cropEnabled;
        ds << qint32(s.cropPreset);
        ds << s.cropRect01;
    }
    return out;
}

} // namespace clipboard_helpers
