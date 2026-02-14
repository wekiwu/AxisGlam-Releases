#include "material_preview_3d.h"

#include <QMouseEvent>
#include <QWheelEvent>
#include <QPainter>
#include <QRandomGenerator>
#include <QtMath>

#include <algorithm>

namespace laserapp {

QString materialTypeName(MaterialType type) {
	switch (type) {
		case MaterialType::Wood: return QStringLiteral("Wood");
		case MaterialType::Plywood: return QStringLiteral("Plywood");
		case MaterialType::MDF: return QStringLiteral("MDF");
		case MaterialType::Acrylic: return QStringLiteral("Acrylic");
		case MaterialType::Leather: return QStringLiteral("Leather");
		case MaterialType::Cardboard: return QStringLiteral("Cardboard");
		case MaterialType::Paper: return QStringLiteral("Paper");
		case MaterialType::Custom: return QStringLiteral("Custom");
	}
	return QStringLiteral("Unknown");
}

#if !defined(__ANDROID__)

MaterialPreview3DWidget::MaterialPreview3DWidget(QWidget *parent)
	: QOpenGLWidget(parent) {
	QSurfaceFormat fmt;
	fmt.setVersion(3, 3);
	fmt.setProfile(QSurfaceFormat::CoreProfile);
	fmt.setDepthBufferSize(24);
	fmt.setStencilBufferSize(8);
	fmt.setSamples(4);
	setFormat(fmt);

	workpieceVbo_.setUsagePattern(QOpenGLBuffer::StaticDraw);
	workpieceIbo_.setUsagePattern(QOpenGLBuffer::StaticDraw);
	gridVbo_.setUsagePattern(QOpenGLBuffer::StaticDraw);
	cutLineVbo_.setUsagePattern(QOpenGLBuffer::DynamicDraw);
}

MaterialPreview3DWidget::~MaterialPreview3DWidget() {
	makeCurrent();
	workpieceVbo_.destroy();
	workpieceIbo_.destroy();
	gridVbo_.destroy();
	cutLineVbo_.destroy();
	materialTexture_.reset();
	designTexture_.reset();
	materialProg_.removeAllShaders();
	flatProg_.removeAllShaders();
	doneCurrent();
}

void MaterialPreview3DWidget::setWorkpieceSizeMm(double widthMm, double heightMm, double thicknessMm) {
	workpieceWidthMm_ = std::max(1.0, widthMm);
	workpieceHeightMm_ = std::max(1.0, heightMm);
	workpieceThicknessMm_ = std::max(0.1, thicknessMm);
	cameraTarget_ = QVector3D(float(workpieceWidthMm_ / 2), float(workpieceHeightMm_ / 2), 0);
	distance_ = float(std::max(workpieceWidthMm_, workpieceHeightMm_) * 1.5);
	if (context()) {
		makeCurrent();
		rebuildWorkpieceBuffers();
		rebuildGridBuffers();
		doneCurrent();
	}
	update();
}

void MaterialPreview3DWidget::setMaterialType(MaterialType type) {
	if (materialType_ == type) return;
	materialType_ = type;
	if (context()) {
		makeCurrent();
		loadBuiltinMaterialTexture(type);
		doneCurrent();
	}
	emit materialChanged();
	update();
}

void MaterialPreview3DWidget::setMaterialTexture(const QImage &texture) {
	if (texture.isNull()) return;
	materialType_ = MaterialType::Custom;
	if (context()) {
		makeCurrent();
		materialTexture_ = std::make_unique<QOpenGLTexture>(texture.mirrored());
		materialTexture_->setWrapMode(QOpenGLTexture::Repeat);
		materialTexture_->setMinMagFilters(QOpenGLTexture::LinearMipMapLinear, QOpenGLTexture::Linear);
		doneCurrent();
	}
	emit materialChanged();
	update();
}

void MaterialPreview3DWidget::setDesignImage(const QImage &design, const QRectF &designRectMm) {
	designRectMm_ = designRectMm;
	hasDesign_ = !design.isNull();
	if (context() && hasDesign_) {
		makeCurrent();
		// Convert to RGBA for proper alpha handling
		QImage rgba = design.convertToFormat(QImage::Format_RGBA8888);
		designTexture_ = std::make_unique<QOpenGLTexture>(rgba.mirrored());
		designTexture_->setWrapMode(QOpenGLTexture::ClampToEdge);
		designTexture_->setMinMagFilters(QOpenGLTexture::Linear, QOpenGLTexture::Linear);
		doneCurrent();
	}
	update();
}

void MaterialPreview3DWidget::setBurnIntensity(double intensity) {
	burnIntensity_ = std::clamp(intensity, 0.0, 1.0);
	update();
}

void MaterialPreview3DWidget::setShowGrid(bool show) {
	showGrid_ = show;
	update();
}

void MaterialPreview3DWidget::setShowCutLines(bool show) {
	showCutLines_ = show;
	update();
}

void MaterialPreview3DWidget::setCutPaths(const QVector<QVector<QPointF>> &paths) {
	cutPaths_ = paths;
	if (context()) {
		makeCurrent();
		rebuildCutLineBuffers();
		doneCurrent();
	}
	update();
}

void MaterialPreview3DWidget::resetCamera() {
	yawDeg_ = 30.0f;
	pitchDeg_ = -25.0f;
	cameraTarget_ = QVector3D(float(workpieceWidthMm_ / 2), float(workpieceHeightMm_ / 2), 0);
	distance_ = float(std::max(workpieceWidthMm_, workpieceHeightMm_) * 1.5);
	update();
}

void MaterialPreview3DWidget::clearAll() {
	hasDesign_ = false;
	cutPaths_.clear();
	cutLineVerts_.clear();
	cutLineVertexCount_ = 0;
	update();
}

void MaterialPreview3DWidget::initializeGL() {
	initializeOpenGLFunctions();
	glClearColor(0.15f, 0.15f, 0.18f, 1.0f);
	glEnable(GL_DEPTH_TEST);
	glEnable(GL_BLEND);
	glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

	workpieceVbo_.create();
	workpieceIbo_.create();
	gridVbo_.create();
	cutLineVbo_.create();

	ensureShaders();
	rebuildWorkpieceBuffers();
	rebuildGridBuffers();
	loadBuiltinMaterialTexture(materialType_);
}

void MaterialPreview3DWidget::resizeGL(int w, int h) {
	glViewport(0, 0, w, h);
}

void MaterialPreview3DWidget::paintGL() {
	glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

	if (!shadersReady_) return;

	const float aspect = float(width()) / float(std::max(1, height()));

	QMatrix4x4 projection;
	projection.perspective(45.0f, aspect, 1.0f, 10000.0f);

	// Camera orbiting around target
	const float yawRad = qDegreesToRadians(yawDeg_);
	const float pitchRad = qDegreesToRadians(pitchDeg_);
	const float camX = cameraTarget_.x() + distance_ * qCos(pitchRad) * qSin(yawRad);
	const float camY = cameraTarget_.y() + distance_ * qCos(pitchRad) * qCos(yawRad);
	const float camZ = cameraTarget_.z() + distance_ * qSin(-pitchRad);

	QMatrix4x4 view;
	view.lookAt(QVector3D(camX, camY, camZ), cameraTarget_, QVector3D(0, 0, 1));

	QMatrix4x4 model;
	QMatrix4x4 mvp = projection * view * model;

	// Draw grid first (under everything)
	if (showGrid_) {
		drawGrid(mvp);
	}

	// Draw workpiece with material and design
	drawWorkpiece(mvp, model);

	// Draw cut lines on top
	if (showCutLines_ && cutLineVertexCount_ > 0) {
		drawCutLines(mvp);
	}
}

void MaterialPreview3DWidget::mousePressEvent(QMouseEvent *e) {
	lastMousePos_ = e->pos();
	e->accept();
}

void MaterialPreview3DWidget::mouseMoveEvent(QMouseEvent *e) {
	const QPoint delta = e->pos() - lastMousePos_;
	lastMousePos_ = e->pos();

	if (e->buttons() & Qt::LeftButton) {
		yawDeg_ += delta.x() * 0.5f;
		pitchDeg_ = std::clamp(pitchDeg_ + delta.y() * 0.5f, -89.0f, 89.0f);
		update();
	} else if (e->buttons() & Qt::MiddleButton) {
		// Pan
		const float panScale = distance_ * 0.002f;
		const float yawRad = qDegreesToRadians(yawDeg_);
		cameraTarget_.setX(cameraTarget_.x() - delta.x() * panScale * qCos(yawRad));
		cameraTarget_.setY(cameraTarget_.y() + delta.x() * panScale * qSin(yawRad));
		cameraTarget_.setZ(cameraTarget_.z() + delta.y() * panScale);
		update();
	}
	e->accept();
}

void MaterialPreview3DWidget::wheelEvent(QWheelEvent *e) {
	const float delta = e->angleDelta().y() / 120.0f;
	distance_ = std::clamp(distance_ * qPow(0.9f, delta), 10.0f, 5000.0f);
	update();
	e->accept();
}

void MaterialPreview3DWidget::ensureShaders() {
	if (shadersReady_) return;

	// Material shader with dual textures (material + design overlay)
	const char *materialVert = R"(
		#version 330 core
		layout(location = 0) in vec3 aPos;
		layout(location = 1) in vec3 aNormal;
		layout(location = 2) in vec2 aTexCoord;
		
		uniform mat4 uMVP;
		uniform mat4 uModel;
		
		out vec3 vNormal;
		out vec2 vTexCoord;
		out vec3 vWorldPos;
		
		void main() {
			vNormal = mat3(uModel) * aNormal;
			vTexCoord = aTexCoord;
			vWorldPos = vec3(uModel * vec4(aPos, 1.0));
			gl_Position = uMVP * vec4(aPos, 1.0);
		}
	)";

