// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "marching_cubes_surface.h"
#include "tsdf_volume.h"
#include <QHash>
#include <QVector3D>
#include <cmath>

#ifndef M_PI
static constexpr double M_PI = 3.14159265358979323846;
#endif

namespace laserapp {

// ─── Grid index helpers ───────────────────────────────────────────────────────
static inline int gidx(int x, int y, int z, int N)
{
    return x * N * N + y * N + z;
}

// Pack (x,y,z) each in [0,N-1] into a 64-bit unique key (stride = N).
static inline quint64 gkey(int x, int y, int z, int N)
{
    return (quint64)x * ((quint64)N * N) + (quint64)y * (quint64)N + (quint64)z;
}

// ─── 3×3×3 box blur (one pass) ───────────────────────────────────────────────
static void boxBlur(QVector<float> &grid, int N)
{
    const QVector<float> src = grid;
    for (int x = 1; x < N - 1; ++x)
        for (int y = 1; y < N - 1; ++y)
            for (int z = 1; z < N - 1; ++z) {
                float s = 0.f;
                for (int dx = -1; dx <= 1; ++dx)
                    for (int dy = -1; dy <= 1; ++dy)
                        for (int dz = -1; dz <= 1; ++dz)
                            s += src[gidx(x+dx, y+dy, z+dz, N)];
                grid[gidx(x, y, z, N)] = s * (1.f / 27.f);
            }
}

// ─────────────────────────────────────────────────────────────────────────────
QVector<QVector3D> depthMapToPointCloud(const QImage &depthMap,
                                        float fovDeg, float depthRange)
{
    if (depthMap.isNull()) return {};
    const QImage gray = depthMap.convertToFormat(QImage::Format_Grayscale8);
    const int W = gray.width(), H = gray.height();
    if (W < 2 || H < 2) return {};

    const float tanHalfFov = std::tan(fovDeg * float(M_PI) / 360.f);
    const float cx = W * 0.5f, cy = H * 0.5f;
    const float focalLen = cx / tanHalfFov;   // pixels

    QVector<QVector3D> pts;
    pts.reserve((W / 4) * (H / 4));

    for (int y = 0; y < H; y += 4) {
        const uchar *row = gray.constScanLine(y);
        for (int x = 0; x < W; x += 4) {
            const uchar v = row[x];
            if (v == 0) continue;
            const float d = (v / 255.f) * depthRange;
            pts.append(QVector3D((x - cx) * d / focalLen,
                                 -(y - cy) * d / focalLen,   // Y flipped
                                 -d));                        // looking into -Z
        }
    }
    return pts;
}

// ─────────────────────────────────────────────────────────────────────────────
TriangleMesh pointCloudToMesh(const QVector<QVector3D> &points, int resolution)
{
    if (points.isEmpty()) return {};

    // ── 1. Bounding box ──────────────────────────────────────────────────────
    QVector3D mn = points[0], mx = points[0];
    for (const auto &p : points) {
        if (p.x() < mn.x()) mn.setX(p.x());  if (p.x() > mx.x()) mx.setX(p.x());
        if (p.y() < mn.y()) mn.setY(p.y());  if (p.y() > mx.y()) mx.setY(p.y());
        if (p.z() < mn.z()) mn.setZ(p.z());  if (p.z() > mx.z()) mx.setZ(p.z());
    }
    const QVector3D dim = mx - mn;
    const float maxDim = qMax(qMax(dim.x(), dim.y()), dim.z());
    if (maxDim < 1e-9f) return {};

    // ── 2. Voxel grid setup ──────────────────────────────────────────────────
    // Points map into voxels [1 .. resolution] so border [0] and [N-1] stay empty.
    const int N = resolution + 2;    // grid side: add 1-cell border on each side
    // scale: world unit → voxel units; point mn maps to voxel coordinate 1.
    const float scale = float(resolution - 1) / maxDim;
    // world(voxCoord) = mn + (voxCoord - 1) / scale
    // voxCoord(world) = (world - mn) * scale + 1
    const auto toVox = [&](const QVector3D &p) -> QVector3D {
        return (p - mn) * scale + QVector3D(1.f, 1.f, 1.f);
    };
    const auto toWorld = [&](float vx, float vy, float vz) -> QVector3D {
        return QVector3D(mn.x() + (vx - 1.f) / scale,
                         mn.y() + (vy - 1.f) / scale,
                         mn.z() + (vz - 1.f) / scale);
    };

    // ── 3. Point cloud → density voxel grid ──────────────────────────────────
    QVector<float> grid(N * N * N, 0.f);
    for (const auto &p : points) {
        const QVector3D v = toVox(p);
        const int ix = int(v.x()), iy = int(v.y()), iz = int(v.z());
        if (ix >= 0 && ix < N && iy >= 0 && iy < N && iz >= 0 && iz < N)
            grid[gidx(ix, iy, iz, N)] = 1.f;
    }

    // ── 4. Morphological dilation (fill holes in sparse cloud) ───────────────
    for (int pass = 0; pass < 3; ++pass) {
        QVector<float> dilated = grid;
        for (int x = 1; x < N - 1; ++x)
            for (int y = 1; y < N - 1; ++y)
                for (int z = 1; z < N - 1; ++z) {
                    if (grid[gidx(x, y, z, N)] > 0.5f) continue;
                    if (grid[gidx(x-1,y,z,N)] > 0.5f || grid[gidx(x+1,y,z,N)] > 0.5f ||
                        grid[gidx(x,y-1,z,N)] > 0.5f || grid[gidx(x,y+1,z,N)] > 0.5f ||
                        grid[gidx(x,y,z-1,N)] > 0.5f || grid[gidx(x,y,z+1,N)] > 0.5f)
                        dilated[gidx(x, y, z, N)] = 0.5f;
                }
        // Hard-threshold after dilation
        for (float &v : dilated) v = v > 0.5f ? 1.f : 0.f;
        grid = dilated;
    }

    // ── 5. Box-blur to produce a smooth isosurface ───────────────────────────
    boxBlur(grid, N);
    boxBlur(grid, N);

    // ── 6. Naive Surface Nets ─────────────────────────────────────────────────
    // Pass A: assign one vertex to each "surface voxel" (one side occupied, other not).
    QHash<quint64, int> vertexIndex;
    vertexIndex.reserve(4096);
    QVector<QVector3D> vertices;
    vertices.reserve(4096);

    for (int x = 1; x < N - 1; ++x)
        for (int y = 1; y < N - 1; ++y)
            for (int z = 1; z < N - 1; ++z) {
                const bool inside = grid[gidx(x, y, z, N)] > 0.5f;
                // Check 6-connected neighbours for a crossing
                bool crossing = false;
                const int nb[6][3] = {{1,0,0},{-1,0,0},{0,1,0},{0,-1,0},{0,0,1},{0,0,-1}};
                for (const auto &d : nb) {
                    if ((grid[gidx(x+d[0], y+d[1], z+d[2], N)] > 0.5f) != inside) {
                        crossing = true; break;
                    }
                }
                if (!crossing) continue;
                vertexIndex[gkey(x, y, z, N)] = vertices.size();
                vertices.append(toWorld(x + 0.5f, y + 0.5f, z + 0.5f));
            }

    if (vertices.isEmpty()) return {};

    // Pass B: for each crossing edge along X/Y/Z, emit a quad from the 4
    // ring-cells surrounding that edge.  get(cx,cy,cz) → vertex index or -1.
    const auto get = [&](int cx, int cy, int cz) -> int {
        if (cx < 0 || cx >= N || cy < 0 || cy >= N || cz < 0 || cz >= N) return -1;
        return vertexIndex.value(gkey(cx, cy, cz, N), -1);
    };
    QVector<int> indices;
    indices.reserve(vertices.size() * 6);

    for (int x = 1; x < N - 2; ++x)
        for (int y = 1; y < N - 2; ++y)
            for (int z = 1; z < N - 2; ++z) {
                const bool v000 = grid[gidx(x,   y,   z,   N)] > 0.5f;
                const bool v100 = grid[gidx(x+1, y,   z,   N)] > 0.5f;
                const bool v010 = grid[gidx(x,   y+1, z,   N)] > 0.5f;
                const bool v001 = grid[gidx(x,   y,   z+1, N)] > 0.5f;

                // Edge along X: ring cells are (x,y,z),(x,y-1,z),(x,y-1,z-1),(x,y,z-1)
                // Normal points in +X when v000 is inside.
                if (v000 != v100) {
                    int i0 = get(x,  y,   z  );
                    int i1 = get(x,  y-1, z  );
                    int i2 = get(x,  y-1, z-1);
                    int i3 = get(x,  y,   z-1);
                    if (i0 >= 0 && i1 >= 0 && i2 >= 0 && i3 >= 0) {
                        if (v000) { indices << i0 << i1 << i2;  indices << i0 << i2 << i3; }
                        else      { indices << i0 << i2 << i1;  indices << i0 << i3 << i2; }
                    }
                }

                // Edge along Y: ring cells are (x,y,z),(x,y,z-1),(x-1,y,z-1),(x-1,y,z)
                // Normal points in +Y when v000 is inside.
                if (v000 != v010) {
                    int i0 = get(x,   y, z  );
                    int i1 = get(x,   y, z-1);
                    int i2 = get(x-1, y, z-1);
                    int i3 = get(x-1, y, z  );
                    if (i0 >= 0 && i1 >= 0 && i2 >= 0 && i3 >= 0) {
                        if (v000) { indices << i0 << i1 << i2;  indices << i0 << i2 << i3; }
                        else      { indices << i0 << i2 << i1;  indices << i0 << i3 << i2; }
                    }
                }

                // Edge along Z: ring cells are (x,y,z),(x-1,y,z),(x-1,y-1,z),(x,y-1,z)
                // Normal points in +Z when v000 is inside.
                if (v000 != v001) {
                    int i0 = get(x,   y,   z);
                    int i1 = get(x-1, y,   z);
                    int i2 = get(x-1, y-1, z);
                    int i3 = get(x,   y-1, z);
                    if (i0 >= 0 && i1 >= 0 && i2 >= 0 && i3 >= 0) {
                        if (v000) { indices << i0 << i1 << i2;  indices << i0 << i2 << i3; }
                        else      { indices << i0 << i2 << i1;  indices << i0 << i3 << i2; }
                    }
                }
            }

    if (indices.isEmpty()) return {};

    // ── 7. Laplacian smoothing (3 passes) ────────────────────────────────────
    const int nv = vertices.size();
    for (int pass = 0; pass < 3; ++pass) {
        QVector<QVector3D> sumN(nv, QVector3D(0, 0, 0));
        QVector<int>       cnt(nv, 0);
        for (int i = 0; i < indices.size(); i += 3) {
            for (int j = 0; j < 3; ++j) {
                const int a = indices[i + j], b = indices[i + (j + 1) % 3];
                sumN[a] += vertices[b]; ++cnt[a];
                sumN[b] += vertices[a]; ++cnt[b];
            }
        }
        for (int i = 0; i < nv; ++i)
            if (cnt[i] > 0)
                vertices[i] = (vertices[i] + sumN[i] / float(cnt[i])) * 0.5f;
    }

    TriangleMesh mesh;
    mesh.vertices = std::move(vertices);
    mesh.indices  = std::move(indices);
    return mesh;
}

// ─────────────────────────────────────────────────────────────────────────────
TriangleMesh tsdfFusionToMesh(const QVector<DepthFrame> &depthFrames,
                               const QVector<QVector3D>  &sparseCloud,
                               int resolution)
{
    if (depthFrames.isEmpty()) return {};

    // Build TSDF volume sized to the sparse cloud AABB.
    TsdfVolume vol = createTsdfFromPointCloud(sparseCloud, resolution);

    // Integrate every depth frame.
    for (const auto &frame : depthFrames)
        vol.integrate(frame);

    return vol.extractMesh();
}

} // namespace laserapp
