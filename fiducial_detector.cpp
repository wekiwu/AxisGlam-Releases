// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "fiducial_detector.h"
#include "profiles_manager.h"
#include <QStringLiteral>
#include <algorithm>
#include <array>
#include <cmath>

// ============================================================================
// MachineSurfaceMode conversion functions
// ============================================================================

MachineSurfaceMode machineSurfaceModeFromInt(int v) {
	switch (v) {
		case 1: return MachineSurfaceMode::Extension;
		case 2: return MachineSurfaceMode::Rotary;
		case 0:
		default: return MachineSurfaceMode::Flat;
	}
}

int machineSurfaceModeToInt(MachineSurfaceMode m) {
	return int(m);
}

// ============================================================================
// Helper functions
// ============================================================================

int parseFirstPositiveInt(const QString &s) {
	int i = 0;
	while (i < s.size() && !s[i].isDigit()) ++i;
	if (i >= s.size()) return 0;
	int j = i;
	while (j < s.size() && s[j].isDigit()) ++j;
	bool ok = false;
	const int v = s.mid(i, j - i).toInt(&ok);
	if (!ok || v <= 0) return 0;
	return v;
}

static int clampInt(int v, int lo, int hi) {
	return (v < lo) ? lo : ((v > hi) ? hi : v);
}

// ============================================================================
// Fiducial detection
// ============================================================================

QVector<LaserAppDetectedFiducial> detectDarkBlobFiducials(const QImage &src, int maxCount, QString *debugOut) {
	if (src.isNull() || maxCount <= 0) {
		return {};
	}
	QImage img = src.convertToFormat(QImage::Format_Grayscale8);
	const int w = img.width();
	const int h = img.height();
	if (w <= 0 || h <= 0) {
		return {};
	}

	// Otsu threshold (assumes dark fiducials on lighter background).
	std::array<int, 256> hist{};
	hist.fill(0);
	for (int y = 0; y < h; ++y) {
		const uchar *row = img.constScanLine(y);
		for (int x = 0; x < w; ++x) {
			hist[row[x]]++;
		}
	}
	const int total = w * h;
	long long sumAll = 0;
	for (int i = 0; i < 256; ++i) {
		sumAll += 1LL * i * hist[i];
	}
	long long sumB = 0;
	int wB = 0;
	double bestVar = -1.0;
	int bestT = 96;
	for (int t = 0; t < 256; ++t) {
		wB += hist[t];
		if (wB == 0) continue;
		const int wF = total - wB;
		if (wF == 0) break;
		sumB += 1LL * t * hist[t];
		const double mB = double(sumB) / double(wB);
		const double mF = double(sumAll - sumB) / double(wF);
		const double varBetween = double(wB) * double(wF) * (mB - mF) * (mB - mF);
		if (varBetween > bestVar) {
			bestVar = varBetween;
			bestT = t;
		}
	}
	const int threshold = clampInt(bestT, 10, 245);

	QVector<quint8> visited;
	visited.resize(size_t(w) * size_t(h));
	std::fill(visited.begin(), visited.end(), 0);
	QVector<QPoint> stack;
	stack.reserve(4096);
	QVector<LaserAppDetectedFiducial> out;
	out.reserve(maxCount * 2);

	auto idxOf = [w](int x, int y) -> int { return y * w + x; };
	auto isOn = [&](int x, int y) -> bool {
		const uchar v = img.constScanLine(y)[x];
		return v <= threshold;
	};

	for (int y0 = 0; y0 < h; ++y0) {
		for (int x0 = 0; x0 < w; ++x0) {
			const int id0 = idxOf(x0, y0);
			if (visited[id0]) continue;
			visited[id0] = 1;
			if (!isOn(x0, y0)) continue;

			// Flood fill.
			int area = 0;
			long long sumX = 0;
			long long sumY = 0;
			int minX = x0, maxX = x0;
			int minY = y0, maxY = y0;
			stack.clear();
			stack.push_back(QPoint(x0, y0));
			while (!stack.isEmpty()) {
				const QPoint p = stack.back();
				stack.pop_back();
				const int x = p.x();
				const int y = p.y();
				area++;
				sumX += x;
				sumY += y;
				minX = std::min(minX, x);
				maxX = std::max(maxX, x);
				minY = std::min(minY, y);
				maxY = std::max(maxY, y);

				const QPoint n4[4] = {QPoint(x - 1, y), QPoint(x + 1, y), QPoint(x, y - 1), QPoint(x, y + 1)};
				for (const QPoint &q : n4) {
					if (q.x() < 0 || q.x() >= w || q.y() < 0 || q.y() >= h) continue;
					const int id = idxOf(q.x(), q.y());
					if (visited[id]) continue;
					visited[id] = 1;
					if (!isOn(q.x(), q.y())) continue;
					stack.push_back(q);
				}
			}

			// Filter by size.
			if (area < 80) continue;
			const int bw = (maxX - minX + 1);
			const int bh = (maxY - minY + 1);
			if (bw < 8 || bh < 8) continue;
			const double aspect = double(bw) / double(bh);
			if (aspect < 0.5 || aspect > 2.0) continue;
			const double fill = double(area) / double(bw * bh);
			if (fill < 0.10 || fill > 0.90) continue;

			LaserAppDetectedFiducial f;
			f.area = area;
			f.bbox = QRect(minX, minY, bw, bh);
			f.centerPx = QPointF(double(sumX) / double(area), double(sumY) / double(area));
			// Score: prefer larger, rounder-ish blobs.
			const double roundish = 1.0 - std::abs(1.0 - aspect);
			f.score = double(area) * std::max(0.1, roundish);
			out.push_back(f);
		}
	}

	std::sort(out.begin(), out.end(), [](const LaserAppDetectedFiducial &a, const LaserAppDetectedFiducial &b) {
		return a.score > b.score;
	});
	if (out.size() > maxCount) {
		out.resize(maxCount);
	}

	if (debugOut) {
		*debugOut = QString("Otsu=%1, found=%2").arg(threshold).arg(out.size());
	}
	return out;
}