	const char *materialFrag = R"(
		#version 330 core
		in vec3 vNormal;
		in vec2 vTexCoord;
		in vec3 vWorldPos;
		
		uniform sampler2D uMaterialTex;
		uniform sampler2D uDesignTex;
		uniform bool uHasDesign;
		uniform vec4 uDesignRect; // x, y, width, height in mm
		uniform vec2 uWorkpieceSize; // width, height in mm
		uniform float uBurnIntensity;
		uniform float uMaterialTexScale;
		
		out vec4 fragColor;
		
		void main() {
			vec3 n = normalize(vNormal);
			vec3 lightDir = normalize(vec3(0.3, 0.5, 0.8));
			float diff = max(0.3, dot(n, lightDir));
			
			// Sample material texture (tiled)
			vec2 materialUV = vTexCoord * uMaterialTexScale;
			vec4 materialColor = texture(uMaterialTex, materialUV);
			
			// Apply design overlay if present
			vec4 finalColor = materialColor;
			
			if (uHasDesign) {
				// Calculate design UV based on position
				vec2 designUV;
				designUV.x = (vWorldPos.x - uDesignRect.x) / uDesignRect.z;
				designUV.y = (vWorldPos.y - uDesignRect.y) / uDesignRect.w;
				
				if (designUV.x >= 0.0 && designUV.x <= 1.0 && designUV.y >= 0.0 && designUV.y <= 1.0) {
					vec4 designColor = texture(uDesignTex, designUV);
					
					// Simulate burn effect - darken material based on design and burn intensity
					float burnAmount = designColor.a * uBurnIntensity;
					vec3 burnedColor = mix(materialColor.rgb, vec3(0.15, 0.08, 0.02), burnAmount);
					
					// For lighter designs (like images), blend more subtly
					float designLuma = dot(designColor.rgb, vec3(0.299, 0.587, 0.114));
					float burnFactor = (1.0 - designLuma) * designColor.a * uBurnIntensity;
					
					finalColor.rgb = mix(materialColor.rgb, burnedColor, burnFactor);
				}
			}
			
			// Apply lighting
			fragColor = vec4(finalColor.rgb * diff, 1.0);
		}
	)";

	// Simple flat color shader for grid/lines
	const char *flatVert = R"(
		#version 330 core
		layout(location = 0) in vec3 aPos;
		uniform mat4 uMVP;
		void main() {
			gl_Position = uMVP * vec4(aPos, 1.0);
		}
	)";

	const char *flatFrag = R"(
		#version 330 core
		uniform vec4 uColor;
		out vec4 fragColor;
		void main() {
			fragColor = uColor;
		}
	)";

	materialProg_.addShaderFromSourceCode(QOpenGLShader::Vertex, materialVert);
	materialProg_.addShaderFromSourceCode(QOpenGLShader::Fragment, materialFrag);
	materialProg_.link();

	flatProg_.addShaderFromSourceCode(QOpenGLShader::Vertex, flatVert);
	flatProg_.addShaderFromSourceCode(QOpenGLShader::Fragment, flatFrag);
	flatProg_.link();

	shadersReady_ = materialProg_.isLinked() && flatProg_.isLinked();
}

