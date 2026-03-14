// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include <QtCore/QString>
#include <QtCore/QVector>
#include <QtCore/QHash>
#include <QtCore/QChar>
#include <QtCore/QPointF>

#include "gcode_preview_view.h"
#include "gcode_export.h"

// Remove G-code comments from a line: handles parentheses comments and inline ';' comments.
QString stripGcodeComments(QString s);

// Backwards-compatible wrapper (keeps previous name).
inline QString stripParenComments(QString s) { return stripGcodeComments(std::move(s)); }

// Parsed GCode words from a single line
struct GcodeWords {
	QVector<double> g;         // G-codes (e.g., G0, G1, G2, G3)
	QVector<int> m;            // M-codes (e.g., M3, M4, M5)
	QHash<QChar, double> p;    // Parameters (e.g., X, Y, Z, I, J, R, F, S)
};

// Parse a GCode line (uppercase, comments stripped) into GcodeWords
GcodeWords parseGcodeWords(const QString &lineUpperNoComments);

// Helper: compute counter-clockwise angle delta from a0 to a1 (in radians)
double ccwAngleDelta(double a0, double a1);

// Helper: compute clockwise angle delta from a0 to a1 (in radians)
double cwAngleDelta(double a0, double a1);

// Compute arc center from radius R, start point p0, end point p1, and direction (ccw)
// Returns true if successful, with outCenter set to the computed center
bool computeArcCenterFromR(const QPointF &p0, const QPointF &p1, double r, bool ccw, QPointF &outCenter);

// Parse GCode into a vector of segments for preview rendering.
// maxSegments/maxLines are safety caps to keep previews responsive on huge files.
QVector<GcodePreviewSegment> parseGcodeForPreview(const QString &gcode,
										 int maxSegments = 250000,
										 int maxLines = 300000,
										 bool *truncatedOut = nullptr);

// Estimate GCode execution time, travel distance, energy usage, and per-layer statistics
GcodeEstimate estimateGcode(const QString &gcode, const laserapp::GcodeSettings &settings, int machineLaserWatts);