// ============================================================================
// Geometry functions
// ============================================================================

QVector<QPointF> sortPointsTopLeft(const QVector<QPointF> &in) {
	QVector<QPointF> pts = in;
	std::sort(pts.begin(), pts.end(), [](const QPointF &a, const QPointF &b) {
		if (a.y() == b.y()) return a.x() < b.x();
		return a.y() < b.y();
	});
	return pts;
}

bool solveLinearSystemGaussian(QVector<QVector<double>> A, QVector<double> b, QVector<double> &xOut) {
	// A is NxN.
	const int n = A.size();
	if (n <= 0 || b.size() != n) return false;
	for (int i = 0; i < n; ++i) {
		if (A[i].size() != n) return false;
	}

	// Forward elimination with partial pivoting.
	for (int col = 0; col < n; ++col) {
		int pivot = col;
		double best = std::abs(A[col][col]);
		for (int r = col + 1; r < n; ++r) {
			const double v = std::abs(A[r][col]);
			if (v > best) {
				best = v;
				pivot = r;
			}
		}
		if (best < 1e-12) return false;
		if (pivot != col) {
			std::swap(A[pivot], A[col]);
			std::swap(b[pivot], b[col]);
		}
		const double diag = A[col][col];
		for (int c = col; c < n; ++c) A[col][c] /= diag;
		b[col] /= diag;
		for (int r = col + 1; r < n; ++r) {
			const double f = A[r][col];
			if (std::abs(f) < 1e-18) continue;
			for (int c = col; c < n; ++c) {
				A[r][c] -= f * A[col][c];
			}
			b[r] -= f * b[col];
		}
	}

	// Back substitution.
	QVector<double> x(n, 0.0);
	for (int i = n - 1; i >= 0; --i) {
		double sum = b[i];
		for (int c = i + 1; c < n; ++c) {
			sum -= A[i][c] * x[c];
		}
		x[i] = sum; // diag is 1
	}
	for (int i = 0; i < n; ++i) {
		if (!std::isfinite(x[i])) return false;
	}
	xOut = x;
	return true;
}

