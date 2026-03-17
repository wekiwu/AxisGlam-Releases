// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "mesh_import.h"

#include <QFile>
#include <QFileInfo>
#include <QByteArray>
#include <QTextStream>

#include <limits>
#include <cmath>
#include <algorithm>
#include <functional>
#include <queue>
#include <QHash>

// tinyobjloader
#include <tiny_obj_loader.h>

namespace laserapp {

static MeshImportResult loadStlBinary(QFile &f) {
	MeshImportResult out;
	if (!f.isOpen() && !f.open(QIODevice::ReadOnly)) {
		out.error = QStringLiteral("Failed to open file.");
		return out;
	}
	QByteArray data = f.readAll();
	if (data.size() < 84) {
		out.error = QStringLiteral("STL too small.");
		return out;
	}
	const unsigned char *p = reinterpret_cast<const unsigned char *>(data.constData());
	// 80 byte header
	p += 80;
	const quint32 triCount = quint32(p[0]) | (quint32(p[1]) << 8) | (quint32(p[2]) << 16) | (quint32(p[3]) << 24);
	p += 4;
	
	// Validate triangle count to prevent integer overflow and excessive memory allocation
	// Max reasonable mesh: ~10 million triangles (30M vertices, ~360MB just for vertex data)
	constexpr quint32 kMaxTriangles = 10000000;
	if (triCount > kMaxTriangles) {
		out.error = QStringLiteral("STL file has too many triangles (%1). Maximum supported is %2.")
			.arg(triCount).arg(kMaxTriangles);
		return out;
	}
	
	// Check for integer overflow before multiplication
	if (triCount > static_cast<quint32>(std::numeric_limits<int>::max()) / 3) {
		out.error = QStringLiteral("STL file is too large to process safely.");
		return out;
	}
	
	const qsizetype expected = 84 + qsizetype(triCount) * 50;
	if (data.size() < expected) {
		out.error = QStringLiteral("STL appears truncated.");
		return out;
	}
	out.mesh.vertices.reserve(static_cast<int>(triCount) * 3);
	out.mesh.indices.reserve(static_cast<int>(triCount) * 3);
	auto readF = [&](const unsigned char *ptr) -> float {
		float v;
		std::memcpy(&v, ptr, sizeof(float));
		return v;
	};
	qsizetype idxBase = 0;
	for (quint32 i = 0; i < triCount; ++i) {
		// normal
		p += 12;
		for (int v = 0; v < 3; ++v) {
			const float x = readF(p + 0);
			const float y = readF(p + 4);
			const float z = readF(p + 8);
			p += 12;
			
			// Validate float values (check for NaN/Inf)
			if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(z)) {
				// Skip invalid vertices but continue processing
				continue;
			}
			
			out.mesh.vertices.push_back(QVector3D(x, y, z));
			out.mesh.indices.push_back(static_cast<int>(idxBase++));
		}
		// attribute
		p += 2;
	}
	return out;
}

static MeshImportResult loadStlAscii(QFile &f) {
	MeshImportResult out;
	if (!f.isOpen() && !f.open(QIODevice::ReadOnly | QIODevice::Text)) {
		out.error = QStringLiteral("Failed to open file.");
		return out;
	}
	QTextStream ts(&f);
	out.mesh.vertices.reserve(4096);
	out.mesh.indices.reserve(4096);
	qsizetype idxBase = 0;
	while (!ts.atEnd()) {
		const QString line = ts.readLine().trimmed();
		if (!line.startsWith(QStringLiteral("vertex "), Qt::CaseInsensitive)) {
			continue;
		}
		const QStringList parts = line.split(QChar(' '), Qt::SkipEmptyParts);
		if (parts.size() < 4) {
			continue;
		}
		bool okx = false, oky = false, okz = false;
		double x = parts[1].toDouble(&okx);
		double y = parts[2].toDouble(&oky);
		double z = parts[3].toDouble(&okz);
		if (!(okx && oky && okz)) {
			continue;
		}
		out.mesh.vertices.push_back(QVector3D(float(x), float(y), float(z)));
		out.mesh.indices.push_back(int(idxBase++));
	}
	if (out.mesh.indices.size() < 3) {
		out.error = QStringLiteral("No vertices found in ASCII STL.");
	}
	return out;
}

static bool looksLikeAsciiStl(const QByteArray &data) {
	// Heuristic: starts with "solid" and contains "facet" within first chunk.
	const QByteArray head = data.left(512).toLower();
	return head.startsWith("solid") && head.contains("facet");
}

