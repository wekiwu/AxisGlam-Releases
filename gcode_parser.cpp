// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "gcode_parser.h"
#include <QtCore/QStringList>
#include <QtCore/QLineF>
#include <cmath>
#include <algorithm>

QString stripGcodeComments(QString s) {
	// Robust removal of G-code comments:
	// - Parentheses comments: ( ... ) — supports nested parentheses by tracking depth.
	// - Semicolon comments: ; until end-of-line, but semicolons inside parentheses are ignored.
	const int n = s.size();
	QString out;
	out.reserve(n);
	int depth = 0;
	for (int i = 0; i < n; ++i) {
		const QChar c = s.at(i);
		if (c == '(') {
			// Enter parentheses comment.
			++depth;
			continue;
		}
		if (c == ')') {
			if (depth > 0) {
				--depth;
				continue;
			}
			// Unmatched closing paren outside comment — keep it.
			out.append(c);
			continue;
		}
		if (depth > 0) {
			// We're inside a parentheses comment; ignore all chars until depth returns to 0.
			continue;
		}
		if (c == ';') {
			// Semicolon starts a comment to end-of-line (only when not inside parentheses).
			break;
		}
		out.append(c);
	}
	return out;
}

GcodeWords parseGcodeWords(const QString &lineUpperNoComments) {
	GcodeWords w;
	const QString s = lineUpperNoComments;
	const int n = s.size();
	int i = 0;
	while (i < n) {
		while (i < n && s[i].isSpace()) i++;
		if (i >= n) break;
		const QChar key = s[i];
		if (!(key >= 'A' && key <= 'Z')) {
			i++;
			continue;
		}
		i++;
		while (i < n && s[i].isSpace()) i++;
		const int start = i;
		// Parse number: sign, digits, decimal, exponent.
		while (i < n) {
			const QChar c = s[i];
			if (c.isDigit() || c == '-' || c == '+' || c == '.' || c == 'E' || c == 'e') {
				i++;
				continue;
			}
			break;
		}
		if (i <= start) {
			continue;
		}
		bool ok = false;
		const double v = s.mid(start, i - start).toDouble(&ok);
		if (!ok) continue;
		if (key == 'G') {
			w.g.push_back(v);
		} else if (key == 'M') {
			w.m.push_back(int(std::lround(v)));
		} else {
			w.p.insert(key, v);
		}
	}
	return w;
}

double ccwAngleDelta(double a0, double a1) {
	double d = a1 - a0;
	while (d < 0.0) d += 2.0 * M_PI;
	while (d >= 2.0 * M_PI) d -= 2.0 * M_PI;
	return d;
}

double cwAngleDelta(double a0, double a1) {
	double d = a0 - a1;
	while (d < 0.0) d += 2.0 * M_PI;
	while (d >= 2.0 * M_PI) d -= 2.0 * M_PI;
	return d;
}

bool computeArcCenterFromR(const QPointF &p0, const QPointF &p1, double r, bool ccw, QPointF &outCenter) {
	// Compute circle center(s) from radius R passing through p0 and p1.
	// Choose the solution that yields the requested CCW/CW sweep.
	const QPointF d = p1 - p0;
	const double q = std::hypot(d.x(), d.y());
	if (q < 1e-9) return false;
	const double rr = std::abs(r);
	if (rr < q * 0.5) return false;
	const QPointF mid = (p0 + p1) * 0.5;
	// Distance from midpoint to center.
	const double h = std::sqrt(std::max(0.0, rr * rr - (q * 0.5) * (q * 0.5)));
	// Perpendicular unit vector.
	QPointF perp(-d.y() / q, d.x() / q);
	QPointF c1 = mid + perp * h;
	QPointF c2 = mid - perp * h;

	auto sweepForCenter = [&](const QPointF &c) {
		const double a0 = std::atan2(p0.y() - c.y(), p0.x() - c.x());
		const double a1 = std::atan2(p1.y() - c.y(), p1.x() - c.x());
		return ccw ? ccwAngleDelta(a0, a1) : cwAngleDelta(a0, a1);
	};
	const double s1 = sweepForCenter(c1);
	const double s2 = sweepForCenter(c2);
	// If R is negative in RS274, choose the long way around.
	const bool longArc = (r < 0.0);
	if (!longArc) {
		outCenter = (s1 <= s2) ? c1 : c2;
	} else {
		outCenter = (s1 >= s2) ? c1 : c2;
	}
	return true;
}