bool computeImageToSceneTransform(const QVector<QPointF> &imagePtsIn, const QVector<QPointF> &scenePtsIn, QTransform &out, QString *errorOut) {
	if (imagePtsIn.size() != scenePtsIn.size()) {
		if (errorOut) *errorOut = "Point count mismatch.";
		return false;
	}
	const int n = imagePtsIn.size();
	if (n < 2) {
		if (errorOut) *errorOut = "Need at least 2 fiducials.";
		return false;
	}

	QVector<QPointF> imagePts = sortPointsTopLeft(imagePtsIn);
	QVector<QPointF> scenePts = sortPointsTopLeft(scenePtsIn);

	if (n >= 4) {
		// Projective homography (use first 4 correspondences).
		imagePts.resize(4);
		scenePts.resize(4);
		QVector<QVector<double>> A(8, QVector<double>(8, 0.0));
		QVector<double> b(8, 0.0);
		for (int i = 0; i < 4; ++i) {
			const double x = imagePts[i].x();
			const double y = imagePts[i].y();
			const double X = scenePts[i].x();
			const double Y = scenePts[i].y();
			// Unknowns [h11 h12 h13 h21 h22 h23 h31 h32], with h33=1.
			const int r0 = i * 2;
			const int r1 = r0 + 1;
			A[r0][0] = x;
			A[r0][1] = y;
			A[r0][2] = 1.0;
			A[r0][6] = -x * X;
			A[r0][7] = -y * X;
			b[r0] = X;

			A[r1][3] = x;
			A[r1][4] = y;
			A[r1][5] = 1.0;
			A[r1][6] = -x * Y;
			A[r1][7] = -y * Y;
			b[r1] = Y;
		}
		QVector<double> x;
		if (!solveLinearSystemGaussian(A, b, x)) {
			if (errorOut) *errorOut = "Failed to solve homography.";
			return false;
		}
		out = QTransform(x[0], x[3], 0.0, x[1], x[4], 0.0, x[2], x[5], 1.0);
		out.setMatrix(out.m11(), out.m12(), out.m13(), out.m21(), out.m22(), out.m23(), x[6], x[7], out.m33());
		return true;
	}

	if (n == 3) {
		// Affine: X = a x + b y + c, Y = d x + e y + f
		QVector<QVector<double>> A(6, QVector<double>(6, 0.0));
		QVector<double> bvec(6, 0.0);
		for (int i = 0; i < 3; ++i) {
			const double x = imagePts[i].x();
			const double y = imagePts[i].y();
			const double X = scenePts[i].x();
			const double Y = scenePts[i].y();
			const int r0 = i * 2;
			const int r1 = r0 + 1;
			A[r0][0] = x;
			A[r0][1] = y;
			A[r0][2] = 1.0;
			bvec[r0] = X;

			A[r1][3] = x;
			A[r1][4] = y;
			A[r1][5] = 1.0;
			bvec[r1] = Y;
		}
		QVector<double> x;
		if (!solveLinearSystemGaussian(A, bvec, x)) {
			if (errorOut) *errorOut = "Failed to solve affine transform.";
			return false;
		}
		out = QTransform(x[0], x[3], 0.0, x[1], x[4], 0.0, x[2], x[5], 1.0);
		return true;
	}

	// Similarity from 2 points.
	const QPointF p0 = imagePts[0];
	const QPointF p1 = imagePts[1];
	const QPointF q0 = scenePts[0];
	const QPointF q1 = scenePts[1];
	const QPointF v = p1 - p0;
	const QPointF w = q1 - q0;
	const double lv = std::hypot(v.x(), v.y());
	const double lw = std::hypot(w.x(), w.y());
	if (lv < 1e-9 || lw < 1e-9) {
		if (errorOut) *errorOut = "Fiducials are too close together.";
		return false;
	}
	const double s = lw / lv;
	const double angV = std::atan2(v.y(), v.x());
	const double angW = std::atan2(w.y(), w.x());
	const double a = angW - angV;
	QTransform m;
	m.translate(q0.x(), q0.y());
	m.rotateRadians(a);
	m.scale(s, s);
	m.translate(-p0.x(), -p0.y());
	out = m;
	return true;
}

// ============================================================================
// EasySet helper functions
// ============================================================================

