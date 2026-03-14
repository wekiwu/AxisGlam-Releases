// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "mesh_import.h"

#include <QFile>
#include <QFileInfo>
#include <QByteArray>
#include <QTextStream>

#include <limits>
#include <cmath>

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

} // namespace laserapp
