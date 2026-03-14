// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "height_map_compensator.h"

#include <QRegularExpression>
#include <QStringList>

#include <algorithm>
#include <cmath>

namespace laserapp {

HeightMapCompensator::HeightMapCompensator(const HeightMap *map)
	: map_(map) {}

HeightMapCompensator::HeightMapCompensator(const HeightMap *map,
                                           const Config &config)
	: map_(map), config_(config) {}

bool HeightMapCompensator::isReady() const {
	return map_ && !map_->isEmpty() && map_->validCount() > 0;
}

double HeightMapCompensator::clampCorrection(double raw) const {
	return std::clamp(raw, -config_.maxCorrectionMm, config_.maxCorrectionMm);
}

double HeightMapCompensator::compensatedZ(double x, double y, double baseZ) const {
	if (!isReady()) return baseZ;
	if (!map_->canInterpolate(x, y)) return baseZ;

	const double mapZ = map_->interpolateZ(x, y);
	const double correction = clampCorrection(mapZ - config_.referenceZ);
	return baseZ + correction;
}

QVector<HeightMapCompensator::CompensatedPoint>
HeightMapCompensator::segmentMove(double x0, double y0,
                                   double x1, double y1,
                                   double baseZ) const {
	QVector<CompensatedPoint> result;

	const double dx = x1 - x0;
	const double dy = y1 - y0;
	const double length = std::sqrt(dx * dx + dy * dy);

	if (length < 1e-6 || !isReady()) {
		result.append({x1, y1, compensatedZ(x1, y1, baseZ)});
		return result;
	}

	const double maxSeg = std::max(0.5, config_.maxSegmentMm);
	const int segments = std::max(1, int(std::ceil(length / maxSeg)));

	for (int i = 1; i <= segments; ++i) {
		const double t = double(i) / segments;
		const double x = x0 + dx * t;
		const double y = y0 + dy * t;
		result.append({x, y, compensatedZ(x, y, baseZ)});
	}

	return result;
}

// ─── G-code post-processing ────────────────────────────────────────────────

namespace {

struct GcodeParsedValues {
	bool hasX = false, hasY = false, hasZ = false, hasF = false, hasS = false;
	double x = 0, y = 0, z = 0, f = 0;
	int s = 0;
};

/// Extract coordinate values from a G-code line (G0/G1).
GcodeParsedValues parseGcodeLine(const QString &line) {
	GcodeParsedValues v;
	// Simple regex-free parsing: look for X, Y, Z, F, S followed by number
	for (int i = 0; i < line.size(); ++i) {
		const QChar ch = line[i].toUpper();
		if (ch == QLatin1Char('X') || ch == QLatin1Char('Y') ||
		    ch == QLatin1Char('Z') || ch == QLatin1Char('F') ||
		    ch == QLatin1Char('S')) {
			// Find the numeric value after this letter
			int numStart = i + 1;
			while (numStart < line.size() && line[numStart] == QLatin1Char(' '))
				++numStart;
			int numEnd = numStart;
			while (numEnd < line.size() &&
			       (line[numEnd].isDigit() || line[numEnd] == QLatin1Char('.') ||
			        line[numEnd] == QLatin1Char('-') || line[numEnd] == QLatin1Char('+')))
				++numEnd;
			if (numEnd > numStart) {
				bool ok = false;
				const double val = line.mid(numStart, numEnd - numStart).toDouble(&ok);
				if (ok) {
					if (ch == QLatin1Char('X')) { v.x = val; v.hasX = true; }
					else if (ch == QLatin1Char('Y')) { v.y = val; v.hasY = true; }
					else if (ch == QLatin1Char('Z')) { v.z = val; v.hasZ = true; }
					else if (ch == QLatin1Char('F')) { v.f = val; v.hasF = true; }
					else if (ch == QLatin1Char('S')) { v.s = int(val); v.hasS = true; }
				}
				i = numEnd - 1; // skip past the number
			}
		}
	}
	return v;
}

/// Rebuild a G1 line with the given coordinates.
QString buildG1Line(double x, double y, double z, bool hasF, double f,
                    bool hasS, int s) {
	QString line = QStringLiteral("G1 X%1 Y%2 Z%3")
		.arg(x, 0, 'f', 3)
		.arg(y, 0, 'f', 3)
		.arg(z, 0, 'f', 3);
	if (hasF)
		line += QStringLiteral(" F%1").arg(f, 0, 'f', 0);
	if (hasS)
		line += QStringLiteral(" S%1").arg(s);
	return line;
}

} // anonymous namespace

QString HeightMapCompensator::compensateGcode(const QString &gcode,
                                               double baseZ) const {
	if (!isReady()) return gcode;

	QStringList inputLines = gcode.split(QLatin1Char('\n'));
	QStringList output;
	output.reserve(inputLines.size() * 2); // may expand due to segmenting

	double curX = 0, curY = 0;
	bool inG1 = false;

	for (const QString &rawLine : inputLines) {
		const QString trimmed = rawLine.trimmed();

		// Detect G0/G1 commands
		const bool isG0 = trimmed.startsWith(QStringLiteral("G0"), Qt::CaseInsensitive);
		const bool isG1 = trimmed.startsWith(QStringLiteral("G1"), Qt::CaseInsensitive);

		if (isG0) {
			// Rapid move: update position tracking but don't compensate Z
			const auto v = parseGcodeLine(trimmed);
			if (v.hasX) curX = v.x;
			if (v.hasY) curY = v.y;
			inG1 = false;
			output.append(rawLine);
			continue;
		}

		if (isG1) {
			inG1 = true;
			const auto v = parseGcodeLine(trimmed);
			const double targetX = v.hasX ? v.x : curX;
			const double targetY = v.hasY ? v.y : curY;

			// Split the move into sub-segments with Z compensation
			const auto pts = segmentMove(curX, curY, targetX, targetY, baseZ);

			for (const auto &pt : pts) {
				output.append(buildG1Line(pt.x, pt.y, pt.z,
				                          v.hasF, v.f, v.hasS, v.s));
			}

			curX = targetX;
			curY = targetY;
			continue;
		}

		// Non-movement line: pass through unchanged
		output.append(rawLine);
	}

	return output.join(QLatin1Char('\n'));
}

} // namespace laserapp