static MeshImportResult loadStl(const QString &filePath) {
	QFile f(filePath);
	if (!f.open(QIODevice::ReadOnly)) {
		MeshImportResult out;
		out.error = QStringLiteral("Failed to open STL.");
		return out;
	}
	const QByteArray head = f.peek(1024);
	f.close();
	if (looksLikeAsciiStl(head)) {
		QFile f2(filePath);
		return loadStlAscii(f2);
	}
	QFile f3(filePath);
	return loadStlBinary(f3);
}

static MeshImportResult loadObj(const QString &filePath) {
	MeshImportResult out;
	tinyobj::ObjReaderConfig cfg;
	cfg.mtl_search_path = QFileInfo(filePath).absolutePath().toStdString();
	cfg.triangulate = true;
	cfg.vertex_color = false;

	tinyobj::ObjReader reader;
	if (!reader.ParseFromFile(filePath.toStdString(), cfg)) {
		out.error = QString::fromStdString(reader.Error());
		if (out.error.trimmed().isEmpty()) {
			out.error = QStringLiteral("OBJ parse failed.");
		}
		return out;
	}
	if (!reader.Warning().empty()) {
		out.warning = QString::fromStdString(reader.Warning());
	}
	const auto &attrib = reader.GetAttrib();
	const auto &shapes = reader.GetShapes();
	if (attrib.vertices.empty()) {
		out.error = QStringLiteral("OBJ has no vertices.");
		return out;
	}

	out.mesh.vertices.reserve(int(attrib.vertices.size() / 3));
	for (size_t i = 0; i + 2 < attrib.vertices.size(); i += 3) {
		out.mesh.vertices.push_back(QVector3D(
			float(attrib.vertices[i + 0]),
			float(attrib.vertices[i + 1]),
			float(attrib.vertices[i + 2])));
	}

	QVector<int> indices;
	indices.reserve(8192);
	for (const auto &shape : shapes) {
		size_t index_offset = 0;
		for (size_t f = 0; f < shape.mesh.num_face_vertices.size(); f++) {
			const int fv = shape.mesh.num_face_vertices[f];
			if (fv < 3) {
				index_offset += size_t(fv);
				continue;
			}
			// Fan-triangulate: works for tris, quads, and N-gons
			int v0idx = -1;
			int prevIdx = -1;
			for (int v = 0; v < fv; v++) {
				tinyobj::index_t idx = shape.mesh.indices[index_offset + size_t(v)];
				if (idx.vertex_index < 0) continue;
				int vi = idx.vertex_index;
				if (v == 0) {
					v0idx = vi;
				} else if (v >= 2 && v0idx >= 0 && prevIdx >= 0) {
					indices.push_back(v0idx);
					indices.push_back(prevIdx);
					indices.push_back(vi);
				}
				prevIdx = vi;
			}
			index_offset += size_t(fv);
		}
	}
	out.mesh.indices = std::move(indices);
	if (!out.mesh.isValid() || out.mesh.indices.isEmpty()) {
		out.error = QStringLiteral("OBJ has no triangles.");
	}
	return out;
}

MeshImportResult loadMeshFromFile(const QString &filePath) {
	const QString ext = QFileInfo(filePath).suffix().toLower();
	if (ext == QStringLiteral("stl")) {
		return loadStl(filePath);
	}
	if (ext == QStringLiteral("obj")) {
		return loadObj(filePath);
	}
	MeshImportResult out;
	out.error = QStringLiteral("Unsupported file type. Use STL or OBJ.");
	return out;
}

// ============================================================================
// Binary STL Export
// ============================================================================

bool exportStlBinary(const QString &filePath, const TriangleMesh &mesh) {
	QFile file(filePath);
	if (!file.open(QIODevice::WriteOnly)) return false;

	// 80-byte header
	QByteArray header(80, '\0');
	file.write(header);

	const uint32_t triCount = static_cast<uint32_t>(mesh.triangleCount());
	file.write(reinterpret_cast<const char *>(&triCount), 4);

	for (int t = 0; t < mesh.triangleCount(); ++t) {
		const auto &v0 = mesh.vertices[mesh.indices[t * 3 + 0]];
		const auto &v1 = mesh.vertices[mesh.indices[t * 3 + 1]];
		const auto &v2 = mesh.vertices[mesh.indices[t * 3 + 2]];

		QVector3D n = QVector3D::crossProduct(v1 - v0, v2 - v0).normalized();

		auto writeV = [&](const QVector3D &v) {
			float xyz[3] = {v.x(), v.y(), v.z()};
			file.write(reinterpret_cast<const char *>(xyz), 12);
		};
		writeV(n);
		writeV(v0);
		writeV(v1);
		writeV(v2);

		uint16_t attr = 0;
		file.write(reinterpret_cast<const char *>(&attr), 2);
	}

	return true;
}

