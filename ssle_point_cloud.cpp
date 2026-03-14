// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "ssle_point_cloud.h"
#include "mesh_import.h"

#include <QImage>
#include <QtMath>
#include <algorithm>
#include <random>

namespace laserapp {

// ─── Bounding box ───────────────────────────────────────────────────────────

void SslePointCloud::updateBoundingBox()
{
    if (points.isEmpty()) {
        std::fill(std::begin(boundingBox), std::end(boundingBox), 0.0);
        return;
    }
    double minX = 1e18, minY = 1e18, minZ = 1e18;
    double maxX = -1e18, maxY = -1e18, maxZ = -1e18;
    for (const auto &p : points) {
        if (p.x() < minX) minX = p.x();
        if (p.y() < minY) minY = p.y();
        if (p.z() < minZ) minZ = p.z();
        if (p.x() > maxX) maxX = p.x();
        if (p.y() > maxY) maxY = p.y();
        if (p.z() > maxZ) maxZ = p.z();
    }
    boundingBox[0] = minX; boundingBox[1] = minY; boundingBox[2] = minZ;
    boundingBox[3] = maxX; boundingBox[4] = maxY; boundingBox[5] = maxZ;
}

// ─── Helpers ────────────────────────────────────────────────────────────────

/// Compute the bounding box of a mesh.
static void meshBounds(const TriangleMesh &mesh,
                       double &minX, double &minY, double &minZ,
                       double &maxX, double &maxY, double &maxZ)
{
    minX = minY = minZ = 1e18;
    maxX = maxY = maxZ = -1e18;
    for (const auto &v : mesh.vertices) {
        if (v.x() < minX) minX = v.x();
        if (v.y() < minY) minY = v.y();
        if (v.z() < minZ) minZ = v.z();
        if (v.x() > maxX) maxX = v.x();
        if (v.y() > maxY) maxY = v.y();
        if (v.z() > maxZ) maxZ = v.z();
    }
}

/// Compute transform to fit mesh into glass block, centering and scaling.
static void computeFitTransform(const TriangleMesh &mesh,
                                const PointCloudSettings &s,
                                QVector3D &offset, double &scale)
{
    double minX, minY, minZ, maxX, maxY, maxZ;
    meshBounds(mesh, minX, minY, minZ, maxX, maxY, maxZ);

    const double meshW = maxX - minX;
    const double meshH = maxY - minY;
    const double meshD = maxZ - minZ;

    // Available glass volume minus surface offset
    const double availW = s.glassSizeMm[0] - 2.0 * s.surfaceOffsetMm;
    const double availH = s.glassSizeMm[1] - 2.0 * s.surfaceOffsetMm;
    const double availD = s.maxDepthMm - s.surfaceOffsetMm;

    if (s.autoScale && meshW > 0 && meshH > 0 && meshD > 0) {
        const double sx = availW / meshW;
        const double sy = availH / meshH;
        const double sz = availD / meshD;
        scale = qMin(qMin(sx, sy), sz) * s.scaleFactor;
    } else {
        scale = s.scaleFactor;
    }

    // Center: move mesh center to glass center
    const double meshCX = (minX + maxX) * 0.5;
    const double meshCY = (minY + maxY) * 0.5;
    const double meshCZ = (minZ + maxZ) * 0.5;

    if (s.autoCenter) {
        offset = QVector3D(
            static_cast<float>(s.glassSizeMm[0] * 0.5 - meshCX * scale),
            static_cast<float>(s.glassSizeMm[1] * 0.5 - meshCY * scale),
            static_cast<float>(s.surfaceOffsetMm + availD * 0.5 - meshCZ * scale)
        );
    } else {
        offset = QVector3D(0, 0, static_cast<float>(s.surfaceOffsetMm));
    }
}

/// Transform a point: scale then translate.
static QVector3D transformPoint(const QVector3D &p, const QVector3D &offset, double scale)
{
    return QVector3D(
        static_cast<float>(p.x() * scale + offset.x()),
        static_cast<float>(p.y() * scale + offset.y()),
        static_cast<float>(p.z() * scale + offset.z())
    );
}

/// Triangle area.
static double triangleArea(const QVector3D &a, const QVector3D &b, const QVector3D &c)
{
    return 0.5 * QVector3D::crossProduct(b - a, c - a).length();
}

// ─── Surface point cloud ────────────────────────────────────────────────────

PointCloudResult generateSurfacePointCloud(const TriangleMesh &mesh,
                                           const PointCloudSettings &settings)
{
    PointCloudResult result;

    if (!mesh.isValid()) {
        result.error = QStringLiteral("Invalid mesh: no valid triangles.");
        return result;
    }

    QVector3D offset;
    double scale = 1.0;
    computeFitTransform(mesh, settings, offset, scale);

    const double spacing = qMax(settings.pointSpacingMm, 0.01);
    const int triCount = mesh.triangleCount();
    result.cloud.originalMeshTriangles = triCount;

    // Sample each triangle proportional to its area
    for (int t = 0; t < triCount; ++t) {
        const QVector3D &v0 = mesh.vertices[mesh.indices[t * 3 + 0]];
        const QVector3D &v1 = mesh.vertices[mesh.indices[t * 3 + 1]];
        const QVector3D &v2 = mesh.vertices[mesh.indices[t * 3 + 2]];

        const double area = triangleArea(v0, v1, v2) * scale * scale;
        const int numSamples = qMax(1, static_cast<int>(area / (spacing * spacing)));

        // Uniform random sampling using barycentric coordinates
        std::mt19937 rng(static_cast<unsigned>(t * 31337));
        std::uniform_real_distribution<double> dist(0.0, 1.0);

        for (int s = 0; s < numSamples; ++s) {
            double r1 = dist(rng);
            double r2 = dist(rng);
            if (r1 + r2 > 1.0) {
                r1 = 1.0 - r1;
                r2 = 1.0 - r2;
            }
            const double r3 = 1.0 - r1 - r2;

            QVector3D p = v0 * static_cast<float>(r1)
                        + v1 * static_cast<float>(r2)
                        + v2 * static_cast<float>(r3);

            QVector3D tp = transformPoint(p, offset, scale);

            // Clamp to glass bounds
            tp.setX(qBound(0.0f, tp.x(), static_cast<float>(settings.glassSizeMm[0])));
            tp.setY(qBound(0.0f, tp.y(), static_cast<float>(settings.glassSizeMm[1])));
            tp.setZ(qBound(static_cast<float>(settings.surfaceOffsetMm), tp.z(),
                           static_cast<float>(settings.maxDepthMm)));

            result.cloud.points.append(tp);
        }
    }

    if (result.cloud.isEmpty()) {
        result.error = QStringLiteral("No points generated from mesh.");
    } else {
        result.cloud.updateBoundingBox();
    }

    return result;
}

// ─── Volumetric point cloud (ray-cast voxelization) ─────────────────────────

/// Möller–Trumbore ray–triangle intersection test (Z-axis ray).
static bool rayTriangleIntersectZ(const QVector3D &origin,
                                  const QVector3D &v0, const QVector3D &v1, const QVector3D &v2,
                                  double &tOut)
{
    const QVector3D dir(0, 0, 1);  // ray along +Z
    const QVector3D e1 = v1 - v0;
    const QVector3D e2 = v2 - v0;
    const QVector3D h = QVector3D::crossProduct(dir, e2);
    const double a = QVector3D::dotProduct(e1, h);

    if (qAbs(a) < 1e-10) return false;

    const double f = 1.0 / a;
    const QVector3D s = origin - v0;
    const double u = f * QVector3D::dotProduct(s, h);
    if (u < 0.0 || u > 1.0) return false;

    const QVector3D q = QVector3D::crossProduct(s, e1);
    const double v = f * QVector3D::dotProduct(dir, q);
    if (v < 0.0 || u + v > 1.0) return false;

    tOut = f * QVector3D::dotProduct(e2, q);
    return tOut > 1e-10;
}

PointCloudResult generateVolumetricPointCloud(const TriangleMesh &mesh,
                                              const PointCloudSettings &settings)
{
    PointCloudResult result;

    if (!mesh.isValid()) {
        result.error = QStringLiteral("Invalid mesh: no valid triangles.");
        return result;
    }

    QVector3D offset;
    double scale = 1.0;
    computeFitTransform(mesh, settings, offset, scale);

    const double spacing = qMax(settings.pointSpacingMm, 0.01);
    const int triCount = mesh.triangleCount();
    result.cloud.originalMeshTriangles = triCount;

    // Pre-transform all vertices
    QVector<QVector3D> xVerts(mesh.vertices.size());
    for (int i = 0; i < mesh.vertices.size(); ++i) {
        xVerts[i] = transformPoint(mesh.vertices[i], offset, scale);
    }

    // Compute grid bounds
    const double gx0 = settings.surfaceOffsetMm;
    const double gy0 = settings.surfaceOffsetMm;
    const double gz0 = settings.surfaceOffsetMm;
    const double gx1 = settings.glassSizeMm[0] - settings.surfaceOffsetMm;
    const double gy1 = settings.glassSizeMm[1] - settings.surfaceOffsetMm;
    const double gz1 = settings.maxDepthMm;

    const int nx = qMax(1, static_cast<int>((gx1 - gx0) / spacing));
    const int ny = qMax(1, static_cast<int>((gy1 - gy0) / spacing));

    // For each XY grid point, cast a ray along Z and find intersections
    for (int ix = 0; ix <= nx; ++ix) {
        const double x = gx0 + ix * spacing;
        for (int iy = 0; iy <= ny; ++iy) {
            const double y = gy0 + iy * spacing;

            // Cast ray from (x, y, 0) in +Z direction
            QVector3D origin(static_cast<float>(x), static_cast<float>(y), 0);

            // Collect all intersection t-values
            QVector<double> hits;
            for (int t = 0; t < triCount; ++t) {
                const QVector3D &v0 = xVerts[mesh.indices[t * 3 + 0]];
                const QVector3D &v1 = xVerts[mesh.indices[t * 3 + 1]];
                const QVector3D &v2 = xVerts[mesh.indices[t * 3 + 2]];

                double tVal;
                if (rayTriangleIntersectZ(origin, v0, v1, v2, tVal)) {
                    hits.append(tVal);
                }
            }

            if (hits.isEmpty()) continue;

            // Sort intersections
            std::sort(hits.begin(), hits.end());

            // Points between pairs of intersections are inside the mesh
            // (even-odd rule)
            for (int h = 0; h + 1 < hits.size(); h += 2) {
                const double zStart = qMax(hits[h], gz0);
                const double zEnd   = qMin(hits[h + 1], gz1);

                for (double z = zStart; z <= zEnd; z += spacing) {
                    result.cloud.points.append(QVector3D(
                        static_cast<float>(x),
                        static_cast<float>(y),
                        static_cast<float>(z)
                    ));
                }
            }

            // If surfaceOnly, add just the intersection points
            if (settings.surfaceOnly) {
                for (double ht : hits) {
                    if (ht >= gz0 && ht <= gz1) {
                        result.cloud.points.append(QVector3D(
                            static_cast<float>(x),
                            static_cast<float>(y),
                            static_cast<float>(ht)
                        ));
                    }
                }
            }
        }
    }

    if (result.cloud.isEmpty()) {
        result.error = QStringLiteral("No interior points found — mesh may not be watertight.");
    } else {
        result.cloud.updateBoundingBox();
    }

    return result;
}

// ─── Depth map point cloud ──────────────────────────────────────────────────

PointCloudResult generateDepthMapPointCloud(const QImage &depthMap,
                                            double widthMm, double heightMm,
                                            const PointCloudSettings &settings)
{
    PointCloudResult result;

    if (depthMap.isNull()) {
        result.error = QStringLiteral("Depth map image is null.");
        return result;
    }

    const int imgW = depthMap.width();
    const int imgH = depthMap.height();
    const double spacing = qMax(settings.pointSpacingMm, 0.01);

    // Center in glass
    const double offsetX = (settings.glassSizeMm[0] - widthMm) * 0.5;
    const double offsetY = (settings.glassSizeMm[1] - heightMm) * 0.5;

    const int stepsX = qMax(1, static_cast<int>(widthMm / spacing));
    const int stepsY = qMax(1, static_cast<int>(heightMm / spacing));

    const double depthRange = settings.maxDepthMm - settings.surfaceOffsetMm;

    for (int iy = 0; iy <= stepsY; ++iy) {
        const double yMm = iy * spacing;
        const int imgY = qBound(0, static_cast<int>(yMm / heightMm * imgH), imgH - 1);

        for (int ix = 0; ix <= stepsX; ++ix) {
            const double xMm = ix * spacing;
            const int imgX = qBound(0, static_cast<int>(xMm / widthMm * imgW), imgW - 1);

            // Sample grayscale: white = deep, black = no point
            const int gray = qGray(depthMap.pixel(imgX, imgY));
            if (gray < 10) continue; // Skip near-black pixels (no point)

            const double normalizedDepth = gray / 255.0;
            const double z = settings.surfaceOffsetMm + normalizedDepth * depthRange;

            result.cloud.points.append(QVector3D(
                static_cast<float>(offsetX + xMm),
                static_cast<float>(offsetY + yMm),
                static_cast<float>(z)
            ));
        }
    }

    if (result.cloud.isEmpty()) {
        result.warning = QStringLiteral("Depth map produced no points (image may be all black).");
    } else {
        result.cloud.updateBoundingBox();
    }

    return result;
}

// ─── Projection / slicing helpers ───────────────────────────────────────────

QVector<QPointF> projectToXY(const SslePointCloud &cloud)
{
    QVector<QPointF> pts;
    pts.reserve(cloud.points.size());
    for (const auto &p : cloud.points) {
        pts.append(QPointF(p.x(), p.y()));
    }
    return pts;
}

QVector<QPointF> sliceAtZ(const SslePointCloud &cloud, double zMm, double thicknessMm)
{
    QVector<QPointF> pts;
    const double halfT = thicknessMm * 0.5;
    for (const auto &p : cloud.points) {
        if (qAbs(p.z() - zMm) <= halfT) {
            pts.append(QPointF(p.x(), p.y()));
        }
    }
    return pts;
}

} // namespace laserapp