QVector<GcodePreviewSegment> parseGcodeForPreview(const QString &gcode,
										 int maxSegments,
										 int maxLines,
										 bool *truncatedOut) {
	QVector<GcodePreviewSegment> segs;
	segs.reserve(4096);
	if (truncatedOut) *truncatedOut = false;
	maxSegments = std::max(1000, maxSegments);
	maxLines = std::max(1000, maxLines);

	bool absolute = true; // modal (G90/G91)
	bool arcIjAbsolute = false; // modal (G90.1/G91.1); GRBL commonly uses incremental (G91.1)
	double unitScale = 1.0; // mm
	QPointF cur(0, 0);
	QPointF g92Offset(0, 0); // Work coordinate offset from G92
	int motion = 0; // 0 none, 1 = G0, 2 = G1, 3 = G2, 4 = G3
	bool laserOn = false;
	int currentS = 0;
	QString currentLayer = QStringLiteral("(Unknown)");
	GcodeLayerOp currentLayerOp = GcodeLayerOp::Unknown;
	enum class Plane { XY, XZ, YZ };
	Plane plane = Plane::XY;

	const int n = gcode.size();
	int lineStart = 0;
	int lineCount = 0;
	int i = 0;
	while (i <= n) {
		const QChar c = (i < n) ? gcode.at(i) : QChar('\n');
		if (i < n && c != '\n' && c != '\r') {
			++i;
			continue;
		}
		const int lineEnd = i;
		int nextIndex = i + 1;
		// Handle CRLF: skip the \n following a \r.
		if (c == '\r' && i + 1 < n && gcode.at(i + 1) == '\n') {
			nextIndex = i + 2;
		}
		const int lineLen = lineEnd - lineStart;
		QString line = (lineLen > 0) ? gcode.mid(lineStart, lineLen) : QString();
		lineStart = nextIndex;
		i = nextIndex;
		++lineCount;
		if (lineCount > maxLines) {
			if (truncatedOut) *truncatedOut = true;
			break;
		}
		const QString trimmedRaw = line.trimmed();
		if (trimmedRaw.startsWith(';')) {
			const QString name = parseLayerNameFromMarker(trimmedRaw);
			if (!name.isEmpty()) currentLayer = name;
			const GcodeLayerOp parsedOp = parseLayerOpFromMarker(trimmedRaw);
			if (parsedOp != GcodeLayerOp::Unknown) currentLayerOp = parsedOp;
			continue;
		}
		line = stripGcodeComments(line).trimmed();
		if (line.isEmpty()) continue;
		line = line.toUpper();
		const GcodeWords w = parseGcodeWords(line);

		// Modal state changes.
		for (double gVal : w.g) {
			const int gi = int(std::floor(gVal + 1e-9));
			if (std::abs(gVal - 20.0) < 1e-9) unitScale = 25.4;
			if (std::abs(gVal - 21.0) < 1e-9) unitScale = 1.0;
			if (std::abs(gVal - 17.0) < 1e-9) plane = Plane::XY;
			if (std::abs(gVal - 18.0) < 1e-9) plane = Plane::XZ;
			if (std::abs(gVal - 19.0) < 1e-9) plane = Plane::YZ;
			if (std::abs(gVal - 90.1) < 1e-9) arcIjAbsolute = true;
			if (std::abs(gVal - 91.1) < 1e-9) arcIjAbsolute = false;
			if (std::abs(gVal - 90.0) < 1e-9) absolute = true;
			if (std::abs(gVal - 91.0) < 1e-9) absolute = false;
			// G92: Set coordinate offset (work coordinate system)
			// G92 X Y sets the current position to those coordinates, effectively creating an offset
			if (std::abs(gVal - 92.0) < 1e-9) {
				// G92 X Y Z - set current position as specified coordinates
				QPointF offsetTarget = cur;  // Start with current machine position
				if (w.p.contains('X')) offsetTarget.setX(w.p.value('X') * unitScale);
				if (w.p.contains('Y')) offsetTarget.setY(w.p.value('Y') * unitScale);
				// The offset is: (current machine pos) - (desired work pos)
				g92Offset = cur - offsetTarget;
			}
			// G92.1: Clear G92 offset
			if (std::abs(gVal - 92.1) < 1e-9) {
				g92Offset = QPointF(0, 0);
			}
			// Motion mode (take last one on the line).
			if (gi == 0 && std::abs(gVal) < 1e-6) motion = 1;
			if (gi == 1 && std::abs(gVal - 1.0) < 1e-6) motion = 2;
			if (gi == 2 && std::abs(gVal - 2.0) < 1e-6) motion = 3;
			if (gi == 3 && std::abs(gVal - 3.0) < 1e-6) motion = 4;
		}
		for (int mVal : w.m) {
			if (mVal == 5) laserOn = false;
			if (mVal == 3 || mVal == 4) laserOn = true;
		}
		const bool lineHasS = w.p.contains('S');
		if (lineHasS) {
			currentS = int(std::lround(std::max(0.0, w.p.value('S'))));
		}

		double x = 0.0, y = 0.0;
		const bool hasX = w.p.contains('X');
		const bool hasY = w.p.contains('Y');
		if (hasX) x = w.p.value('X');
		if (hasY) y = w.p.value('Y');
		double i = 0.0, j = 0.0, r = 0.0;
		const bool hasI = w.p.contains('I');
		const bool hasJ = w.p.contains('J');
		const bool hasR = w.p.contains('R');
		if (hasI) i = w.p.value('I');
		if (hasJ) j = w.p.value('J');
		if (hasR) r = w.p.value('R');
		if (!hasX && !hasY && !(motion == 3 || motion == 4)) continue;

		QPointF next = cur;
		if (absolute) {
			// In absolute mode, coordinates are in work coordinate system
			// We need to add g92Offset to get machine position
			if (hasX) next.setX(x * unitScale + g92Offset.x());
			if (hasY) next.setY(y * unitScale + g92Offset.y());
		} else {
			// In relative mode, offsets are from current position
			if (hasX) next.setX(cur.x() + x * unitScale);
			if (hasY) next.setY(cur.y() + y * unitScale);
		}

		const bool effectiveLaserOn = laserOn || (lineHasS && currentS > 0);
		if (motion == 3 || motion == 4) {
			// Arc in XY plane.
			const bool ccw = (motion == 4);
			QPointF center;
			bool ok = false;
			if (plane != Plane::XY) {
				ok = false;
			} else if (hasI || hasJ) {
				if (arcIjAbsolute) {
					// Arc center in absolute work coordinates - apply G92 offset
					center = QPointF(0, 0);
					if (hasI) center.setX(i * unitScale + g92Offset.x());
					if (hasJ) center.setY(j * unitScale + g92Offset.y());
				} else {
					// GRBL default: I/J incremental from start point even in absolute mode.
					center = cur + QPointF(hasI ? i * unitScale : 0.0, hasJ ? j * unitScale : 0.0);
				}
				ok = true;
			} else if (hasR) {
				ok = computeArcCenterFromR(cur, next, r * unitScale, ccw, center);
			}
			const double radius = std::hypot(cur.x() - center.x(), cur.y() - center.y());
			if (!ok || radius < 1e-6) {
				// Fallback to a straight segment.
				if (QLineF(cur, next).length() > 1e-9) {
					GcodePreviewSegment s;
					s.a = cur;
					s.b = next;
					s.rapid = false;
					s.laserOn = effectiveLaserOn;
					s.powerS = currentS;
					s.layer = currentLayer;
					s.layerOp = currentLayerOp;
					segs.push_back(s);
				}
				cur = next;
				continue;
			}

			const double a0 = std::atan2(cur.y() - center.y(), cur.x() - center.x());
			const double a1 = std::atan2(next.y() - center.y(), next.x() - center.x());
			double sweep = ccw ? ccwAngleDelta(a0, a1) : cwAngleDelta(a0, a1);
			// Full circle: when start == end (G2/G3 with identical endpoint),
			// the angle delta is 0, but GRBL interprets this as a full 360° arc.
			if (sweep < 1e-9 && QLineF(cur, next).length() < 1e-6 && radius > 1e-6) {
				sweep = 2.0 * M_PI;
			}
			// Use a moderate step to keep it fast.
			const double stepRad = M_PI / 36.0; // 5 degrees
			const int nSeg = std::max(8, int(std::ceil(sweep / stepRad)));
			QPointF prev = cur;
			for (int k = 1; k <= nSeg; ++k) {
				const double t = double(k) / double(nSeg);
				const double ang = ccw ? (a0 + sweep * t) : (a0 - sweep * t);
				const QPointF pt(center.x() + std::cos(ang) * radius, center.y() + std::sin(ang) * radius);
				if (QLineF(prev, pt).length() > 1e-9) {
					GcodePreviewSegment s;
					s.a = prev;
					s.b = pt;
					s.rapid = false;
					s.laserOn = effectiveLaserOn;
					s.powerS = currentS;
					s.layer = currentLayer;
					s.layerOp = currentLayerOp;
					segs.push_back(s);
					if (segs.size() >= maxSegments) {
						if (truncatedOut) *truncatedOut = true;
						cur = next;
						return segs;
					}
				}
				prev = pt;
			}
			cur = next;
			continue;
		}

		if (QLineF(cur, next).length() > 1e-9) {
			GcodePreviewSegment s;
			s.a = cur;
			s.b = next;
			s.rapid = (motion == 1);
			s.laserOn = effectiveLaserOn;
			s.powerS = currentS;
			s.layer = currentLayer;
			s.layerOp = currentLayerOp;
			segs.push_back(s);
			if (segs.size() >= maxSegments) {
				if (truncatedOut) *truncatedOut = true;
				cur = next;
				return segs;
			}
		}
		cur = next;
	}
	return segs;
}