bool exportObj(const QString &filePath, const TriangleMesh &mesh) {
	QFile file(filePath);
	if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) return false;

	QTextStream out(&file);
	out << "# AxisGlam OBJ export\n";
	out << "# vertices: " << mesh.vertices.size() << "\n";
	out << "# triangles: " << mesh.triangleCount() << "\n\n";

	for (const QVector3D &v : mesh.vertices) {
		out << "v " << v.x() << " " << v.y() << " " << v.z() << "\n";
	}

	out << "\n";
	for (int t = 0; t < mesh.triangleCount(); ++t) {
		const int i0 = mesh.indices[t * 3 + 0] + 1;
		const int i1 = mesh.indices[t * 3 + 1] + 1;
		const int i2 = mesh.indices[t * 3 + 2] + 1;
		out << "f " << i0 << " " << i1 << " " << i2 << "\n";
	}

	return out.status() == QTextStream::Ok;
}

// ============================================================================
// PLY Export (binary little-endian)
// ============================================================================

bool exportPly(const QString &filePath, const TriangleMesh &mesh, double scaleMm)
{
	if (!mesh.isValid()) return false;
	QFile f(filePath);
	if (!f.open(QIODevice::WriteOnly)) return false;

	const int nV = mesh.vertices.size();
	const int nF = mesh.triangleCount();

	QByteArray hdr;
	hdr += "ply\n";
	hdr += "format binary_little_endian 1.0\n";
	hdr += "comment AxisGlam export\n";
	if (scaleMm > 0.0)
		hdr += QStringLiteral("comment scale: %1 mm per unit\n").arg(scaleMm).toUtf8();
	hdr += QStringLiteral("element vertex %1\n").arg(nV).toUtf8();
	hdr += "property float x\nproperty float y\nproperty float z\n";
	hdr += QStringLiteral("element face %1\n").arg(nF).toUtf8();
	hdr += "property list uchar int vertex_indices\n";
	hdr += "end_header\n";
	f.write(hdr);

	for (const QVector3D &v : mesh.vertices) {
		float xyz[3] = {v.x(), v.y(), v.z()};
		f.write(reinterpret_cast<const char *>(xyz), 12);
	}
	for (int t = 0; t < nF; ++t) {
		const quint8  cnt = 3;
		const qint32  i0 = mesh.indices[t*3+0], i1 = mesh.indices[t*3+1], i2 = mesh.indices[t*3+2];
		f.write(reinterpret_cast<const char *>(&cnt), 1);
		f.write(reinterpret_cast<const char *>(&i0),  4);
		f.write(reinterpret_cast<const char *>(&i1),  4);
		f.write(reinterpret_cast<const char *>(&i2),  4);
	}
	return f.error() == QFile::NoError;
}

// ============================================================================
// Laplacian Mesh Smoothing
// ============================================================================

TriangleMesh smoothMesh(const TriangleMesh &mesh, int iterations, float lambda)
{
	if (!mesh.isValid() || iterations <= 0) return mesh;

	const int nV = mesh.vertices.size();
	const int nF = mesh.triangleCount();

	// Build neighbour list: for each vertex, which other vertices share an edge.
	QVector<QVector<int>> adj(nV);
	for (int t = 0; t < nF; ++t) {
		const int a = mesh.indices[t*3+0];
		const int b = mesh.indices[t*3+1];
		const int c = mesh.indices[t*3+2];
		// Only add each neighbour once per triangle (duplicates are harmless for
		// Laplacian but we use linear search to avoid QSet overhead on small lists).
		auto addOnce = [](QVector<int> &list, int v) {
			for (int x : list) if (x == v) return;
			list.append(v);
		};
		addOnce(adj[a], b); addOnce(adj[a], c);
		addOnce(adj[b], a); addOnce(adj[b], c);
		addOnce(adj[c], a); addOnce(adj[c], b);
	}

	QVector<QVector3D> pos = mesh.vertices;
	QVector<QVector3D> next(nV);
	for (int iter = 0; iter < iterations; ++iter) {
		for (int v = 0; v < nV; ++v) {
			if (adj[v].isEmpty()) { next[v] = pos[v]; continue; }
			QVector3D avg(0, 0, 0);
			for (int nb : adj[v]) avg += pos[nb];
			avg /= float(adj[v].size());
			next[v] = pos[v] * (1.0f - lambda) + avg * lambda;
		}
		std::swap(pos, next);
	}

	TriangleMesh out;
	out.vertices = std::move(pos);
	out.indices  = mesh.indices;
	return out;
}

