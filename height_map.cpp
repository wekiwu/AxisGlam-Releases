// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "height_map.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>

#include <algorithm>
#include <cmath>
#include <limits>

namespace laserapp {

// ─── Grid setup ─────────────────────────────────────────────────────────────

void HeightMap::setGrid(const QRectF &areaMm, int cols, int rows) {
	cols_ = std::max(2, cols);
	rows_ = std::max(2, rows);
	area_ = areaMm;
	data_.resize(cols_ * rows_);
	clearData();
}

void HeightMap::setPoint(int col, int row, double z, bool valid) {
	if (col < 0 || col >= cols_ || row < 0 || row >= rows_) return;
	auto &pt = data_[row * cols_ + col];
	pt.z = z;
	pt.valid = valid;
}

void HeightMap::clearData() {
	std::fill(data_.begin(), data_.end(), GridPoint{});
}

// ─── Query ──────────────────────────────────────────────────────────────────

HeightMap::GridPoint HeightMap::point(int col, int row) const {
	if (col < 0 || col >= cols_ || row < 0 || row >= rows_)
		return {};
	return data_[row * cols_ + col];
}

bool HeightMap::isPointValid(int col, int row) const {
	if (col < 0 || col >= cols_ || row < 0 || row >= rows_) return false;
	return data_[row * cols_ + col].valid;
}

double HeightMap::pointZ(int col, int row) const {
	if (col < 0 || col >= cols_ || row < 0 || row >= rows_) return 0.0;
	return data_[row * cols_ + col].z;
}

double HeightMap::gridX(int col) const {
	if (cols_ <= 1) return area_.left();
	return area_.left() + col * area_.width() / (cols_ - 1);
}

double HeightMap::gridY(int row) const {
	if (rows_ <= 1) return area_.top();
	return area_.top() + row * area_.height() / (rows_ - 1);
}

int HeightMap::validCount() const {
	int n = 0;
	for (const auto &pt : data_)
		if (pt.valid) ++n;
	return n;
}

double HeightMap::coverage() const {
	const int total = cols_ * rows_;
	return total > 0 ? double(validCount()) / total : 0.0;
}

// ─── Interpolation ──────────────────────────────────────────────────────────

double HeightMap::interpolateZ(double x, double y) const {
	if (isEmpty()) return 0.0;

	// Fractional grid coordinates
	const double fx = (cols_ > 1)
		? (x - area_.left()) / area_.width() * (cols_ - 1)
		: 0.0;
	const double fy = (rows_ > 1)
		? (y - area_.top()) / area_.height() * (rows_ - 1)
		: 0.0;

	const int c0 = std::clamp(int(std::floor(fx)), 0, cols_ - 2);
	const int r0 = std::clamp(int(std::floor(fy)), 0, rows_ - 2);
	const int c1 = c0 + 1;
	const int r1 = r0 + 1;

	const auto &p00 = data_[r0 * cols_ + c0];
	const auto &p10 = data_[r0 * cols_ + c1];
	const auto &p01 = data_[r1 * cols_ + c0];
	const auto &p11 = data_[r1 * cols_ + c1];

	// Need at least one valid corner
	if (!p00.valid && !p10.valid && !p01.valid && !p11.valid)
		return 0.0;

	// Bilinear weights
	const double tx = fx - c0;
	const double ty = fy - r0;

	// Weighted sum using only valid points
	double sum = 0;
	double wsum = 0;
	auto accum = [&](const GridPoint &p, double w) {
		if (p.valid) { sum += p.z * w; wsum += w; }
	};
	accum(p00, (1 - tx) * (1 - ty));
	accum(p10, tx * (1 - ty));
	accum(p01, (1 - tx) * ty);
	accum(p11, tx * ty);

	return wsum > 0 ? sum / wsum : 0.0;
}

bool HeightMap::canInterpolate(double x, double y) const {
	if (isEmpty()) return false;
	if (!area_.contains(x, y)) return false;

	const double fx = (cols_ > 1)
		? (x - area_.left()) / area_.width() * (cols_ - 1)
		: 0.0;
	const double fy = (rows_ > 1)
		? (y - area_.top()) / area_.height() * (rows_ - 1)
		: 0.0;

	const int c0 = std::clamp(int(std::floor(fx)), 0, cols_ - 2);
	const int r0 = std::clamp(int(std::floor(fy)), 0, rows_ - 2);

	// At least one valid corner
	return data_[r0 * cols_ + c0].valid
		|| data_[r0 * cols_ + c0 + 1].valid
		|| data_[(r0 + 1) * cols_ + c0].valid
		|| data_[(r0 + 1) * cols_ + c0 + 1].valid;
}

// ─── Statistics ─────────────────────────────────────────────────────────────

double HeightMap::minZ() const {
	double m = std::numeric_limits<double>::max();
	for (const auto &pt : data_)
		if (pt.valid) m = std::min(m, pt.z);
	return m == std::numeric_limits<double>::max() ? 0.0 : m;
}

double HeightMap::maxZ() const {
	double m = -std::numeric_limits<double>::max();
	for (const auto &pt : data_)
		if (pt.valid) m = std::max(m, pt.z);
	return m == -std::numeric_limits<double>::max() ? 0.0 : m;
}

double HeightMap::meanZ() const {
	double sum = 0;
	int n = 0;
	for (const auto &pt : data_) {
		if (pt.valid) { sum += pt.z; ++n; }
	}
	return n > 0 ? sum / n : 0.0;
}

HeightMap::PlaneCoeffs HeightMap::fitPlane() const {
	// Least-squares fit: z = a*x + b*y + c
	// Normal equations: A^T A [a b c]^T = A^T z
	//
	// A = [x_i  y_i  1]
	//
	// Solve 3x3 system directly.
	double sx = 0, sy = 0, sz = 0;
	double sxx = 0, sxy = 0, syy = 0;
	double sxz = 0, syz = 0;
	int n = 0;

	for (int r = 0; r < rows_; ++r) {
		for (int c = 0; c < cols_; ++c) {
			const auto &pt = data_[r * cols_ + c];
			if (!pt.valid) continue;
			const double x = gridX(c);
			const double y = gridY(r);
			sx += x;   sy += y;   sz += pt.z;
			sxx += x * x; sxy += x * y; syy += y * y;
			sxz += x * pt.z; syz += y * pt.z;
			++n;
		}
	}
	if (n < 3) return {}; // need at least 3 points

	// [sxx sxy sx ] [a]   [sxz]
	// [sxy syy sy ] [b] = [syz]
	// [sx  sy  n  ] [c]   [sz ]

	// Cramer's rule
	const double D = sxx * (syy * n - sy * sy)
	               - sxy * (sxy * n - sy * sx)
	               + sx  * (sxy * sy - syy * sx);
	if (std::abs(D) < 1e-15) return {};

	PlaneCoeffs result;
	result.a = (sxz * (syy * n - sy * sy)
	          - sxy * (syz * n - sy * sz)
	          + sx  * (syz * sy - syy * sz)) / D;
	result.b = (sxx * (syz * n - sy * sz)
	          - sxz * (sxy * n - sy * sx)
	          + sx  * (sxy * sz - syz * sx)) / D;
	result.c = (sxx * (syy * sz - sy * syz)
	          - sxy * (sxy * sz - syz * sx)
	          + sxz * (sxy * sy - syy * sx)) / D;

	return result;
}

double HeightMap::tiltDeg() const {
	const auto p = fitPlane();
	// Normal to plane z = ax + by + c is (-a, -b, 1).
	// Angle between this and vertical (0,0,1):
	const double len = std::sqrt(p.a * p.a + p.b * p.b + 1.0);
	const double cosAngle = 1.0 / len;
	return std::acos(std::clamp(cosAngle, -1.0, 1.0)) * 180.0 / M_PI;
}

// ─── Persistence ────────────────────────────────────────────────────────────

QJsonObject HeightMap::toJson() const {
	QJsonObject obj;
	obj[QStringLiteral("cols")] = cols_;
	obj[QStringLiteral("rows")] = rows_;

	QJsonObject areaObj;
	areaObj[QStringLiteral("x")] = area_.x();
	areaObj[QStringLiteral("y")] = area_.y();
	areaObj[QStringLiteral("w")] = area_.width();
	areaObj[QStringLiteral("h")] = area_.height();
	obj[QStringLiteral("area")] = areaObj;

	QJsonArray pts;
	for (const auto &pt : data_) {
		QJsonObject p;
		p[QStringLiteral("z")] = pt.z;
		p[QStringLiteral("v")] = pt.valid;
		pts.append(p);
	}
	obj[QStringLiteral("points")] = pts;
	return obj;
}

HeightMap HeightMap::fromJson(const QJsonObject &obj) {
	HeightMap hm;
	hm.cols_ = obj[QStringLiteral("cols")].toInt();
	hm.rows_ = obj[QStringLiteral("rows")].toInt();

	const auto areaObj = obj[QStringLiteral("area")].toObject();
	hm.area_ = QRectF(areaObj[QStringLiteral("x")].toDouble(),
	                   areaObj[QStringLiteral("y")].toDouble(),
	                   areaObj[QStringLiteral("w")].toDouble(),
	                   areaObj[QStringLiteral("h")].toDouble());

	const auto pts = obj[QStringLiteral("points")].toArray();
	hm.data_.resize(hm.cols_ * hm.rows_);
	for (int i = 0; i < pts.size() && i < hm.data_.size(); ++i) {
		const auto p = pts[i].toObject();
		hm.data_[i].z = p[QStringLiteral("z")].toDouble();
		hm.data_[i].valid = p[QStringLiteral("v")].toBool();
	}
	return hm;
}

bool HeightMap::saveToFile(const QString &path) const {
	QFile f(path);
	if (!f.open(QIODevice::WriteOnly))
		return false;
	const QJsonDocument doc(toJson());
	f.write(doc.toJson(QJsonDocument::Compact));
	return true;
}

HeightMap HeightMap::loadFromFile(const QString &path) {
	QFile f(path);
	if (!f.open(QIODevice::ReadOnly))
		return {};
	const auto doc = QJsonDocument::fromJson(f.readAll());
	if (!doc.isObject())
		return {};
	return fromJson(doc.object());
}

} // namespace laserapp