void MaterialPreview3DWidget::rebuildWorkpieceBuffers() {
	if (!workpieceVbo_.isCreated()) return;

	const float w = float(workpieceWidthMm_);
	const float h = float(workpieceHeightMm_);
	const float t = float(workpieceThicknessMm_);

	// Vertices: position (3) + normal (3) + texcoord (2) = 8 floats per vertex
	// Box with 6 faces, 4 vertices each = 24 vertices
	QVector<float> verts;
	verts.reserve(24 * 8);

	auto addFace = [&](const QVector3D &p0, const QVector3D &p1, const QVector3D &p2, const QVector3D &p3,
					   const QVector3D &normal, float u0, float v0, float u1, float v1) {
		// Vertex 0
		verts << p0.x() << p0.y() << p0.z() << normal.x() << normal.y() << normal.z() << u0 << v0;
		// Vertex 1
		verts << p1.x() << p1.y() << p1.z() << normal.x() << normal.y() << normal.z() << u1 << v0;
		// Vertex 2
		verts << p2.x() << p2.y() << p2.z() << normal.x() << normal.y() << normal.z() << u1 << v1;
		// Vertex 3
		verts << p3.x() << p3.y() << p3.z() << normal.x() << normal.y() << normal.z() << u0 << v1;
	};

	// Top face (Z = 0, laser works on this surface)
	addFace(QVector3D(0, 0, 0), QVector3D(w, 0, 0), QVector3D(w, h, 0), QVector3D(0, h, 0),
			QVector3D(0, 0, 1), 0, 0, 1, 1);
	// Bottom face (Z = -t)
	addFace(QVector3D(0, h, -t), QVector3D(w, h, -t), QVector3D(w, 0, -t), QVector3D(0, 0, -t),
			QVector3D(0, 0, -1), 0, 0, 1, 1);
	// Front face (Y = 0)
	addFace(QVector3D(0, 0, -t), QVector3D(w, 0, -t), QVector3D(w, 0, 0), QVector3D(0, 0, 0),
			QVector3D(0, -1, 0), 0, 0, 1, 1);
	// Back face (Y = h)
	addFace(QVector3D(w, h, -t), QVector3D(0, h, -t), QVector3D(0, h, 0), QVector3D(w, h, 0),
			QVector3D(0, 1, 0), 0, 0, 1, 1);
	// Left face (X = 0)
	addFace(QVector3D(0, h, -t), QVector3D(0, 0, -t), QVector3D(0, 0, 0), QVector3D(0, h, 0),
			QVector3D(-1, 0, 0), 0, 0, 1, 1);
	// Right face (X = w)
	addFace(QVector3D(w, 0, -t), QVector3D(w, h, -t), QVector3D(w, h, 0), QVector3D(w, 0, 0),
			QVector3D(1, 0, 0), 0, 0, 1, 1);

	workpieceVbo_.bind();
	workpieceVbo_.allocate(verts.constData(), int(verts.size() * sizeof(float)));
	workpieceVbo_.release();

	// Indices: 6 faces * 2 triangles * 3 indices = 36
	QVector<unsigned short> indices;
	for (int face = 0; face < 6; ++face) {
		const unsigned short base = face * 4;
		indices << base << base + 1 << base + 2;
		indices << base << base + 2 << base + 3;
	}

	workpieceIbo_.bind();
	workpieceIbo_.allocate(indices.constData(), int(indices.size() * sizeof(unsigned short)));
	workpieceIbo_.release();
}