// ============================================================================
// Mesh Hole Filling (fan triangulation from boundary loop centroid)
// ============================================================================

TriangleMesh fillMeshHoles(const TriangleMesh &mesh, int maxBoundaryEdges)
{
	if (!mesh.isValid()) return mesh;
	const int nF = mesh.triangleCount();

	// Count how many triangles reference each directed edge (a→b).
	// An undirected boundary edge is one where a→b appears but not b→a.
	QHash<quint64, int> edgeCount;
	edgeCount.reserve(nF * 3);
	auto key = [](int a, int b) -> quint64 { return (quint64(a) << 32) | quint32(b); };
	for (int t = 0; t < nF; ++t) {
		for (int e = 0; e < 3; ++e) {
			const int v0 = mesh.indices[t*3 + e];
			const int v1 = mesh.indices[t*3 + (e+1)%3];
			edgeCount[key(v0, v1)]++;
		}
	}

	// Collect boundary edges: directed edge a→b exists but b→a does not.
	QHash<int, int> boundaryNext;  // maps start vertex → end vertex of boundary edge
	for (auto it = edgeCount.constBegin(); it != edgeCount.constEnd(); ++it) {
		const int a = int(it.key() >> 32);
		const int b = int(it.key() & 0xFFFFFFFF);
		if (!edgeCount.contains(key(b, a)))
			boundaryNext[a] = b;
	}
	if (boundaryNext.isEmpty()) return mesh;

	TriangleMesh out = mesh;

	// Walk boundary loops and fill each one.
	QSet<int> visited;
	for (auto it = boundaryNext.constBegin(); it != boundaryNext.constEnd(); ++it) {
		const int start = it.key();
		if (visited.contains(start)) continue;

		// Walk the loop
		QVector<int> loop;
		int cur = start;
		while (true) {
			if (visited.contains(cur)) break;
			visited.insert(cur);
			loop.append(cur);
			auto nxt = boundaryNext.find(cur);
			if (nxt == boundaryNext.end() || nxt.value() == start) break;
			cur = nxt.value();
		}

		if (loop.size() < 3 || loop.size() > maxBoundaryEdges) continue;

		// Compute centroid and add as a new vertex
		QVector3D centroid(0, 0, 0);
		for (int v : loop) centroid += out.vertices[v];
		centroid /= float(loop.size());
		const int cIdx = out.vertices.size();
		out.vertices.append(centroid);

		// Fan-triangulate: (loop[i], loop[(i+1)%n], centroid)
		const int n = loop.size();
		for (int i = 0; i < n; ++i) {
			out.indices.append(loop[i]);
			out.indices.append(loop[(i + 1) % n]);
			out.indices.append(cIdx);
		}
	}
	return out;
}