int easySetLaserWattsFromLaserPower(const QJsonObject &laserPower) {
	// EasySet typically carries wattage in the laserPower name (e.g. "10W").
	const QString name = laserPower.value(QStringLiteral("name")).toString();
	int w = parseFirstPositiveInt(name);
	if (w > 0) return w;
	const QString code = laserPower.value(QStringLiteral("code")).toString();
	w = parseFirstPositiveInt(code);
	return w;
}

MachineSurfaceMode easySetSurfaceModeFromProcessingMode(const QJsonObject &processingMode) {
	const QString name = processingMode.value(QStringLiteral("name")).toString();
	const QString code = processingMode.value(QStringLiteral("code")).toString();
	const QString s = (name + QStringLiteral(" ") + code).toLower();

	// Check more specific modes first.
	if (s.contains(QStringLiteral("rotary")) || s.contains(QStringLiteral("ra2")) || s.contains(QStringLiteral("roller"))) {
		return MachineSurfaceMode::Rotary;
	}
	if (s.contains(QStringLiteral("extension")) || s.contains(QStringLiteral("riser"))) {
		return MachineSurfaceMode::Extension;
	}
	// Default/most common.
	return MachineSurfaceMode::Flat;
}

EasySetOpKind easySetOpKindFromProcessingType(const QJsonObject &processingType) {
	const QString name = processingType.value(QStringLiteral("name")).toString().toLower();
	const QString code = processingType.value(QStringLiteral("code")).toString().toLower();
	const QString s = name + QStringLiteral(" ") + code;
	if (s.contains(QStringLiteral("score"))) return EasySetOpKind::Score;
	if (s.contains(QStringLiteral("engrave"))) return EasySetOpKind::Engrave;
	if (s.contains(QStringLiteral("cut"))) return EasySetOpKind::Cut;
	return EasySetOpKind::Unknown;
}

bool easySetMatchesMachineProfileFilters(const ProfilesManager::MaterialProfile &m,
										  int machineWatts,
										  MachineSurfaceMode surfaceMode,
										  QString deviceModeCode) {
	if (m.extras.value(QStringLiteral("source")).toString() != QStringLiteral("xtool_easyset")) return false;
	// Wattage
	if (machineWatts > 0) {
		int w = m.extras.value(QStringLiteral("laserWatts")).toInt(0);
		if (w <= 0) {
			w = easySetLaserWattsFromLaserPower(m.extras.value(QStringLiteral("laserPower")).toObject());
		}
		if (w > 0 && w != machineWatts) return false;
	}
	// Surface
	{
		int sm = m.extras.value(QStringLiteral("surfaceMode")).toInt(-1);
		if (sm < 0) {
			const auto pm = m.extras.value(QStringLiteral("processingMode")).toObject();
			if (!pm.isEmpty()) sm = machineSurfaceModeToInt(easySetSurfaceModeFromProcessingMode(pm));
		}
		if (sm >= 0 && sm != machineSurfaceModeToInt(surfaceMode)) return false;
	}
	// Device mode
	if (!deviceModeCode.isEmpty()) {
		const auto dm = m.extras.value(QStringLiteral("deviceMode")).toObject();
		const QString code = dm.value(QStringLiteral("code")).toString();
		if (!code.isEmpty() && code != deviceModeCode) return false;
	}
	return true;
}

QString easySetSafeNamePart(const QString &s) {
	QString out = s.trimmed();
	out.replace('\n', ' ');
	out.replace('\r', ' ');
	out.replace('\t', ' ');
	while (out.contains("  ")) out.replace("  ", " ");
	return out;
}

QString easySetMakeUniqueMaterialName(const QString &baseName, QSet<QString> *usedNames) {
	if (!usedNames) return baseName;
	QString candidate = baseName;
	if (!usedNames->contains(candidate)) {
		usedNames->insert(candidate);
		return candidate;
	}
	for (int i = 2; i < 1000; ++i) {
		candidate = QStringLiteral("%1 (%2)").arg(baseName).arg(i);
		if (!usedNames->contains(candidate)) {
			usedNames->insert(candidate);
			return candidate;
		}
	}
	// Extremely unlikely; just return the base.
	usedNames->insert(candidate);
	return candidate;
}