void MaterialPreview3DWidget::rebuildGridBuffers() {
	if (!gridVbo_.isCreated()) return;

	const float w = float(workpieceWidthMm_);
	const float h = float(workpieceHeightMm_);
	const float gridStep = 10.0f; // 10mm grid
	const float z = 0.01f; // Slightly above surface

	QVector<float> verts;

	// Vertical lines
	for (float x = 0; x <= w; x += gridStep) {
		verts << x << 0 << z;
		verts << x << h << z;
	}
	// Horizontal lines
	for (float y = 0; y <= h; y += gridStep) {
		verts << 0 << y << z;
		verts << w << y << z;
	}

	gridVertexCount_ = verts.size() / 3;

	gridVbo_.bind();
	gridVbo_.allocate(verts.constData(), int(verts.size() * sizeof(float)));
	gridVbo_.release();
}

void MaterialPreview3DWidget::rebuildCutLineBuffers() {
	if (!cutLineVbo_.isCreated()) return;

	cutLineVerts_.clear();
	const float z = 0.05f; // Above surface

	for (const auto &path : cutPaths_) {
		if (path.size() < 2) continue;
		for (int i = 0; i < path.size() - 1; ++i) {
			cutLineVerts_ << float(path[i].x()) << float(path[i].y()) << z;
			cutLineVerts_ << float(path[i + 1].x()) << float(path[i + 1].y()) << z;
		}
	}

	cutLineVertexCount_ = cutLineVerts_.size() / 3;

	cutLineVbo_.bind();
	if (cutLineVerts_.isEmpty()) {
		cutLineVbo_.allocate(nullptr, 0);
	} else {
		cutLineVbo_.allocate(cutLineVerts_.constData(), int(cutLineVerts_.size() * sizeof(float)));
	}
	cutLineVbo_.release();
}

