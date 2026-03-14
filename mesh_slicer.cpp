// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "mesh_slicer.h"

#include <QRectF>
#include <QPointF>
#include <QtMath>

#include <algorithm>
#include <cmath>
#include <limits>
#include <unordered_map>
#include <vector>

namespace laserapp {
using namespace Clipper2Lib;

static constexpr int64_t kScale = kSliceClipperScale; // 1 unit = 0.001mm

static inline int64_t mmToI(double mm) {
	return (int64_t)llround(mm * double(kScale));
}

static inline double iToMm(int64_t v) {
	return double(v) / double(kScale);
}

static inline Point64 toP64(double xMm, double yMm) {
	return Point64(mmToI(xMm), mmToI(yMm));
}

static inline Point64 snapP64(const Point64 &p) {
	// Weld points to a small grid to improve loop closure.
	// With real-world meshes, floating-point intersection math can cause shared-edge
	// endpoints to differ by ~1 unit at kSliceClipperScale (0.001mm), which breaks
	// exact endpoint hashing and prevents stitching.
	// 0.01mm snap is typically far below laser kerf and greatly improves robustness.
	static constexpr int64_t snap = 10; // 10 * 0.001mm = 0.01mm
	auto snapCoord = [&](int64_t v) -> int64_t {
		if (snap <= 1) return v;
		if (v >= 0) return ((v + snap / 2) / snap) * snap;
		return -(((-v + snap / 2) / snap) * snap);
	};
	return Point64(snapCoord(p.x), snapCoord(p.y));
}

static inline uint64_t hashPoint(const Point64 &p) {
	// pack into 64-bit hash
	return (uint64_t(uint32_t(p.x)) << 32) ^ uint64_t(uint32_t(p.y));
}

static inline bool planeIntersectSegment(double z0, double z1, double zPlane, double &t) {
	// Robust-ish plane/segment intersection for slicing:
	// - Treat near-plane values as on-plane (eps)
	// - Ignore coplanar segments (both endpoints on plane)
	// - Allow a tiny tolerance for endpoint hits
	static constexpr double eps = 1e-9;
	double d0 = z0 - zPlane;
	double d1 = z1 - zPlane;
	if (std::abs(d0) < eps) d0 = 0.0;
	if (std::abs(d1) < eps) d1 = 0.0;
	if ((d0 == 0.0) && (d1 == 0.0)) return false;
	if ((d0 > 0.0 && d1 > 0.0) || (d0 < 0.0 && d1 < 0.0)) return false;
	const double denom = (z1 - z0);
	if (std::abs(denom) < eps) return false;
	t = (zPlane - z0) / denom;
	if (t < -1e-12 || t > 1.0 + 1e-12) return false;
	if (t < 0.0) t = 0.0;
	if (t > 1.0) t = 1.0;
	return true;
}

static QVector3D scaleV(const QVector3D &v, double s) {
	return QVector3D(float(v.x() * s), float(v.y() * s), float(v.z() * s));
}

static void project2D(const QVector3D &vMm, SliceAxis axis, double &outXmm, double &outYmm, double &outZmm) {
	if (axis == SliceAxis::Z) {
		outXmm = vMm.x();
		outYmm = vMm.y();
		outZmm = vMm.z();
	} else if (axis == SliceAxis::Y) {
		outXmm = vMm.x();
		outYmm = vMm.z();
		outZmm = vMm.y();
	} else {
		outXmm = vMm.y();
		outYmm = vMm.z();
		outZmm = vMm.x();
	}
}

struct Seg {
	Point64 a;
	Point64 b;
};

static QRectF boundsOfPathsMm(const Paths64 &paths) {
	QRectF b;
	for (const auto &p : paths) {
		for (const auto &pt : p) {
			const QPointF q(iToMm(pt.x), iToMm(pt.y));
			b = b.isNull() ? QRectF(q, QSizeF(0, 0)) : b.united(QRectF(q, QSizeF(0, 0)));
		}
	}
	return b;
}

static Paths64 stitchSegmentsToClosedPaths(const std::vector<Seg> &segs) {
	// Build an undirected multigraph of segment endpoints and walk edges.
	// This is intentionally tolerant of typical STL floating-point artifacts.
	std::unordered_map<uint64_t, std::vector<uint64_t>> adj;
	adj.reserve(segs.size() * 2);
	std::unordered_map<uint64_t, Point64> keyToPoint;
	keyToPoint.reserve(segs.size() * 2);

	auto keyOf = [&](const Point64 &p) -> uint64_t {
		const uint64_t k = hashPoint(p);
		keyToPoint.emplace(k, p);
		return k;
	};

	for (const auto &s : segs) {
		if (s.a == s.b) continue;
		const uint64_t ka = keyOf(s.a);
		const uint64_t kb = keyOf(s.b);
		adj[ka].push_back(kb);
		adj[kb].push_back(ka);
	}

	auto removeOne = [&](uint64_t from, uint64_t to) {
		auto it = adj.find(from);
		if (it == adj.end()) return;
		auto &vec = it->second;
		for (size_t i = 0; i < vec.size(); ++i) {
			if (vec[i] == to) {
				vec[i] = vec.back();
				vec.pop_back();
				return;
			}
		}
	};

	auto takeEdge = [&](uint64_t cur, uint64_t prev, uint64_t &nextOut) -> bool {
		auto it = adj.find(cur);
		if (it == adj.end() || it->second.empty()) return false;
		auto &vec = it->second;
		// Prefer not going directly back if possible.
		uint64_t next = vec.back();
		if (next == prev && vec.size() >= 2) {
			next = vec[vec.size() - 2];
		}
		// Remove the undirected edge (cur<->next)
		removeOne(cur, next);
		removeOne(next, cur);
		nextOut = next;
		return true;
	};

	auto closeEnough = [&](const Point64 &a, const Point64 &b) -> bool {
		// Allow a tiny closure tolerance (in scaled units). Keep conservative.
		const int64_t dx = a.x - b.x;
		const int64_t dy = a.y - b.y;
		const int64_t tol = 25; // 0.025mm
		return (std::abs(dx) <= tol) && (std::abs(dy) <= tol);
	};

	Paths64 out;
	out.reserve(size_t(std::max<int>(1, int(segs.size() / 4))));

	// Iterate vertices; while edges remain, start a walk.
	for (auto &kv : adj) {
		const uint64_t startKey = kv.first;
		while (!adj[startKey].empty()) {
			Path64 path;
			path.reserve(256);
			uint64_t cur = startKey;
			uint64_t prev = 0;
			path.push_back(keyToPoint[cur]);

			int guard = 0;
			while (guard++ < 200000) {
				uint64_t next;
				if (!takeEdge(cur, prev, next)) break;
				path.push_back(keyToPoint[next]);
				prev = cur;
				cur = next;
				if (cur == startKey) break;
			}

			if (path.size() < 3) continue;
			// If we returned to start, strip duplicate endpoint.
			if (path.size() >= 4 && path.front() == path.back()) {
				path.pop_back();
			}
			// If almost closed, snap closed.
			if (path.front() != path.back() && closeEnough(path.front(), path.back())) {
				path.back() = path.front();
				path.pop_back();
			}
			// Accept only closed paths.
			if (path.size() >= 3 && path.front() == path.back()) {
				path.pop_back();
			}
			if (path.size() >= 3 && path.front() == keyToPoint[cur] && cur == startKey) {
				out.push_back(std::move(path));
			}
		}
	}

	Paths64 cleaned;
	cleaned.reserve(out.size());
	for (auto &p : out) {
		Path64 t = TrimCollinear(p, false);
		if (t.size() >= 3) cleaned.push_back(std::move(t));
	}
	return cleaned;
}

static Paths64 makeRectilinearInfillOpen(const Paths64 &region, double spacingMm, double angleDeg) {
	if (region.empty() || spacingMm <= 0.0) return Paths64();

	const QRectF b = boundsOfPathsMm(region);
	if (!b.isValid() || b.isNull()) return Paths64();

	// Expand a bit to avoid edge misses
	QRectF bb = b.adjusted(-spacingMm, -spacingMm, spacingMm, spacingMm);

	// Generate axis-aligned lines in local space, then rotate.
	const double ang = qDegreesToRadians(angleDeg);
	const double ca = std::cos(ang);
	const double sa = std::sin(ang);

	auto rot = [&](double x, double y) -> QPointF {
		return QPointF(x * ca - y * sa, x * sa + y * ca);
	};
	auto invrot = [&](double x, double y) -> QPointF {
		// rotate by -ang
		return QPointF(x * ca + y * sa, -x * sa + y * ca);
	};

	// Transform bbox corners into infill space to find extents.
	QVector<QPointF> corners;
	corners << invrot(bb.left(), bb.top())
			<< invrot(bb.right(), bb.top())
			<< invrot(bb.right(), bb.bottom())
			<< invrot(bb.left(), bb.bottom());
	double minX = corners[0].x(), maxX = corners[0].x();
	double minY = corners[0].y(), maxY = corners[0].y();
	for (const auto &c : corners) {
		minX = std::min(minX, c.x());
		maxX = std::max(maxX, c.x());
		minY = std::min(minY, c.y());
		maxY = std::max(maxY, c.y());
	}

	Paths64 lines;
	const double span = (maxX - minX);
	const double longLen = std::max(span, (maxY - minY)) + 4.0 * spacingMm;

	const int n = int(std::ceil((maxY - minY) / spacingMm)) + 1;
	lines.reserve(std::max(0, n));
	for (int i = 0; i < n; ++i) {
		const double y = minY + double(i) * spacingMm;
		const QPointF a = rot(minX - longLen, y);
		const QPointF b2 = rot(maxX + longLen, y);
		Path64 line;
		line.push_back(toP64(a.x(), a.y()));
		line.push_back(toP64(b2.x(), b2.y()));
		lines.push_back(std::move(line));
	}

	// Clip open paths against region using Clipper (Intersection)
	Clipper64 c;
	c.AddOpenSubject(lines);
	c.AddClip(region);
	Paths64 closed;
	Paths64 open;
	c.Execute(ClipType::Intersection, FillRule::EvenOdd, closed, open);
	(void)closed;
	return open;
}

SlicesResult sliceMeshTo2D(const TriangleMesh &mesh, const SliceSettings &settings) {
	SlicesResult out;
	if (!mesh.isValid()) {
		out.error = QStringLiteral("Mesh is empty or invalid.");
		return out;
	}
	if (!(settings.sliceThicknessMm > 0.0)) {
		out.error = QStringLiteral("Slice thickness must be > 0.");
		return out;
	}
	if (!(settings.modelUnitsToMm > 0.0)) {
		out.error = QStringLiteral("Model scale must be > 0.");
		return out;
	}

	double zMin = std::numeric_limits<double>::infinity();
	double zMax = -std::numeric_limits<double>::infinity();
	QVector<QVector3D> vertsMm;
	vertsMm.reserve(mesh.vertices.size());
	for (const auto &v : mesh.vertices) {
		const QVector3D vv = scaleV(v, settings.modelUnitsToMm);
		vertsMm.push_back(vv);
		double x, y, z;
		project2D(vv, settings.axis, x, y, z);
		zMin = std::min(zMin, z);
		zMax = std::max(zMax, z);
	}
	if (!std::isfinite(zMin) || !std::isfinite(zMax) || zMax <= zMin) {
		out.error = QStringLiteral("Mesh bounds invalid.");
		return out;
	}

	// Sample planes at the center of each slice band instead of on the boundary.
	// This avoids the common "first slice is coplanar with the model's min face" degeneracy,
	// and also produces a reasonable single-slice result when thickness > model height.
	const double height = (zMax - zMin);
	const int sliceCount = std::max(1, int(std::ceil(height / settings.sliceThicknessMm)));
	out.slices.resize(sliceCount);

	int maxSegs = 0;
	int maxLoops = 0;
	double maxPlane = 0.0;
	for (int si = 0; si < sliceCount; ++si) {
		double zPlane = zMin + (double(si) + 0.5) * settings.sliceThicknessMm;
		// Clamp a hair inside the bounds to avoid hitting coplanar triangles exactly.
		const double pad = std::min(1e-6, 0.01 * settings.sliceThicknessMm);
		zPlane = std::max(zMin + pad, std::min(zMax - pad, zPlane));
		out.slices[si].planePosMm = zPlane;
		std::vector<Seg> segs;
		segs.reserve(size_t(mesh.triangleCount()));
		for (int ti = 0; ti < mesh.indices.size(); ti += 3) {
			const int i0 = mesh.indices[ti + 0];
			const int i1 = mesh.indices[ti + 1];
			const int i2 = mesh.indices[ti + 2];
			if (i0 < 0 || i1 < 0 || i2 < 0 || i0 >= vertsMm.size() || i1 >= vertsMm.size() || i2 >= vertsMm.size()) {
				continue;
			}
			double x0, y0, z0;
			double x1, y1, z1;
			double x2, y2, z2;
			project2D(vertsMm[i0], settings.axis, x0, y0, z0);
			project2D(vertsMm[i1], settings.axis, x1, y1, z1);
			project2D(vertsMm[i2], settings.axis, x2, y2, z2);

			QVector<Point64> pts;
			double t;
			if (planeIntersectSegment(z0, z1, zPlane, t)) {
				pts.push_back(snapP64(toP64(x0 + (x1 - x0) * t, y0 + (y1 - y0) * t)));
			}
			if (planeIntersectSegment(z1, z2, zPlane, t)) {
				pts.push_back(snapP64(toP64(x1 + (x2 - x1) * t, y1 + (y2 - y1) * t)));
			}
			if (planeIntersectSegment(z2, z0, zPlane, t)) {
				pts.push_back(snapP64(toP64(x2 + (x0 - x2) * t, y2 + (y0 - y2) * t)));
			}
			if (pts.size() < 2) continue;
			if (pts.size() > 2) {
				// collapse duplicates
				QVector<Point64> uniq;
				uniq.reserve(2);
				for (const auto &p : pts) {
					bool dup = false;
					for (const auto &q : uniq) if (p == q) { dup = true; break; }
					if (!dup) uniq.push_back(p);
				}
				pts = uniq;
			}
			if (pts.size() == 2 && pts[0] != pts[1]) {
				segs.push_back(Seg{pts[0], pts[1]});
			}
		}
		if ((int)segs.size() > maxSegs) {
			maxSegs = (int)segs.size();
			maxPlane = zPlane;
		}

		Paths64 loops = stitchSegmentsToClosedPaths(segs);
		if ((int)loops.size() > maxLoops) {
			maxLoops = (int)loops.size();
			maxPlane = zPlane;
		}
		if (loops.empty()) {
			continue;
		}

		// Union to clean up overlaps
		Paths64 region = Union(loops, FillRule::EvenOdd);
		if (region.empty()) {
			// Some meshes produce valid stitched loops that Clipper's boolean cleanup can
			// collapse to empty (e.g. self-intersections / near-degenerate rings). Keep the
			// raw loops so we still generate output rather than silently dropping contours.
			region = loops;
		}

		SliceResult &sr = out.slices[si];
		sr.cutClosed = region;

		// Hollow shell
		if (settings.hollowEnabled && settings.shellThicknessMm > 0.0) {
			const int64_t delta = -mmToI(settings.shellThicknessMm);
			Paths64 inset = InflatePaths(region, double(delta), JoinType::Round, EndType::Polygon);
			Paths64 ring = Difference(region, inset, FillRule::EvenOdd);
			sr.cutClosed = ring;
			// Infill should go into inset area if enabled.
			region = inset;
		}

		if (settings.infillEnabled && settings.infillSpacingMm > 0.0) {
			sr.infillOpen = makeRectilinearInfillOpen(region, settings.infillSpacingMm, settings.infillAngleDeg);
		}
	}

	// Remove empty slices at ends (preserve planePosMm by keeping it in the SliceResult objects)
	while (!out.slices.isEmpty() && out.slices.front().cutClosed.empty() && out.slices.front().infillOpen.empty()) out.slices.removeFirst();
	while (!out.slices.isEmpty() && out.slices.back().cutClosed.empty() && out.slices.back().infillOpen.empty()) out.slices.removeLast();
	if (out.slices.isEmpty()) {
		out.error = QStringLiteral(
			"Slicing produced no contours (mesh may be empty/non-manifold or thickness too large).\n"
			"Note: coplanar triangles are not handled in this MVP.\n\n"
			"Debug: zMin=%1 zMax=%2 height=%3 slices=%4 maxSegs=%5 maxLoops=%6 @z=%7")
				.arg(zMin, 0, 'f', 4)
				.arg(zMax, 0, 'f', 4)
				.arg((zMax - zMin), 0, 'f', 4)
				.arg(sliceCount)
				.arg(maxSegs)
				.arg(maxLoops)
				.arg(maxPlane, 0, 'f', 4);
	}
	return out;
}

} // namespace laserapp