GcodeEstimate estimateGcode(const QString &gcode, const laserapp::GcodeSettings &settings, int machineLaserWatts) {
	GcodeEstimate est;

	bool absolute = true; // modal (G90/G91)
	bool arcIjAbsolute = false; // modal (G90.1/G91.1)
	double unitScale = 1.0; // mm
	QPointF cur(0, 0);
	QPointF g92Offset(0, 0); // Work coordinate offset from G92
	int motion = 0; // 0 none, 1 = G0, 2 = G1, 3 = G2, 4 = G3
	bool laserOn = false;
	int currentS = 0;
	double rapidF = settings.rapidRateMmPerMin > 0.0 ? settings.rapidRateMmPerMin : 3000.0;
	double feedF = settings.feedRateMmPerMin > 0.0 ? settings.feedRateMmPerMin : 800.0;
	enum class Plane { XY, XZ, YZ };
	Plane plane = Plane::XY;

	QString currentLayer = QStringLiteral("(Unknown)");
	QHash<QString, int> layerIndexByName;

	auto ensureLayer = [&](const QString &name) -> GcodeEstimateLayer & {
		const QString key = name.trimmed().isEmpty() ? QStringLiteral("(Unnamed)") : name.trimmed();
		if (!layerIndexByName.contains(key)) {
			layerIndexByName.insert(key, est.layers.size());
			GcodeEstimateLayer l;
			l.name = key;
			est.layers.push_back(l);
		}
		return est.layers[layerIndexByName.value(key)];
	};

	auto addSegment = [&](GcodeEstimateLayer &layerStats, double distMm, bool isRapid, bool isLaserOn, int powerS) {
		if (!(distMm > 0.0)) return;
		const double f = isRapid ? rapidF : feedF;
		if (!(f > 1e-9)) return;
		const double dt = (distMm / f) * 60.0;
		layerStats.timeSec += dt;
		layerStats.travelMm += distMm;
		est.totalTimeSec += dt;
		est.totalTravelMm += distMm;
		if (isLaserOn && !isRapid) {
			layerStats.laserOnTimeSec += dt;
			layerStats.laserOnMm += distMm;
			est.totalLaserOnTimeSec += dt;
			est.totalLaserOnMm += distMm;
			if (machineLaserWatts > 0 && powerS > 0) {
				const double p = double(machineLaserWatts) * std::clamp(double(powerS) / 1000.0, 0.0, 1.0);
				const double e = p * dt; // joules
				layerStats.energyJ += e;
				est.totalEnergyJ += e;
			}
		}
	};

	const QStringList lines = gcode.split('\n');
	for (QString raw : lines) {
		const QString trimmed = raw.trimmed();
		if (trimmed.startsWith(';')) {
			const QString name = parseLayerNameFromMarker(trimmed);
			if (!name.isEmpty()) {
				currentLayer = name;
				ensureLayer(currentLayer);
			}
			continue;
		}

		QString line = stripGcodeComments(raw).trimmed();
		if (line.isEmpty()) continue;
		line = line.toUpper();
		const GcodeWords w = parseGcodeWords(line);

		for (double gVal : w.g) {
			const int gi = int(std::floor(gVal + 1e-9));
			if (std::abs(gVal - 20.0) < 1e-9) unitScale = 25.4;
			if (std::abs(gVal - 21.0) < 1e-9) unitScale = 1.0;
			if (std::abs(gVal - 17.0) < 1e-9) plane = Plane::XY;
			if (std::abs(gVal - 18.0) < 1e-9) plane = Plane::XZ;
			if (std::abs(gVal - 19.0) < 1e-9) plane = Plane::YZ;
			if (std::abs(gVal - 90.1) < 1e-9) arcIjAbsolute = true;
			if (std::abs(gVal - 91.1) < 1e-9) arcIjAbsolute = false;
			if (std::abs(gVal - 90.0) < 1e-9) absolute = true;
			if (std::abs(gVal - 91.0) < 1e-9) absolute = false;
			// G92: Set coordinate offset (work coordinate system)
			if (std::abs(gVal - 92.0) < 1e-9) {
				// G92 X Y sets the current position to those coordinates
				QPointF offsetTarget = cur;
				if (w.p.contains('X')) offsetTarget.setX(w.p.value('X') * unitScale);
				if (w.p.contains('Y')) offsetTarget.setY(w.p.value('Y') * unitScale);
				g92Offset = cur - offsetTarget;
			}
			// G92.1: Clear G92 offset
			if (std::abs(gVal - 92.1) < 1e-9) {
				g92Offset = QPointF(0, 0);
			}
			if (gi == 0 && std::abs(gVal) < 1e-6) motion = 1;
			if (gi == 1 && std::abs(gVal - 1.0) < 1e-6) motion = 2;
			if (gi == 2 && std::abs(gVal - 2.0) < 1e-6) motion = 3;
			if (gi == 3 && std::abs(gVal - 3.0) < 1e-6) motion = 4;
			if (gi == 4 && std::abs(gVal - 4.0) < 1e-6) {
				double dwellSec = 0.0;
				if (w.p.contains('P')) dwellSec = std::max(0.0, w.p.value('P'));
				if (w.p.contains('S')) dwellSec = std::max(dwellSec, w.p.value('S'));
				if (dwellSec > 0.0) {
					auto &ls = ensureLayer(currentLayer);
					ls.timeSec += dwellSec;
					est.totalTimeSec += dwellSec;
				}
			}
		}
		for (int mVal : w.m) {
			if (mVal == 5) laserOn = false;
			if (mVal == 3 || mVal == 4) laserOn = true;
		}
		if (w.p.contains('S')) {
			currentS = int(std::lround(std::max(0.0, w.p.value('S'))));
		}
		if (w.p.contains('F')) {
			const double f = std::max(0.0, w.p.value('F'));
			if (motion == 1) {
				rapidF = f;
			} else if (motion == 2 || motion == 3 || motion == 4) {
				feedF = f;
			} else {
				feedF = f;
			}
		}

		double x = 0.0, y = 0.0;
		const bool hasX = w.p.contains('X');
		const bool hasY = w.p.contains('Y');
		if (hasX) x = w.p.value('X');
		if (hasY) y = w.p.value('Y');
		double i = 0.0, j = 0.0, r = 0.0;
		const bool hasI = w.p.contains('I');
		const bool hasJ = w.p.contains('J');
		const bool hasR = w.p.contains('R');
		if (hasI) i = w.p.value('I');
		if (hasJ) j = w.p.value('J');
		if (hasR) r = w.p.value('R');
		if (!hasX && !hasY && !(motion == 3 || motion == 4)) continue;

		QPointF next = cur;
		if (absolute) {
			// Apply G92 offset to get machine position from work coordinates
			if (hasX) next.setX(x * unitScale + g92Offset.x());
			if (hasY) next.setY(y * unitScale + g92Offset.y());
		} else {
			if (hasX) next.setX(cur.x() + x * unitScale);
			if (hasY) next.setY(cur.y() + y * unitScale);
		}

		auto &layerStats = ensureLayer(currentLayer);
		if (motion == 3 || motion == 4) {
			const bool ccw = (motion == 4);
			QPointF center;
			bool ok = false;
			if (plane != Plane::XY) {
				ok = false;
			} else if (hasI || hasJ) {
				if (arcIjAbsolute) {
					// Arc center in absolute work coordinates - apply G92 offset
					center = cur;
					if (hasI) center.setX(i * unitScale + g92Offset.x());
					if (hasJ) center.setY(j * unitScale + g92Offset.y());
				} else {
					center = cur + QPointF(hasI ? i * unitScale : 0.0, hasJ ? j * unitScale : 0.0);
				}
				ok = true;
			} else if (hasR) {
				ok = computeArcCenterFromR(cur, next, r * unitScale, ccw, center);
			}
			const double radius = std::hypot(cur.x() - center.x(), cur.y() - center.y());
			if (!ok || radius < 1e-6) {
				addSegment(layerStats, QLineF(cur, next).length(), false, laserOn, currentS);
				cur = next;
				continue;
			}
			const double a0 = std::atan2(cur.y() - center.y(), cur.x() - center.x());
			const double a1 = std::atan2(next.y() - center.y(), next.x() - center.x());
			double sweep = ccw ? ccwAngleDelta(a0, a1) : cwAngleDelta(a0, a1);
			// Full circle: when start == end, GRBL treats this as 360°.
			if (sweep < 1e-9 && QLineF(cur, next).length() < 1e-6 && radius > 1e-6) {
				sweep = 2.0 * M_PI;
			}
			addSegment(layerStats, std::abs(radius * sweep), false, laserOn, currentS);
			cur = next;
			continue;
		}

		addSegment(layerStats, QLineF(cur, next).length(), motion == 1, laserOn, currentS);
		cur = next;
	}

	std::sort(est.layers.begin(), est.layers.end(), [](const GcodeEstimateLayer &a, const GcodeEstimateLayer &b) {
		return a.timeSec > b.timeSec;
	});
	return est;
}