void MaterialPreview3DWidget::loadBuiltinMaterialTexture(MaterialType type) {
	QImage tex = generateMaterialTexture(type);
	if (tex.isNull()) return;

	materialTexture_ = std::make_unique<QOpenGLTexture>(tex);
	materialTexture_->setWrapMode(QOpenGLTexture::Repeat);
	materialTexture_->setMinMagFilters(QOpenGLTexture::LinearMipMapLinear, QOpenGLTexture::Linear);
}

#endif // !defined(__ANDROID__) — pause guard for free function

QImage generateMaterialTexture(MaterialType type, int size) {
	// Generate procedural material textures
	const int clampedSize = std::max(32, size);
	QImage img(clampedSize, clampedSize, QImage::Format_RGB32);

	QColor baseColor;
	bool hasGrain = false;
	bool hasNoise = false;

	switch (type) {
		case MaterialType::Wood:
			baseColor = QColor(180, 130, 80);
			hasGrain = true;
			break;
		case MaterialType::Plywood:
			baseColor = QColor(200, 160, 100);
			hasGrain = true;
			hasNoise = true;
			break;
		case MaterialType::MDF:
			baseColor = QColor(160, 130, 90);
			hasNoise = true;
			break;
		case MaterialType::Acrylic:
			baseColor = QColor(240, 240, 245);
			break;
		case MaterialType::Leather:
			baseColor = QColor(120, 70, 40);
			hasNoise = true;
			break;
		case MaterialType::Cardboard:
			baseColor = QColor(180, 150, 100);
			hasNoise = true;
			break;
		case MaterialType::Paper:
			baseColor = QColor(250, 248, 240);
			hasNoise = true;
			break;
		default:
			baseColor = QColor(200, 200, 200);
			break;
	}

	auto *gen = QRandomGenerator::global();

	for (int y = 0; y < clampedSize; ++y) {
		QRgb *line = reinterpret_cast<QRgb *>(img.scanLine(y));
		for (int x = 0; x < clampedSize; ++x) {
			int r = baseColor.red();
			int g = baseColor.green();
			int b = baseColor.blue();

			// Add wood grain effect
			if (hasGrain) {
				double grainVal = qSin(double(x) * 0.1 + qSin(double(y) * 0.05) * 3.0) * 0.5 + 0.5;
				int grainOffset = int(grainVal * 30.0 - 15.0);
				r = std::clamp(r + grainOffset, 0, 255);
				g = std::clamp(g + grainOffset, 0, 255);
				b = std::clamp(b + int(grainOffset * 0.5), 0, 255);
			}

			// Add noise
			if (hasNoise) {
				int noise = gen->bounded(-10, 11);
				r = std::clamp(r + noise, 0, 255);
				g = std::clamp(g + noise, 0, 255);
				b = std::clamp(b + noise, 0, 255);
			}

			line[x] = qRgb(r, g, b);
		}
	}

	return img;
}

#if !defined(__ANDROID__) // resume OpenGL class methods

QImage MaterialPreview3DWidget::generateMaterialTexture(MaterialType type) {
	return laserapp::generateMaterialTexture(type, 512);
}

