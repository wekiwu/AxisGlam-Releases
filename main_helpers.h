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

double signedArea(const QPolygonF &poly);
QPointF polygonCentroid(const QPolygonF &polyClosed);
bool pointInPolygon(const QPointF &pt, const QPolygonF &polyClosed);
QVector<QPolygonF> keepOuterPolygonsOnly(const QVector<QPolygonF> &polys);

int easySetTryImportMaterialParaIntoLibrary(QWidget *parent, int materialParaId);
QString easySetPreferredDeviceModeCode();

} // namespace main_helpers