// ─── Mesh Decimation (Quadric Error Metrics, Garland & Heckbert 1997) ────────
TriangleMesh decimateMesh(const TriangleMesh &mesh, int targetTriangles)
{
    if (!mesh.isValid()) return mesh;
    const int T = mesh.triangleCount(), V = mesh.vertices.size();
    if (targetTriangles >= T || targetTriangles <= 0) return mesh;

    // Per-vertex quadric: symmetric 4×4 matrix representing accumulated plane errors.
    struct Q4 {
        double m[4][4]{};
        void addPlane(double a, double b, double c, double d) {
            const double p[4]{a, b, c, d};
            for (int i = 0; i < 4; ++i) for (int j = 0; j < 4; ++j) m[i][j] += p[i] * p[j];
        }
        double eval(double x, double y, double z) const {
            const double v[4]{x, y, z, 1.0}; double r = 0.0;
            for (int i = 0; i < 4; ++i) for (int j = 0; j < 4; ++j) r += v[i] * m[i][j] * v[j];
            return r;
        }
        Q4 &operator+=(const Q4 &o) {
            for (int i = 0; i < 4; ++i) for (int j = 0; j < 4; ++j) m[i][j] += o.m[i][j];
            return *this;
        }
        Q4 operator+(const Q4 &o) const { Q4 r = *this; r += o; return r; }
    };

    // Step 1: accumulate per-vertex quadrics from incident face planes
    QVector<Q4> qv(V);
    for (int t = 0; t < T; ++t) {
        const int i0 = mesh.indices[t*3], i1 = mesh.indices[t*3+1], i2 = mesh.indices[t*3+2];
        QVector3D n = QVector3D::crossProduct(mesh.vertices[i1] - mesh.vertices[i0],
                                               mesh.vertices[i2] - mesh.vertices[i0]);
        if (n.lengthSquared() < 1e-12f) continue;
        n.normalize();
        const double a = n.x(), b = n.y(), c = n.z();
        const double d = -(a * double(mesh.vertices[i0].x()) + b * double(mesh.vertices[i0].y())
                           + c * double(mesh.vertices[i0].z()));
        qv[i0].addPlane(a, b, c, d); qv[i1].addPlane(a, b, c, d); qv[i2].addPlane(a, b, c, d);
    }

    // Solve 3×3 linear system A·x = b via Gaussian elimination with partial pivot.
    // Returns true and sets (ox,oy,oz) on success; falls back to midpoint on singular system.
    auto solvePos = [](const Q4 &q, const QVector3D &mid, float &ox, float &oy, float &oz) {
        double aug[3][4];
        for (int i = 0; i < 3; ++i) {
            for (int j = 0; j < 3; ++j) aug[i][j] = q.m[i][j];
            aug[i][3] = -q.m[i][3];
        }
        for (int col = 0; col < 3; ++col) {
            int pivot = col;
            for (int row = col+1; row < 3; ++row)
                if (std::abs(aug[row][col]) > std::abs(aug[pivot][col])) pivot = row;
            if (pivot != col) for (int k = 0; k <= 3; ++k) std::swap(aug[col][k], aug[pivot][k]);
            if (std::abs(aug[col][col]) < 1e-10) { ox = mid.x(); oy = mid.y(); oz = mid.z(); return; }
            for (int row = col+1; row < 3; ++row) {
                const double f = aug[row][col] / aug[col][col];
                for (int k = col; k <= 3; ++k) aug[row][k] -= f * aug[col][k];
            }
        }
        const double zv = aug[2][3] / aug[2][2];
        const double yv = (aug[1][3] - aug[1][2] * zv) / aug[1][1];
        const double xv = (aug[0][3] - aug[0][2] * zv - aug[0][1] * yv) / aug[0][0];
        ox = float(xv); oy = float(yv); oz = float(zv);
    };

    // Step 2: build unique edges and their collapse cost + optimal position
    struct Edge { int v0, v1; double cost; float ox, oy, oz; };
    QHash<quint64, bool> seen; seen.reserve(T * 3);
    QVector<Edge> edges; edges.reserve(T * 3 / 2);
    for (int t = 0; t < T; ++t) {
        for (int e = 0; e < 3; ++e) {
            const int a = mesh.indices[t*3+e], b = mesh.indices[t*3+(e+1)%3];
            if (a == b) continue;
            const int lo = std::min(a, b), hi = std::max(a, b);
            const quint64 key = quint64(lo) * quint64(V) + quint64(hi);
            if (seen.contains(key)) continue;
            seen.insert(key, true);
            const Q4 qe = qv[lo] + qv[hi];
            const QVector3D mid = (mesh.vertices[lo] + mesh.vertices[hi]) * 0.5f;
            float ox, oy, oz;
            solvePos(qe, mid, ox, oy, oz);
            edges.append({lo, hi, qe.eval(ox, oy, oz), ox, oy, oz});
        }
    }
    std::sort(edges.begin(), edges.end(),
              [](const Edge &a, const Edge &b) { return a.cost < b.cost; });

    // Step 3: greedy QEM collapses via lazy-deletion min-heap.
    // After each collapse the updated quadric Q[r0] = Q[r0]+Q[r1] is used to
    // re-insert fresh edges for all neighbours of r0, keeping heap ordering
    // accurate.  Stale entries are recognised by root(e.v) != e.v and skipped
    // without rebuilding the heap — O(log n) amortised per collapse vs. O(n²)
    // for a full re-sort, with substantially better quality above 60% reduction.
    QVector<int> parent(V); for (int i = 0; i < V; ++i) parent[i] = i;
    // Path-halving union-find root — plain auto lambda avoids std::function type-erasure
    // overhead, which matters here since root() is called O(T×9) times during collapse.
    auto root = [&](int x) -> int {
        while (parent[x] != x) { parent[x] = parent[parent[x]]; x = parent[x]; } return x;
    };
    QVector<bool> dead(T, false);
    QVector<QVector3D> pos = mesh.vertices;
    QVector<QVector<int>> adj(V);
    for (int t = 0; t < T; ++t) for (int k = 0; k < 3; ++k) adj[mesh.indices[t*3+k]].append(t);

    // Build min-heap from the initial edge list.
    // std::priority_queue requires std::vector; QList is not directly compatible, so we
    // transfer elements once into a temporary vector and move it into the heap.
    auto cmp = [](const Edge &a, const Edge &b) { return a.cost > b.cost; };
    std::vector<Edge> edgesVec(edges.begin(), edges.end());
    std::priority_queue<Edge, std::vector<Edge>, decltype(cmp)> pq(cmp, std::move(edgesVec));

    int live = T;
    while (!pq.empty() && live > targetTriangles) {
        Edge e = pq.top(); pq.pop();
        const int r0 = root(e.v0), r1 = root(e.v1);
        if (r0 == r1)                  continue;   // already merged
        if (r0 != e.v0 || r1 != e.v1) continue;   // stale: representatives changed
        // Refresh optimal position with accumulated quadrics — earlier collapses may
        // have grown qv[r0] or qv[r1] without reinserting this specific edge entry.
        solvePos(qv[r0] + qv[r1], (pos[r0] + pos[r1]) * 0.5f, e.ox, e.oy, e.oz);
        // Mark shared faces dead
        int deleted = 0;
        for (int fi : adj[r0]) {
            if (dead[fi]) continue;
            for (int k = 0; k < 3; ++k) {
                if (root(mesh.indices[fi*3+k]) == r1) { dead[fi] = true; ++deleted; break; }
            }
        }
        if (deleted == 0) continue;
        live -= deleted;
        // Merge r1 → r0 at the refreshed optimal position
        pos[r0] = QVector3D(e.ox, e.oy, e.oz);
        qv[r0] += qv[r1];
        parent[r1] = r0;
        for (int fi : adj[r1]) adj[r0].append(fi);
        adj[r1].clear();
        // Re-insert updated edges for every unique neighbour of r0 so the heap
        // reflects the new accumulated quadric Q[r0].
        QSet<quint64> seen;
        for (int fi : adj[r0]) {
            if (dead[fi]) continue;
            for (int k = 0; k < 3; ++k) {
                const int nb = root(mesh.indices[fi * 3 + k]);
                if (nb == r0) continue;
                const quint64 ekey = quint64(std::min(r0, nb)) * quint64(V)
                                   + quint64(std::max(r0, nb));
                // Qt6 QSet::insert returns iterator, not pair — use contains() for dedup check.
                if (seen.contains(ekey)) continue;
                seen.insert(ekey);
                const Q4 qne = qv[r0] + qv[nb];
                float nx, ny, nz;
                solvePos(qne, (pos[r0] + pos[nb]) * 0.5f, nx, ny, nz);
                pq.push({r0, nb, qne.eval(nx, ny, nz), nx, ny, nz});
            }
        }
    }

    // Step 4: rebuild output mesh with remapped vertex IDs
    QVector<int> remap(V, -1);
    QVector<QVector3D> outV;
    QVector<int> outIdx; outIdx.reserve(live * 3);
    for (int t = 0; t < T; ++t) {
        if (dead[t]) continue;
        int tri[3];
        for (int k = 0; k < 3; ++k) {
            const int r = root(mesh.indices[t*3+k]);
            if (remap[r] < 0) { remap[r] = outV.size(); outV.append(pos[r]); }
            tri[k] = remap[r];
        }
        if (tri[0] == tri[1] || tri[1] == tri[2] || tri[0] == tri[2]) continue;
        outIdx.append(tri[0]); outIdx.append(tri[1]); outIdx.append(tri[2]);
    }
    TriangleMesh out; out.vertices = std::move(outV); out.indices = std::move(outIdx);
    return out;
}

} // namespace laserapp