void MaterialPreview3DWidget::drawWorkpiece(const QMatrix4x4 &mvp, const QMatrix4x4 &model) {
	if (!shadersReady_ || !materialTexture_) return;

	materialProg_.bind();
	materialProg_.setUniformValue("uMVP", mvp);
	materialProg_.setUniformValue("uModel", model);
	materialProg_.setUniformValue("uBurnIntensity", float(burnIntensity_));
	materialProg_.setUniformValue("uMaterialTexScale", float(std::max(workpieceWidthMm_, workpieceHeightMm_) / 100.0));
	materialProg_.setUniformValue("uWorkpieceSize", QVector2D(float(workpieceWidthMm_), float(workpieceHeightMm_)));

	// Bind material texture to unit 0
	glActiveTexture(GL_TEXTURE0);
	materialTexture_->bind();
	materialProg_.setUniformValue("uMaterialTex", 0);

	// Bind design texture to unit 1 if available
	if (hasDesign_ && designTexture_) {
		glActiveTexture(GL_TEXTURE1);
		designTexture_->bind();
		materialProg_.setUniformValue("uDesignTex", 1);
		materialProg_.setUniformValue("uHasDesign", true);
		materialProg_.setUniformValue("uDesignRect", QVector4D(
			float(designRectMm_.x()), float(designRectMm_.y()),
			float(designRectMm_.width()), float(designRectMm_.height())));
	} else {
		materialProg_.setUniformValue("uHasDesign", false);
	}

	workpieceVbo_.bind();
	const int stride = 8 * sizeof(float);
	materialProg_.enableAttributeArray(0);
	materialProg_.setAttributeBuffer(0, GL_FLOAT, 0, 3, stride);
	materialProg_.enableAttributeArray(1);
	materialProg_.setAttributeBuffer(1, GL_FLOAT, 3 * sizeof(float), 3, stride);
	materialProg_.enableAttributeArray(2);
	materialProg_.setAttributeBuffer(2, GL_FLOAT, 6 * sizeof(float), 2, stride);

	workpieceIbo_.bind();
	glDrawElements(GL_TRIANGLES, 36, GL_UNSIGNED_SHORT, nullptr);
	workpieceIbo_.release();

	workpieceVbo_.release();
	materialProg_.disableAttributeArray(0);
	materialProg_.disableAttributeArray(1);
	materialProg_.disableAttributeArray(2);

	if (hasDesign_ && designTexture_) {
		glActiveTexture(GL_TEXTURE1);
		designTexture_->release();
	}
	glActiveTexture(GL_TEXTURE0);
	materialTexture_->release();

	materialProg_.release();
}

void MaterialPreview3DWidget::drawGrid(const QMatrix4x4 &mvp) {
	if (!shadersReady_ || gridVertexCount_ == 0) return;

	flatProg_.bind();
	flatProg_.setUniformValue("uMVP", mvp);
	flatProg_.setUniformValue("uColor", QVector4D(0.3f, 0.3f, 0.3f, 0.5f));

	gridVbo_.bind();
	flatProg_.enableAttributeArray(0);
	flatProg_.setAttributeBuffer(0, GL_FLOAT, 0, 3, 3 * sizeof(float));

	glDrawArrays(GL_LINES, 0, gridVertexCount_);

	gridVbo_.release();
	flatProg_.disableAttributeArray(0);
	flatProg_.release();
}

void MaterialPreview3DWidget::drawCutLines(const QMatrix4x4 &mvp) {
	if (!shadersReady_ || cutLineVertexCount_ == 0) return;

	flatProg_.bind();
	flatProg_.setUniformValue("uMVP", mvp);
	flatProg_.setUniformValue("uColor", QVector4D(1.0f, 0.2f, 0.1f, 1.0f));

	glLineWidth(2.0f);

	cutLineVbo_.bind();
	flatProg_.enableAttributeArray(0);
	flatProg_.setAttributeBuffer(0, GL_FLOAT, 0, 3, 3 * sizeof(float));

	glDrawArrays(GL_LINES, 0, cutLineVertexCount_);

	cutLineVbo_.release();
	flatProg_.disableAttributeArray(0);
	flatProg_.release();
}

#endif // !defined(__ANDROID__)

} // namespace laserapp
