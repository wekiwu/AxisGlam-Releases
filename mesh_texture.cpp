// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "mesh_texture.h"
#include <QFile>
#include <QFileInfo>
#include <QImageReader>
#include <QPainter>
#include <QTextStream>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <cmath>
#include <limits>
#include <unordered_map>

namespace laserapp {

// ─── projectTextures ─────────────────────────────────────────────────────────

TexturedMesh projectTextures(
    const TriangleMesh                 &mesh,
    const QVector<QString>             &imagePaths,
    const QVector<CameraTextureRecord> &cameras,
    int                                 atlasSize)
{
    TexturedMesh result;
    if (!mesh.isValid() || cameras.isEmpty() || imagePaths.size() != cameras.size())
        return result;

    const int N = cameras.size();
    const int T = mesh.triangleCount();

    // ── Step 1: Build per-vertex normals ──────────────────────────────────────
    QVector<QVector3D> vNormals(mesh.vertices.size(), QVector3D(0.0f, 0.0f, 0.0f));
    for (int t = 0; t < T; ++t) {
        const QVector3D &v0 = mesh.vertices[mesh.indices[t * 3 + 0]];
        const QVector3D &v1 = mesh.vertices[mesh.indices[t * 3 + 1]];
        const QVector3D &v2 = mesh.vertices[mesh.indices[t * 3 + 2]];
        const QVector3D n = QVector3D::crossProduct(v1 - v0, v2 - v0);
        vNormals[mesh.indices[t * 3 + 0]] += n;
        vNormals[mesh.indices[t * 3 + 1]] += n;
        vNormals[mesh.indices[t * 3 + 2]] += n;
    }
    for (auto &n : vNormals) n.normalize();

    // ── Step 2: Project a vertex into camera space ────────────────────────────
    // Returns (px, py, pz) where px,py are pixel coords and pz is depth.
    auto projectVert = [](const QVector3D &v, const CameraTextureRecord &cam,
                           float &px, float &py, float &pz) {
        const float vx = cam.R[0]*v.x() + cam.R[1]*v.y() + cam.R[2]*v.z() + cam.t[0];
        const float vy = cam.R[3]*v.x() + cam.R[4]*v.y() + cam.R[5]*v.z() + cam.t[1];
        pz = cam.R[6]*v.x() + cam.R[7]*v.y() + cam.R[8]*v.z() + cam.t[2];
        if (pz < 1e-6f) { px = py = 0.0f; return false; }
        px = cam.fx * vx / pz + cam.cx;
        py = cam.fy * vy / pz + cam.cy;
        return true;
    };

    // ── Step 3: Assign each triangle to its best visible camera ──────────────
    QVector<int> triCam(T, -1);
    for (int t = 0; t < T; ++t) {
        const QVector3D &v0 = mesh.vertices[mesh.indices[t * 3 + 0]];
        const QVector3D &v1 = mesh.vertices[mesh.indices[t * 3 + 1]];
        const QVector3D &v2 = mesh.vertices[mesh.indices[t * 3 + 2]];
        const QVector3D faceN = QVector3D::crossProduct(v1 - v0, v2 - v0).normalized();
        const QVector3D centroid = (v0 + v1 + v2) * (1.0f / 3.0f);

        float bestScore = 0.0f;
        for (int c = 0; c < N; ++c) {
            const CameraTextureRecord &cam = cameras[c];
            // Camera forward in world space = third row of R (world-to-cam rotation)
            const QVector3D camFwd(cam.R[6], cam.R[7], cam.R[8]);
            // Face must point toward the camera (negative forward direction)
            const float dot = QVector3D::dotProduct(faceN, -camFwd);
            if (dot <= 0.01f) continue;

            // Centroid depth check
            float cx0, cy0, cz0;
            if (!projectVert(centroid, cam, cx0, cy0, cz0)) continue;
            if (cx0 < 0.0f || cx0 >= float(cam.imageW) ||
                cy0 < 0.0f || cy0 >= float(cam.imageH)) continue;

            // All 3 vertices must project inside the image
            bool allIn = true;
            for (int vi = 0; vi < 3 && allIn; ++vi) {
                float px, py, pz;
                if (!projectVert(mesh.vertices[mesh.indices[t * 3 + vi]], cam, px, py, pz))
                    { allIn = false; break; }
                if (px < 0.0f || px >= float(cam.imageW) ||
                    py < 0.0f || py >= float(cam.imageH))
                    allIn = false;
            }
            if (!allIn) continue;

            // Score: front-facing dot × inverse depth (prefer near cameras)
            const float score = dot / (cz0 + 1e-6f);
            if (score > bestScore) { bestScore = score; triCam[t] = c; }
        }
    }

    // ── Step 4: Build atlas slot map (only cameras owning ≥1 triangle) ────────
    QVector<int> camSlot(N, -1);
    int usedCount = 0;
    for (int t = 0; t < T; ++t)
        if (triCam[t] >= 0 && camSlot[triCam[t]] < 0)
            camSlot[triCam[t]] = usedCount++;

    if (usedCount == 0) return result;

    const int cols  = std::max(1, int(std::ceil(std::sqrt(double(usedCount)))));
    const int rows  = (usedCount + cols - 1) / cols;
    const int tileW = std::max(1, atlasSize / cols);
    const int tileH = std::max(1, atlasSize / rows);

    // ── Step 5: Bake photo tiles into atlas ────────────────────────────────────
    QImage atlas(atlasSize, atlasSize, QImage::Format_RGB888);
    atlas.fill(Qt::black);
    {
        QPainter painter(&atlas);
        for (int c = 0; c < N; ++c) {
            if (camSlot[c] < 0) continue;
            QImageReader rdr(imagePaths[c]);
            rdr.setAutoTransform(true);
            QImage src = rdr.read();
            if (src.isNull()) continue;
            src = src.scaled(tileW, tileH, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
            const int slot = camSlot[c];
            painter.drawImage((slot % cols) * tileW, (slot / cols) * tileH, src);
        }
    }

    // ── Step 5.1: Tile seam softening ─────────────────────────────────────────
    // Blur a 5-pixel strip centred on each camera-tile boundary edge, producing
    // a smooth colour transition where adjacent camera tiles meet.  A two-pass
    // approach (horizontal blur at vertical seams, then vertical blur at
    // horizontal seams) avoids double-blurring corner regions.
    {
        atlas = atlas.convertToFormat(QImage::Format_RGB888);
        const int aW = atlas.width(), aH = atlas.height();
        constexpr int kSeamW = 4;   // half-width of blend zone (9-pixel kernel each side)

        // Horizontal-direction blur at each vertical tile boundary
        if (cols > 1) {
            QImage tmp = atlas.copy();
            for (int bi = 1; bi < cols; ++bi) {
                const int bx = bi * tileW;
                for (int y = 0; y < aH; ++y) {
                    const uchar *src = atlas.constScanLine(y);
                    uchar       *dst = tmp.scanLine(y);
                    const int x0 = std::max(0, bx - kSeamW), x1 = std::min(aW, bx + kSeamW + 1);
                    for (int x = x0; x < x1; ++x) {
                        int r = 0, g = 0, b = 0, cnt = 0;
                        for (int d = -kSeamW; d <= kSeamW; ++d) {
                            const int qx = x + d;
                            if (qx >= 0 && qx < aW) {
                                r += src[qx*3]; g += src[qx*3+1]; b += src[qx*3+2]; ++cnt;
                            }
                        }
                        if (cnt > 0) { dst[x*3] = uchar(r/cnt); dst[x*3+1] = uchar(g/cnt); dst[x*3+2] = uchar(b/cnt); }
                    }
                }
            }
            atlas = tmp;
        }

        // Vertical-direction blur at each horizontal tile boundary
        if (rows > 1) {
            QImage tmp = atlas.copy();
            for (int bi = 1; bi < rows; ++bi) {
                const int by = bi * tileH;
                for (int x = 0; x < aW; ++x) {
                    const int y0 = std::max(0, by - kSeamW), y1 = std::min(aH, by + kSeamW + 1);
                    for (int y = y0; y < y1; ++y) {
                        int r = 0, g = 0, b = 0, cnt = 0;
                        for (int d = -kSeamW; d <= kSeamW; ++d) {
                            const int qy = y + d;
                            if (qy >= 0 && qy < aH) {
                                const uchar *row = atlas.constScanLine(qy);
                                r += row[x*3]; g += row[x*3+1]; b += row[x*3+2]; ++cnt;
                            }
                        }
                        if (cnt > 0) {
                            uchar *dst = tmp.scanLine(y);
                            dst[x*3] = uchar(r/cnt); dst[x*3+1] = uchar(g/cnt); dst[x*3+2] = uchar(b/cnt);
                        }
                    }
                }
            }
            atlas = tmp;
        }
    }

    // ── Step 6: Compute per-face-vertex UVs ───────────────────────────────────
    QVector<QVector2D> uvs(T * 3, QVector2D(0.0f, 0.0f));
    const float invAtlas = 1.0f / float(atlasSize);
    for (int t = 0; t < T; ++t) {
        const int c = triCam[t];
        if (c < 0 || camSlot[c] < 0) continue;
        const CameraTextureRecord &cam = cameras[c];
        const int slot    = camSlot[c];
        const int tileOffX = (slot % cols) * tileW;
        const int tileOffY = (slot / cols) * tileH;

        for (int vi = 0; vi < 3; ++vi) {
            float px, py, pz;
            if (!projectVert(mesh.vertices[mesh.indices[t * 3 + vi]], cam, px, py, pz))
                continue;
            const float atlasX = float(tileOffX) + px * float(tileW) / float(cam.imageW);
            const float atlasY = float(tileOffY) + py * float(tileH) / float(cam.imageH);
            uvs[t * 3 + vi] = QVector2D(atlasX * invAtlas, atlasY * invAtlas);
        }
    }

    result.geometry        = mesh;
    result.uvPerFaceVertex = std::move(uvs);
    result.textureAtlas    = std::move(atlas);

    // ── Step 6.5: Bake tangent-space smooth-normal map ─────────────────────────
    // Rasterises each triangle into atlas pixel space, interpolating smooth
    // (Phong) vertex normals and encoding them in tangent space (TBN derived from
    // UV gradients + positions).  Pixels outside all triangles stay at the
    // flat-surface default (128, 128, 255) = (0,0,1) in tangent space.
    // Enables glTF 2.0 viewers to render decimated meshes without faceting.
    {
        QImage normalMap(atlasSize, atlasSize, QImage::Format_RGB888);
        normalMap.fill(QColor(128, 128, 255));

        for (int tt = 0; tt < T; ++tt) {
            const int i0 = mesh.indices[tt * 3 + 0];
            const int i1 = mesh.indices[tt * 3 + 1];
            const int i2 = mesh.indices[tt * 3 + 2];
            const QVector3D &p0 = mesh.vertices[i0];
            const QVector3D &p1 = mesh.vertices[i1];
            const QVector3D &p2 = mesh.vertices[i2];
            const QVector3D  n0 = vNormals[i0], n1 = vNormals[i1], n2 = vNormals[i2];
            const QVector2D &uv0 = result.uvPerFaceVertex[tt*3+0];
            const QVector2D &uv1 = result.uvPerFaceVertex[tt*3+1];
            const QVector2D &uv2 = result.uvPerFaceVertex[tt*3+2];

            // TBN basis from UV-position gradients (standard tangent derivation)
            const QVector2D duv1 = uv1 - uv0, duv2 = uv2 - uv0;
            const QVector3D dp1  = p1  - p0,  dp2  = p2  - p0;
            const float det = duv1.x() * duv2.y() - duv1.y() * duv2.x();
            const QVector3D faceN = QVector3D::crossProduct(dp1, dp2).normalized();
            QVector3D T3, B3;
            if (std::abs(det) > 1e-7f) {
                const float inv = 1.0f / det;
                T3 = (dp1 * duv2.y() - dp2 * duv1.y()) * inv;  T3.normalize();
                B3 = (dp2 * duv1.x() - dp1 * duv2.x()) * inv;  B3.normalize();
            } else {
                // Degenerate UV: use arbitrary perpendicular frame
                T3 = (std::abs(faceN.x()) < 0.9f) ? QVector3D(1,0,0) : QVector3D(0,1,0);
                B3 = QVector3D::crossProduct(faceN, T3).normalized();
                T3 = QVector3D::crossProduct(B3, faceN);
            }

            // Bounding box in atlas pixel coords
            const float ax0 = uv0.x() * atlasSize, ay0 = uv0.y() * atlasSize;
            const float ax1 = uv1.x() * atlasSize, ay1 = uv1.y() * atlasSize;
            const float ax2 = uv2.x() * atlasSize, ay2 = uv2.y() * atlasSize;
            const int xMin = std::max(0, int(std::floor(std::min({ax0, ax1, ax2}))));
            const int xMax = std::min(atlasSize-1, int(std::ceil(std::max({ax0, ax1, ax2}))));
            const int yMin = std::max(0, int(std::floor(std::min({ay0, ay1, ay2}))));
            const int yMax = std::min(atlasSize-1, int(std::ceil(std::max({ay0, ay1, ay2}))));

            const float triArea2 = (ax1-ax0)*(ay2-ay0) - (ax2-ax0)*(ay1-ay0);
            if (std::abs(triArea2) < 1e-6f) continue;
            const float invA = 1.0f / triArea2;

            for (int py = yMin; py <= yMax; ++py) {
                uchar *scan = normalMap.scanLine(py);
                for (int px = xMin; px <= xMax; ++px) {
                    const float cx = float(px) + 0.5f, cy = float(py) + 0.5f;
                    const float w0 = ((ax1-ax2)*(cy-ay2) + (ay2-ay1)*(cx-ax2)) * invA;
                    const float w1 = ((ax2-ax0)*(cy-ay0) + (ay0-ay2)*(cx-ax0)) * invA;
                    if (w0 < -0.01f || w1 < -0.01f || (1.0f-w0-w1) < -0.01f) continue;
                    const QVector3D nW = (n0*w0 + n1*w1 + n2*(1.0f-w0-w1)).normalized();
                    // Transform into tangent space and encode as RGB [0..255]
                    const float tx = QVector3D::dotProduct(T3,    nW);
                    const float ty = QVector3D::dotProduct(B3,    nW);
                    const float tz = QVector3D::dotProduct(faceN, nW);
                    scan[px*3+0] = uchar(std::clamp(int(128.5f + tx*127.0f), 0, 255));
                    scan[px*3+1] = uchar(std::clamp(int(128.5f + ty*127.0f), 0, 255));
                    scan[px*3+2] = uchar(std::clamp(int(128.5f + tz*127.0f), 0, 255));
                }
            }
        }
        result.normalMap = std::move(normalMap);
    }
    return result;
}

bool exportTexturedObj(const QString &basePath, const TexturedMesh &tm)
{
    if (!tm.geometry.isValid()) return false;
    const TriangleMesh &mesh = tm.geometry;

    // Save atlas
    const QString atlasFile = QFileInfo(basePath).fileName() + QStringLiteral("_atlas.png");
    const QString atlasPath = basePath + QStringLiteral("_atlas.png");
    if (!tm.textureAtlas.isNull() && !tm.textureAtlas.save(atlasPath, "PNG")) return false;

    // MTL file
    {
        QFile mtl(basePath + QStringLiteral(".mtl"));
        if (!mtl.open(QIODevice::WriteOnly | QIODevice::Text)) return false;
        QTextStream ts(&mtl);
        ts << "# AxisGlam material\nnewmtl mat0\nKa 1 1 1\nKd 1 1 1\nKs 0 0 0\n";
        if (!tm.textureAtlas.isNull())
            ts << "map_Kd " << atlasFile << "\n";
    }

    // OBJ file
    QFile obj(basePath + QStringLiteral(".obj"));
    if (!obj.open(QIODevice::WriteOnly | QIODevice::Text)) return false;
    QTextStream ts(&obj);
    ts << "# AxisGlam textured OBJ export\n"
       << "mtllib " << QFileInfo(basePath).fileName() << ".mtl\nusemtl mat0\n\n";

    for (const QVector3D &v : mesh.vertices)
        ts << "v " << v.x() << " " << v.y() << " " << v.z() << "\n";
    ts << "\n";

    const bool hasUV = tm.isValid();
    if (hasUV) {
        // OBJ V axis is flipped relative to image top-left convention
        for (const QVector2D &uv : tm.uvPerFaceVertex)
            ts << "vt " << uv.x() << " " << (1.0f - uv.y()) << "\n";
        ts << "\n";
        for (int t = 0; t < mesh.triangleCount(); ++t) {
            ts << "f "
               << (mesh.indices[t*3+0]+1) << "/" << (t*3+1) << " "
               << (mesh.indices[t*3+1]+1) << "/" << (t*3+2) << " "
               << (mesh.indices[t*3+2]+1) << "/" << (t*3+3) << "\n";
        }
    } else {
        for (int t = 0; t < mesh.triangleCount(); ++t) {
            ts << "f " << mesh.indices[t*3+0]+1 << " "
                       << mesh.indices[t*3+1]+1 << " "
                       << mesh.indices[t*3+2]+1 << "\n";
        }
    }
    return ts.status() == QTextStream::Ok;
}

// ─── exportTexturedPly ────────────────────────────────────────────────────────

bool exportTexturedPly(const QString &basePath, const TexturedMesh &tm)
{
    if (!tm.geometry.isValid()) return false;
    const TriangleMesh &mesh = tm.geometry;
    const bool hasUV = tm.isValid();

    // Save atlas alongside
    if (!tm.textureAtlas.isNull())
        tm.textureAtlas.save(basePath + QStringLiteral("_atlas.png"), "PNG");

    QFile f(basePath + QStringLiteral(".ply"));
    if (!f.open(QIODevice::WriteOnly)) return false;

    // Count vertices/faces — for textured PLY we duplicate vertices at UV seams
    // so every face-vertex has its own UV; simpler viewers handle this better.
    const int nV = hasUV ? mesh.triangleCount() * 3 : mesh.vertices.size();
    const int nF = mesh.triangleCount();

    // ASCII header
    QByteArray hdr;
    hdr += "ply\n";
    hdr += "format binary_little_endian 1.0\n";
    hdr += "comment AxisGlam photogrammetry export\n";
    if (!tm.textureAtlas.isNull())
        hdr += QStringLiteral("comment TextureFile %1_atlas.png\n")
                   .arg(QFileInfo(basePath).fileName()).toUtf8();
    hdr += QStringLiteral("element vertex %1\n").arg(nV).toUtf8();
    hdr += "property float x\nproperty float y\nproperty float z\n";
    if (hasUV)
        hdr += "property float s\nproperty float t\n";
    hdr += QStringLiteral("element face %1\n").arg(nF).toUtf8();
    hdr += "property list uchar int vertex_indices\n";
    if (hasUV)
        hdr += "property list uchar int texcoord\n";
    hdr += "end_header\n";
    f.write(hdr);

    // Binary vertex data
    if (hasUV) {
        // Duplicate vertices: each face-vertex is its own entry
        for (int t = 0; t < nF; ++t)
            for (int vi = 0; vi < 3; ++vi) {
                const QVector3D &v = mesh.vertices[mesh.indices[t*3+vi]];
                const QVector2D &uv = tm.uvPerFaceVertex[t*3+vi];
                float xyz[5] = {v.x(), v.y(), v.z(), uv.x(), 1.0f - uv.y()};
                f.write(reinterpret_cast<const char *>(xyz), 20);
            }
        // Faces: sequential vertex indices (0,1,2), (3,4,5), ...
        for (int t = 0; t < nF; ++t) {
            const quint8  cnt = 3;
            const qint32  i0 = t*3+0, i1 = t*3+1, i2 = t*3+2;
            f.write(reinterpret_cast<const char *>(&cnt), 1);
            f.write(reinterpret_cast<const char *>(&i0), 4);
            f.write(reinterpret_cast<const char *>(&i1), 4);
            f.write(reinterpret_cast<const char *>(&i2), 4);
        }
    } else {
        for (const QVector3D &v : mesh.vertices) {
            float xyz[3] = {v.x(), v.y(), v.z()};
            f.write(reinterpret_cast<const char *>(xyz), 12);
        }
        for (int t = 0; t < nF; ++t) {
            const quint8  cnt = 3;
            const qint32  i0 = mesh.indices[t*3+0],
                           i1 = mesh.indices[t*3+1],
                           i2 = mesh.indices[t*3+2];
            f.write(reinterpret_cast<const char *>(&cnt), 1);
            f.write(reinterpret_cast<const char *>(&i0), 4);
            f.write(reinterpret_cast<const char *>(&i1), 4);
            f.write(reinterpret_cast<const char *>(&i2), 4);
        }
    }
    return f.error() == QFile::NoError;
}

// ─── glTF 2.0 Export (indexed geometry + normal map) ─────────────────────────
bool exportGltf(const QString &basePath, const TexturedMesh &mesh)
{
    if (!mesh.isValid()) return false;

    const int T  = mesh.geometry.triangleCount();
    const int FV = T * 3;

    // ── UV-aware vertex deduplication ────────────────────────────────────────
    // Two face-corners sharing the same mesh vertex AND the same quantised UV
    // are merged into one indexed vertex.  Typically halves vertex count vs.
    // per-face-corner expansion while preserving UV seams exactly.
    struct VertKey {
        int     vi;
        quint32 qu, qv;
        bool operator==(const VertKey &o) const {
            return vi == o.vi && qu == o.qu && qv == o.qv;
        }
    };
    struct VKHash {
        size_t operator()(const VertKey &k) const noexcept {
            size_t h = size_t(k.vi);
            h ^= size_t(k.qu) + 0x9e3779b9u + (h << 6) + (h >> 2);
            h ^= size_t(k.qv) + 0x9e3779b9u + (h << 6) + (h >> 2);
            return h;
        }
    };
    std::unordered_map<VertKey, quint32, VKHash> vertMap;
    vertMap.reserve(FV);
    std::vector<QVector3D> posVec;  posVec.reserve(FV / 2);
    std::vector<QVector2D> uvVec;   uvVec.reserve(FV / 2);
    std::vector<quint32>   idxVec;  idxVec.reserve(FV);

    float mn[3] = {  std::numeric_limits<float>::max(),
                     std::numeric_limits<float>::max(),
                     std::numeric_limits<float>::max() };
    float mx[3] = { -std::numeric_limits<float>::max(),
                    -std::numeric_limits<float>::max(),
                    -std::numeric_limits<float>::max() };

    for (int t = 0; t < T; ++t) {
        for (int k = 0; k < 3; ++k) {
            const int fvi  = t * 3 + k;
            const int vi   = mesh.geometry.indices[fvi];
            const QVector2D &uv = mesh.uvPerFaceVertex[fvi];
            const quint32 qu = quint32(std::clamp(int(std::round(uv.x() * 65535.0f)), 0, 65535));
            const quint32 qv = quint32(std::clamp(int(std::round(uv.y() * 65535.0f)), 0, 65535));
            auto [it, inserted] = vertMap.emplace(VertKey{vi, qu, qv}, quint32(posVec.size()));
            if (inserted) {
                const QVector3D &v = mesh.geometry.vertices[vi];
                posVec.push_back(v);
                uvVec.push_back(uv);
                mn[0] = std::min(mn[0], v.x()); mx[0] = std::max(mx[0], v.x());
                mn[1] = std::min(mn[1], v.y()); mx[1] = std::max(mx[1], v.y());
                mn[2] = std::min(mn[2], v.z()); mx[2] = std::max(mx[2], v.z());
            }
            idxVec.push_back(it->second);
        }
    }
    const int NV = int(posVec.size());

    // ── Binary buffers: positions, UVs, indices ───────────────────────────────
    QByteArray posBuf(NV * 12, '\0');
    QByteArray uvBuf (NV *  8, '\0');
    QByteArray idxBuf(FV *  4, '\0');
    auto *posPtr = reinterpret_cast<float   *>(posBuf.data());
    auto *uvPtr  = reinterpret_cast<float   *>(uvBuf.data());
    auto *idxPtr = reinterpret_cast<quint32 *>(idxBuf.data());
    for (int i = 0; i < NV; ++i) {
        posPtr[i*3+0] = posVec[i].x(); posPtr[i*3+1] = posVec[i].y(); posPtr[i*3+2] = posVec[i].z();
        uvPtr [i*2+0] = uvVec[i].x();  uvPtr [i*2+1] = uvVec[i].y();
    }
    for (int i = 0; i < FV; ++i) idxPtr[i] = idxVec[i];

    const QString binPath    = basePath + QStringLiteral(".bin");
    const QString atlasPath  = basePath + QStringLiteral("_atlas.png");
    const QString normalPath = basePath + QStringLiteral("_normal.png");
    const bool    hasNormal  = !mesh.normalMap.isNull();

    QFile binFile(binPath);
    if (!binFile.open(QIODevice::WriteOnly)) return false;
    binFile.write(posBuf); binFile.write(uvBuf); binFile.write(idxBuf);
    binFile.close();
    if (!mesh.textureAtlas.save(atlasPath, "PNG")) return false;
    if (hasNormal && !mesh.normalMap.save(normalPath, "PNG")) return false;

    const int posByteLen = posBuf.size();
    const int uvByteLen  = uvBuf.size();
    const int idxByteLen = idxBuf.size();

    // ── Accessors ─────────────────────────────────────────────────────────────
    QJsonArray minArr, maxArr;
    for (int i = 0; i < 3; ++i) { minArr.append(double(mn[i])); maxArr.append(double(mx[i])); }
    QJsonObject accPos;
    accPos[QStringLiteral("bufferView")]    = 0;
    accPos[QStringLiteral("componentType")] = 5126;   // FLOAT
    accPos[QStringLiteral("count")]         = NV;
    accPos[QStringLiteral("type")]          = QStringLiteral("VEC3");
    accPos[QStringLiteral("min")]           = minArr;
    accPos[QStringLiteral("max")]           = maxArr;

    QJsonObject accUv;
    accUv[QStringLiteral("bufferView")]    = 1;
    accUv[QStringLiteral("componentType")] = 5126;
    accUv[QStringLiteral("count")]         = NV;
    accUv[QStringLiteral("type")]          = QStringLiteral("VEC2");

    QJsonObject accIdx;
    accIdx[QStringLiteral("bufferView")]    = 2;
    accIdx[QStringLiteral("componentType")] = 5125;  // UNSIGNED_INT
    accIdx[QStringLiteral("count")]         = FV;
    accIdx[QStringLiteral("type")]          = QStringLiteral("SCALAR");

    // ── BufferViews ───────────────────────────────────────────────────────────
    QJsonObject bvPos, bvUv, bvIdx;
    bvPos[QStringLiteral("buffer")]     = 0;
    bvPos[QStringLiteral("byteOffset")] = 0;
    bvPos[QStringLiteral("byteLength")] = posByteLen;
    bvPos[QStringLiteral("target")]     = 34962;   // ARRAY_BUFFER

    bvUv[QStringLiteral("buffer")]     = 0;
    bvUv[QStringLiteral("byteOffset")] = posByteLen;
    bvUv[QStringLiteral("byteLength")] = uvByteLen;
    bvUv[QStringLiteral("target")]     = 34962;

    bvIdx[QStringLiteral("buffer")]      = 0;
    bvIdx[QStringLiteral("byteOffset")] = posByteLen + uvByteLen;
    bvIdx[QStringLiteral("byteLength")] = idxByteLen;
    bvIdx[QStringLiteral("target")]     = 34963;   // ELEMENT_ARRAY_BUFFER

    // Buffer
    QJsonObject buf;
    buf[QStringLiteral("uri")]        = QFileInfo(binPath).fileName();
    buf[QStringLiteral("byteLength")] = posByteLen + uvByteLen + idxByteLen;

    // Sampler (predictable LINEAR filtering on all viewers)
    QJsonObject sampler;
    sampler[QStringLiteral("magFilter")] = 9729;   // LINEAR
    sampler[QStringLiteral("minFilter")] = 9987;   // LINEAR_MIPMAP_LINEAR
    sampler[QStringLiteral("wrapS")]     = 33648;  // MIRRORED_REPEAT
    sampler[QStringLiteral("wrapT")]     = 33648;

    // Texture + image arrays (base-color mandatory; normal map optional)
    QJsonObject bcTex;
    bcTex[QStringLiteral("source")]  = 0;
    bcTex[QStringLiteral("sampler")] = 0;
    QJsonObject imgBC; imgBC[QStringLiteral("uri")] = QFileInfo(atlasPath).fileName();

    QJsonArray textures, images;
    textures.append(bcTex);
    images.append(imgBC);
    if (hasNormal) {
        QJsonObject nrmTex;
        nrmTex[QStringLiteral("source")]  = 1;
        nrmTex[QStringLiteral("sampler")] = 0;
        QJsonObject imgNrm; imgNrm[QStringLiteral("uri")] = QFileInfo(normalPath).fileName();
        textures.append(nrmTex);
        images.append(imgNrm);
    }

    // Material: PBR base-color + optional normal map
    QJsonObject pbr;
    pbr[QStringLiteral("baseColorTexture")] = QJsonObject{{ QStringLiteral("index"), 0 }};
    pbr[QStringLiteral("metallicFactor")]   = 0.0;
    pbr[QStringLiteral("roughnessFactor")]  = 1.0;
    QJsonObject mat;
    mat[QStringLiteral("pbrMetallicRoughness")] = pbr;
    mat[QStringLiteral("doubleSided")] = true;
    if (hasNormal)
        mat[QStringLiteral("normalTexture")] = QJsonObject{{ QStringLiteral("index"), 1 }};

    // Mesh primitive (indexed TRIANGLES — indices accessor at slot 2)
    QJsonObject attrs;
    attrs[QStringLiteral("POSITION")]   = 0;
    attrs[QStringLiteral("TEXCOORD_0")] = 1;
    QJsonObject prim;
    prim[QStringLiteral("attributes")] = attrs;
    prim[QStringLiteral("indices")]    = 2;
    prim[QStringLiteral("material")]   = 0;
    prim[QStringLiteral("mode")]       = 4;   // TRIANGLES
    QJsonObject meshJ;
    meshJ[QStringLiteral("name")]       = QStringLiteral("mesh");
    meshJ[QStringLiteral("primitives")] = QJsonArray{prim};

    // Node + scene
    QJsonObject node; node[QStringLiteral("mesh")] = 0;
    QJsonObject scene; scene[QStringLiteral("nodes")] = QJsonArray{0};

    // Root glTF document
    QJsonObject root;
    root[QStringLiteral("asset")]       = QJsonObject{{ QStringLiteral("version"),   QStringLiteral("2.0") },
                                                       { QStringLiteral("generator"), QStringLiteral("AxisGlam") }};
    root[QStringLiteral("scene")]       = 0;
    root[QStringLiteral("scenes")]      = QJsonArray{scene};
    root[QStringLiteral("nodes")]       = QJsonArray{node};
    root[QStringLiteral("meshes")]      = QJsonArray{meshJ};
    root[QStringLiteral("materials")]   = QJsonArray{mat};
    root[QStringLiteral("textures")]    = textures;
    root[QStringLiteral("images")]      = images;
    root[QStringLiteral("samplers")]    = QJsonArray{sampler};
    root[QStringLiteral("accessors")]   = QJsonArray{accPos, accUv, accIdx};
    root[QStringLiteral("bufferViews")] = QJsonArray{bvPos, bvUv, bvIdx};
    root[QStringLiteral("buffers")]     = QJsonArray{buf};

    QFile gltfFile(basePath + QStringLiteral(".gltf"));
    if (!gltfFile.open(QIODevice::WriteOnly)) return false;
    gltfFile.write(QJsonDocument(root).toJson());
    return gltfFile.error() == QFile::NoError;
}

} // namespace laserapp
