// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include <QString>
#include <QStringList>
#include <QPolygonF>
#include "svg_structured.h"

namespace misc_helpers {
    QString padSerialValue(int value, int digits);
    QStringList splitWsComma(const QString &s);
    bool tryParseViewBoxRect(const QString &viewBox, QRectF &out);
    void applyTransformToShape(laserapp::SvgShape &shape, const QTransform &t);
    double polygonArea(const QPolygonF &poly);
    bool pointInTriangle(const QPointF &p, const QPointF &a, const QPointF &b, const QPointF &c);
    QVector<int> triangulatePolygon(QPolygonF poly);
}

// Backwards-compatible inline wrappers
inline QString padSerialValue(int value, int digits) { return misc_helpers::padSerialValue(value, digits); }
inline QStringList splitWsComma(const QString &s) { return misc_helpers::splitWsComma(s); }
inline bool tryParseViewBoxRect(const QString &viewBox, QRectF &out) { return misc_helpers::tryParseViewBoxRect(viewBox, out); }
inline void applyTransformToShape(laserapp::SvgShape &shape, const QTransform &t) { return misc_helpers::applyTransformToShape(shape, t); }
inline double polygonArea(const QPolygonF &poly) { return misc_helpers::polygonArea(poly); }
inline bool pointInTriangle(const QPointF &p, const QPointF &a, const QPointF &b, const QPointF &c) { return misc_helpers::pointInTriangle(p,a,b,c); }
inline QVector<int> triangulatePolygon(QPolygonF poly) { return misc_helpers::triangulatePolygon(std::move(poly)); }
