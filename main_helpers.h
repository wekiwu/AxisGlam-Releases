// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include <QString>
#include <QApplication>
#include <QIcon>
#include <QPalette>
#include <QPainterPath>
#include <QPolygonF>
#include <QImage>
#include <QSize>
#include <QRectF>
#include <QRect>
#include <QWidget>

namespace main_helpers {

QString getCrashLogPath();
void installCrashHandler();

QString getAutoSavePath();
QString getAutoSaveBackupPath();
void logAppEvent(const QString &event);

QList<QPolygonF> pathPolygonsPreferFill(const QPainterPath &p);
QRect cropRectPixels01(const QSize &sz, const QRectF &crop01In);
QString imageToPngDataUrl(const QImage &img);

QIcon toolIconFor(const QString &tool, const QPalette &pal);
void applyFuturisticTheme(QApplication &app);

QPolygonF rdpSimplify(const QPolygonF &in, double epsilon);

// Safe replacements for QPainterPath boolean ops that crash in Qt 6 on Windows
// when paths contain bezier curves (addEllipse, addRoundedRect, arcTo, addText, etc.).
// These tessellate via toSubpathPolygons() (safe) then delegate to Clipper2.
QPainterPath safeSimplify(const QPainterPath &path);
QPainterPath safeDiff(const QPainterPath &subject, const QPainterPath &clip);
QPainterPath safeIntersect(const QPainterPath &subject, const QPainterPath &clip);
QPainterPath safeUnite(const QPainterPath &a, const QPainterPath &b);
// Clip open-path line segments (built with moveTo/lineTo) to a closed clip shape.
// Safe replacement for openPaths.intersected(clipShape) when openPaths has no fill.
QPainterPath safeClipOpenPaths(const QPainterPath &openPaths, const QPainterPath &clip);

double signedArea(const QPolygonF &poly);
QPointF polygonCentroid(const QPolygonF &polyClosed);
bool pointInPolygon(const QPointF &pt, const QPolygonF &polyClosed);
QVector<QPolygonF> keepOuterPolygonsOnly(const QVector<QPolygonF> &polys);

int easySetTryImportMaterialParaIntoLibrary(QWidget *parent, int materialParaId);
QString easySetPreferredDeviceModeCode();

} // namespace main_helpers
