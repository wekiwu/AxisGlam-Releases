// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include <QtCore/QString>
#include <QtCore/QStringList>
#include <QtCore/QPointF>
#include <QtGui/QPolygonF>
#include <QtGui/QPainterPath>
#include "gcode_export.h"
#include "svg_structured.h"

namespace laserapp {

// Vector path rendering functions

void emitPolylineLaser(QStringList &lines,
					   const QPolygonF &poly,
					   double rapid,
					   double feed,
					   int powerS,
					   bool emitPower,
					   bool useM4,
					   bool absolute,
					   QPointF &curMm,
					   double leadInMm,
					   double leadOutMm,
					   double dashOnMm,
					   double dashOffMm,
					   double cornerRampMm,
					   int cornerPowerS,
					   double cornerFeedScale);

void emitPolylineLaserWithMaxOnTime(QStringList &lines,
									const QPolygonF &poly,
									double rapid,
									double feed,
									int powerS,
									bool emitPower,
									bool useM4,
									double maxOnSec,
									bool absolute,
									QPointF &curMm,
									double leadInMm,
									double leadOutMm,
									double dashOnMm,
									double dashOffMm,
									double cornerRampMm,
									int cornerPowerS,
									double cornerFeedScale);

void emitPolylineSpindle(QStringList &lines, const QPolygonF &poly, const GcodeSettings &s, bool absolute, QPointF &curMm);

void emitPolylineSpindleWithFeed(QStringList &lines, const QPolygonF &poly, double rapid, double feed, bool absolute, QPointF &curMm);

QPainterPath shapeToScenePath(const SvgShape &shape);

double signedAreaPoly(const QPolygonF &polyClosed);

bool pointJustInsideClosedRing(const QPolygonF &polyClosed, QPointF &out);

void emitPathAsPolylinesLaserWithSettings(QStringList &lines,
										  const QPainterPath &pathSvgScene,
										  const ViewBox &vb,
										  const GcodeSettings &s,
										  double rapid,
										  double feed,
										  int powerS,
										  bool useM4,
										  bool emitPower,
										  double simplifyEps,
										  double kerfOffsetMm,
										  double leadInMm,
										  double leadOutMm,
										  double dashOnMm,
										  double dashOffMm,
										  double cornerRampMm,
										  int cornerPowerS,
										  double cornerFeedScale,
										  bool reverse,
										  bool absolute,
										  QPointF &curMm);

void appendSpindleMode(QStringList &lines, bool useM4, int sVal);

int clampPowerS(int powerS, int minPowerS, int maxPowerS);

bool anyClosedSubpath(const QPainterPath &pathSvgScene);

void collectScanlineIntersections(const QPolygonF &polyClosed, double y, QVector<double> &xs);

void emitPathAsFillLaserWithSettings(QStringList &lines,
									 const QPainterPath &pathSvgScene,
									 const ViewBox &vb,
									 const GcodeSettings &s,
									 double rapid,
									 double feed,
									 int powerS,
									 bool useM4,
									 bool bidirectional,
									 double hatchSpacingMm,
									 bool gradientEnabled,
									 double gradientStartS,
									 double gradientEndS,
									 bool emitPower,
									 bool absolute,
									 QPointF &curMm);

void emitPathAsPolylinesSpindleWithSettings(QStringList &lines,
											const QPainterPath &pathSvgScene,
											const ViewBox &vb,
											const GcodeSettings &s,
											double rapid,
											double feed,
											double simplifyEps,
											double kerfOffsetMm,
											bool reverse,
											bool absolute,
											QPointF &curMm);

} // namespace laserapp
