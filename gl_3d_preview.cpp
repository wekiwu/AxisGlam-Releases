// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.


#include "pch.h"
#include "gl_3d_preview.h"

#include <QMouseEvent>
#include <QOpenGLContext>
#include <QSurfaceFormat>
#include <QVector4D>
#include <QWheelEvent>
#include <QtMath>

#include <algorithm>

namespace laserapp {

static inline QVector3D vmin3(const QVector3D &a, const QVector3D &b) {
	return QVector3D(std::min(a.x(), b.x()), std::min(a.y(), b.y()), std::min(a.z(), b.z()));
}
static inline QVector3D vmax3(const QVector3D &a, const QVector3D &b) {
	return QVector3D(std::max(a.x(), b.x()), std::max(a.y(), b.y()), std::max(a.z(), b.z()));
}

Gl3DPreviewWidget::Gl3DPreviewWidget(QWidget *parent) : QOpenGLWidget(parent) {
	// Favor broad compatibility.
	QSurfaceFormat fmt;
	fmt.setVersion(2, 1);
	fmt.setProfile(QSurfaceFormat::NoProfile);
	fmt.setDepthBufferSize(24);
	fmt.setStencilBufferSize(8);
	fmt.setSamples(4);
	setFormat(fmt);

	meshVbo_.setUsagePattern(QOpenGLBuffer::StaticDraw);
	meshNbo_.setUsagePattern(QOpenGLBuffer::StaticDraw);
	meshIbo_.setUsagePattern(QOpenGLBuffer::StaticDraw);
	lineVbo_.setUsagePattern(QOpenGLBuffer::StaticDraw);
	planeVbo_.setUsagePattern(QOpenGLBuffer::DynamicDraw);
}

Gl3DPreviewWidget::~Gl3DPreviewWidget() {
	makeCurrent();
	meshVbo_.destroy();
	meshNbo_.destroy();
	meshIbo_.destroy();
	lineVbo_.destroy();
	planeVbo_.destroy();
	meshProg_.removeAllShaders();
	flatProg_.removeAllShaders();
	doneCurrent();
}

void Gl3DPreviewWidget::setViewMode(ViewMode m) {
	if (viewMode_ == m) return;
	viewMode_ = m;
	update();
}

void Gl3DPreviewWidget::setShowMesh(bool on) {
	if (showMesh_ == on) return;
	showMesh_ = on;
	update();
}

void Gl3DPreviewWidget::setCurrentSliceIndex(int idx) {
	idx = std::max(0, idx);
	if (currentSliceIndex_ == idx) return;
	currentSliceIndex_ = idx;

	const int count = slicesMain_.slices.slices.size();
	if (count > 0) {
		const int clamped = std::clamp(currentSliceIndex_, 0, count - 1);
		currentSliceIndex_ = clamped;
		const auto &sr = slicesMain_.slices.slices[clamped];
		emit currentSliceInfoChanged(QString("Slice %1/%2  %3=%4mm")
			.arg(clamped + 1)
			.arg(count)
			.arg((slicesMain_.axis == SliceAxis::X) ? QChar('X') : (slicesMain_.axis == SliceAxis::Y) ? QChar('Y') : QChar('Z'))
			.arg(sr.planePosMm, 0, 'f', 2));
	}

	update();
}

void Gl3DPreviewWidget::setMeshMm(const TriangleMesh &meshMm) {
	meshMm_ = meshMm;
	// Build indices list as uint32 for GL.
	meshIndices_.clear();
	meshIndices_.reserve(meshMm_.indices.size());
	for (int idx : meshMm_.indices) {
		meshIndices_.push_back(static_cast<unsigned int>(std::max(0, idx)));
	}

	// Compute per-vertex normals.
	meshNormals_.clear();
	meshNormals_.resize(meshMm_.vertices.size());
	const int triCount = meshMm_.triangleCount();
	for (int ti = 0; ti < triCount; ++ti) {
		const int i0 = meshMm_.indices[ti * 3 + 0];
		const int i1 = meshMm_.indices[ti * 3 + 1];
		const int i2 = meshMm_.indices[ti * 3 + 2];
		if (i0 < 0 || i1 < 0 || i2 < 0) continue;
		if (i0 >= meshMm_.vertices.size() || i1 >= meshMm_.vertices.size() || i2 >= meshMm_.vertices.size()) continue;
		const QVector3D a = meshMm_.vertices[i0];
		const QVector3D b = meshMm_.vertices[i1];
		const QVector3D c = meshMm_.vertices[i2];
		const QVector3D n = QVector3D::crossProduct(b - a, c - a);
		meshNormals_[i0] += n;
		meshNormals_[i1] += n;
		meshNormals_[i2] += n;
	}
	for (auto &n : meshNormals_) {
		const float l = n.length();
		if (l > 1e-9f) n /= l;
	}

	updateSceneBounds();
	rebuildMeshBuffers();
	update();
}

void Gl3DPreviewWidget::setSlices(const SlicesResult &slices, SliceAxis axis) {
	hasRibs_ = false;
	slicesMain_.slices = slices;
	slicesMain_.axis = axis;
	currentSliceIndex_ = 0;
	rebuildLineBuffers();
	emit sliceCountChanged(slicesMain_.slices.slices.size());
	setCurrentSliceIndex(0);
	update();
}

void Gl3DPreviewWidget::setRibs(const SlicesResult &a, SliceAxis axisA, const SlicesResult &b, SliceAxis axisB) {
	hasRibs_ = true;
	ribsA_.slices = a;
	ribsA_.axis = axisA;
	ribsB_.slices = b;
	ribsB_.axis = axisB;
	// For highlighting, use set A as the primary slider.
	slicesMain_ = ribsA_;
	currentSliceIndex_ = 0;
	rebuildLineBuffers();
	emit sliceCountChanged(slicesMain_.slices.slices.size());
	setCurrentSliceIndex(0);
	update();
}

void Gl3DPreviewWidget::clearAll() {
	meshMm_ = {};
	meshNormals_.clear();
	meshIndices_.clear();
	slicesMain_.slices = {};
	ribsA_.slices = {};
	ribsB_.slices = {};
	hasRibs_ = false;
	lineVerts_.clear();
	sliceRanges_.clear();
	allRanges_.clear();
	updateSceneBounds();
	rebuildMeshBuffers();
	rebuildLineBuffers();
	emit sliceCountChanged(0);
	emit currentSliceInfoChanged(QString());
	update();
}

void Gl3DPreviewWidget::initializeGL() {
	initializeOpenGLFunctions();
	glEnable(GL_DEPTH_TEST);
	glEnable(GL_BLEND);
	glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

	meshVbo_.create();
	meshNbo_.create();
	meshIbo_.create();
	lineVbo_.create();
	planeVbo_.create();

	ensureShaders();
	rebuildMeshBuffers();
	rebuildLineBuffers();
}

void Gl3DPreviewWidget::resizeGL(int, int) {
	// nothing
}

void Gl3DPreviewWidget::paintGL() {
	ensureShaders();
	glClearColor(0.08f, 0.09f, 0.10f, 1.0f);
	glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

	QMatrix4x4 proj;
	const float aspect = (height() > 0) ? float(width()) / float(height()) : 1.0f;
	proj.perspective(45.0f, aspect, 0.1f, std::max(1000.0f, sceneRadius_ * 20.0f));

	QMatrix4x4 view;
	view.translate(0, 0, -distance_);
	view.rotate(pitchDeg_, 1, 0, 0);
	view.rotate(yawDeg_, 0, 1, 0);
	view.translate(-sceneCenter_);

	QMatrix4x4 model;
	QMatrix4x4 mvp = proj * view * model;

	if (showMesh_ && meshMm_.isValid()) {
		drawMesh(mvp, model);
	}

	if (!slicesMain_.slices.ok() || slicesMain_.slices.slices.isEmpty()) {
		return;
	}

	if (viewMode_ == ViewMode::Assembled) {
		// Draw all contours.
		if (!allRanges_.isEmpty()) {
			drawLines(mvp, QVector4D(0.35f, 0.90f, 0.80f, 0.85f), allRanges_[0].first, allRanges_[0].count, 1.25f);
		}
	} else {
		// Draw slice plane + highlight current slice.
		const int count = slicesMain_.slices.slices.size();
		const int idx = std::clamp(currentSliceIndex_, 0, count - 1);
		const double pos = slicesMain_.slices.slices[idx].planePosMm;
		drawPlane(mvp, slicesMain_.axis, pos);
		if (idx >= 0 && idx < sliceRanges_.size()) {
			const Range r = sliceRanges_[idx];
			drawLines(mvp, QVector4D(1.0f, 0.85f, 0.25f, 1.0f), r.first, r.count, 2.75f);
		}
	}
}

void Gl3DPreviewWidget::mousePressEvent(QMouseEvent *e) {
	lastMousePos_ = e->pos();
	e->accept();
}

void Gl3DPreviewWidget::mouseMoveEvent(QMouseEvent *e) {
	const QPoint delta = e->pos() - lastMousePos_;
	lastMousePos_ = e->pos();
	if (e->buttons() & Qt::LeftButton) {
		yawDeg_ += delta.x() * 0.5f;
		pitchDeg_ += delta.y() * 0.5f;
		pitchDeg_ = std::clamp(pitchDeg_, -89.0f, 89.0f);
		update();
	}
	e->accept();
}

void Gl3DPreviewWidget::wheelEvent(QWheelEvent *e) {
	const QPoint numDegrees = e->angleDelta() / 8;
	if (!numDegrees.isNull()) {
		const float step = float(numDegrees.y()) / 15.0f;
		const float factor = std::pow(0.9f, step);
		distance_ = std::clamp(distance_ * factor, 1.0f, std::max(5.0f, sceneRadius_ * 50.0f));
		update();
	}
	e->accept();
}

QVector3D Gl3DPreviewWidget::map2DTo3D(double uMm, double vMm, double planePosMm, SliceAxis axis) const {
	if (axis == SliceAxis::Z) {
		return QVector3D(float(uMm), float(vMm), float(planePosMm));
	}
	if (axis == SliceAxis::Y) {
		return QVector3D(float(uMm), float(planePosMm), float(vMm));
	}
	// axis == X
	return QVector3D(float(planePosMm), float(uMm), float(vMm));
}

void Gl3DPreviewWidget::updateSceneBounds() {
	if (!meshMm_.isValid() || meshMm_.vertices.isEmpty()) {
		sceneMin_ = QVector3D(-50, -50, -50);
		sceneMax_ = QVector3D(50, 50, 50);
		sceneCenter_ = QVector3D(0, 0, 0);
		sceneRadius_ = 100.0f;
		distance_ = 250.0f;
		return;
	}
	QVector3D mn = meshMm_.vertices.first();
	QVector3D mx = meshMm_.vertices.first();
	for (const auto &v : meshMm_.vertices) {
		mn = vmin3(mn, v);
		mx = vmax3(mx, v);
	}
	sceneMin_ = mn;
	sceneMax_ = mx;
	sceneCenter_ = (mn + mx) * 0.5f;
	sceneRadius_ = std::max(1.0f, (mx - mn).length() * 0.5f);
	distance_ = std::max(10.0f, sceneRadius_ * 2.2f);
}

void Gl3DPreviewWidget::rebuildMeshBuffers() {
	if (!context()) return;
	if (!meshVbo_.isCreated()) return;

	meshVbo_.bind();
	if (meshMm_.vertices.isEmpty()) {
		meshVbo_.allocate(nullptr, 0);
	} else {
		meshVbo_.allocate(meshMm_.vertices.constData(), int(meshMm_.vertices.size() * sizeof(QVector3D)));
	}
	meshVbo_.release();

	meshNbo_.bind();
	if (meshNormals_.isEmpty()) {
		meshNbo_.allocate(nullptr, 0);
	} else {
		meshNbo_.allocate(meshNormals_.constData(), int(meshNormals_.size() * sizeof(QVector3D)));
	}
	meshNbo_.release();

	meshIbo_.bind();
	if (meshIndices_.isEmpty()) {
		meshIbo_.allocate(nullptr, 0);
	} else {
		meshIbo_.allocate(meshIndices_.constData(), int(meshIndices_.size() * sizeof(unsigned int)));
	}
	meshIbo_.release();
}

void Gl3DPreviewWidget::rebuildLineBuffers() {
	lineVerts_.clear();
	sliceRanges_.clear();
	allRanges_.clear();

	auto appendSliceSet = [&](const SliceSet &set, bool recordPerSliceRanges) {
		for (int si = 0; si < set.slices.slices.size(); ++si) {
			const auto &sr = set.slices.slices[si];
			const int start = lineVerts_.size() / 3;
			for (const auto &path : sr.cutClosed) {
				const int n = int(path.size());
				if (n < 2) continue;
				for (int i = 0; i < n; ++i) {
					const auto &a = path[size_t(i)];
					const auto &b = path[size_t((i + 1) % n)];
					const double au = sliceClipperToMm(a.x);
					const double av = sliceClipperToMm(a.y);
					const double bu = sliceClipperToMm(b.x);
					const double bv = sliceClipperToMm(b.y);
					const QVector3D p0 = map2DTo3D(au, av, sr.planePosMm, set.axis);
					const QVector3D p1 = map2DTo3D(bu, bv, sr.planePosMm, set.axis);
					lineVerts_.push_back(p0.x()); lineVerts_.push_back(p0.y()); lineVerts_.push_back(p0.z());
					lineVerts_.push_back(p1.x()); lineVerts_.push_back(p1.y()); lineVerts_.push_back(p1.z());
				}
			}
			const int end = lineVerts_.size() / 3;
			if (recordPerSliceRanges) {
				sliceRanges_.push_back(Range{start, end - start});
			}
		}
	};

	const int allStart = 0;
	if (hasRibs_) {
		appendSliceSet(ribsA_, true);
		appendSliceSet(ribsB_, false);
	} else {
		appendSliceSet(slicesMain_, true);
	}
	const int allEnd = lineVerts_.size() / 3;
	if (allEnd > allStart) {
		allRanges_.push_back(Range{allStart, allEnd - allStart});
	}

	if (!context() || !lineVbo_.isCreated()) return;
	lineVbo_.bind();
	if (lineVerts_.isEmpty()) {
		lineVbo_.allocate(nullptr, 0);
	} else {
		lineVbo_.allocate(lineVerts_.constData(), int(lineVerts_.size() * sizeof(float)));
	}
	lineVbo_.release();
}

void Gl3DPreviewWidget::ensureShaders() {
	if (shadersReady_) return;
	if (!context()) return;

	const QSurfaceFormat fmt = context()->format();
	const bool useModern = (fmt.majorVersion() >= 3);

	meshProg_.removeAllShaders();
	flatProg_.removeAllShaders();

	QString meshVert;
	QString meshFrag;
	QString flatVert;
	QString flatFrag;
	if (useModern) {
		meshVert =
			"#version 330\n"
			"layout(location=0) in vec3 aPos;\n"
			"layout(location=1) in vec3 aNrm;\n"
			"uniform mat4 uMVP;\n"
			"uniform mat4 uModel;\n"
			"out vec3 vN;\n"
			"void main(){\n"
			"  vN = mat3(uModel) * aNrm;\n"
			"  gl_Position = uMVP * vec4(aPos,1.0);\n"
			"}\n";
		meshFrag =
			"#version 330\n"
			"in vec3 vN;\n"
			"uniform vec4 uColor;\n"
			"out vec4 fragColor;\n"
			"void main(){\n"
			"  vec3 n = normalize(vN);\n"
			"  vec3 L = normalize(vec3(0.3,0.8,0.5));\n"
			"  float d = max(0.15, dot(n,L));\n"
			"  fragColor = vec4(uColor.rgb * d, uColor.a);\n"
			"}\n";
		flatVert =
			"#version 330\n"
			"layout(location=0) in vec3 aPos;\n"
			"uniform mat4 uMVP;\n"
			"void main(){ gl_Position = uMVP * vec4(aPos,1.0); }\n";
		flatFrag =
			"#version 330\n"
			"uniform vec4 uColor;\n"
			"out vec4 fragColor;\n"
			"void main(){ fragColor = uColor; }\n";
	} else {
		meshVert =
			"#version 120\n"
			"attribute vec3 aPos;\n"
			"attribute vec3 aNrm;\n"
			"uniform mat4 uMVP;\n"
			"uniform mat4 uModel;\n"
			"varying vec3 vN;\n"
			"void main(){\n"
			"  vN = mat3(uModel) * aNrm;\n"
			"  gl_Position = uMVP * vec4(aPos,1.0);\n"
			"}\n";
		meshFrag =
			"#version 120\n"
			"varying vec3 vN;\n"
			"uniform vec4 uColor;\n"
			"void main(){\n"
			"  vec3 n = normalize(vN);\n"
			"  vec3 L = normalize(vec3(0.3,0.8,0.5));\n"
			"  float d = max(0.15, dot(n,L));\n"
			"  gl_FragColor = vec4(uColor.rgb * d, uColor.a);\n"
			"}\n";
		flatVert =
			"#version 120\n"
			"attribute vec3 aPos;\n"
			"uniform mat4 uMVP;\n"
			"void main(){ gl_Position = uMVP * vec4(aPos,1.0); }\n";
		flatFrag =
			"#version 120\n"
			"uniform vec4 uColor;\n"
			"void main(){ gl_FragColor = uColor; }\n";
	}

	meshProg_.addShaderFromSourceCode(QOpenGLShader::Vertex, meshVert);
	meshProg_.addShaderFromSourceCode(QOpenGLShader::Fragment, meshFrag);
	meshProg_.bindAttributeLocation("aPos", 0);
	meshProg_.bindAttributeLocation("aNrm", 1);
	meshProg_.link();

	flatProg_.addShaderFromSourceCode(QOpenGLShader::Vertex, flatVert);
	flatProg_.addShaderFromSourceCode(QOpenGLShader::Fragment, flatFrag);
	flatProg_.bindAttributeLocation("aPos", 0);
	flatProg_.link();

	shadersReady_ = meshProg_.isLinked() && flatProg_.isLinked();
}

void Gl3DPreviewWidget::drawMesh(const QMatrix4x4 &mvp, const QMatrix4x4 &model) {
	if (!shadersReady_) return;
	if (meshIndices_.isEmpty() || meshMm_.vertices.isEmpty()) return;

	meshProg_.bind();
	meshProg_.setUniformValue("uMVP", mvp);
	meshProg_.setUniformValue("uModel", model);
	meshProg_.setUniformValue("uColor", QVector4D(0.70f, 0.70f, 0.75f, 1.0f));

	meshVbo_.bind();
	meshProg_.enableAttributeArray(0);
	meshProg_.setAttributeBuffer(0, GL_FLOAT, 0, 3, int(sizeof(QVector3D)));

	meshNbo_.bind();
	meshProg_.enableAttributeArray(1);
	meshProg_.setAttributeBuffer(1, GL_FLOAT, 0, 3, int(sizeof(QVector3D)));

	meshIbo_.bind();
	glDrawElements(GL_TRIANGLES, meshIndices_.size(), GL_UNSIGNED_INT, nullptr);
	meshIbo_.release();

	meshNbo_.release();
	meshVbo_.release();
	meshProg_.disableAttributeArray(0);
	meshProg_.disableAttributeArray(1);
	meshProg_.release();
}

void Gl3DPreviewWidget::drawLines(const QMatrix4x4 &mvp, const QVector4D &rgba, int firstVertex, int vertexCount, float lineWidth) {
	if (!shadersReady_) return;
	if (vertexCount <= 0) return;

	flatProg_.bind();
	flatProg_.setUniformValue("uMVP", mvp);
	flatProg_.setUniformValue("uColor", rgba);

	lineVbo_.bind();
	flatProg_.enableAttributeArray(0);
	flatProg_.setAttributeBuffer(0, GL_FLOAT, 0, 3, 3 * int(sizeof(float)));

	glLineWidth(lineWidth);
	glDrawArrays(GL_LINES, firstVertex, vertexCount);
	glLineWidth(1.0f);

	flatProg_.disableAttributeArray(0);
	lineVbo_.release();
	flatProg_.release();
}

void Gl3DPreviewWidget::drawPlane(const QMatrix4x4 &mvp, SliceAxis axis, double planePosMm) {
	// Build a quad that spans the mesh bounds projected into that plane.
	const QVector3D mn = sceneMin_;
	const QVector3D mx = sceneMax_;
	QVector3D p00, p10, p11, p01;
	if (axis == SliceAxis::Z) {
		p00 = QVector3D(mn.x(), mn.y(), float(planePosMm));
		p10 = QVector3D(mx.x(), mn.y(), float(planePosMm));
		p11 = QVector3D(mx.x(), mx.y(), float(planePosMm));
		p01 = QVector3D(mn.x(), mx.y(), float(planePosMm));
	} else if (axis == SliceAxis::Y) {
		p00 = QVector3D(mn.x(), float(planePosMm), mn.z());
		p10 = QVector3D(mx.x(), float(planePosMm), mn.z());
		p11 = QVector3D(mx.x(), float(planePosMm), mx.z());
		p01 = QVector3D(mn.x(), float(planePosMm), mx.z());
	} else {
		p00 = QVector3D(float(planePosMm), mn.y(), mn.z());
		p10 = QVector3D(float(planePosMm), mx.y(), mn.z());
		p11 = QVector3D(float(planePosMm), mx.y(), mx.z());
		p01 = QVector3D(float(planePosMm), mn.y(), mx.z());
	}

	QVector<float> quad;
	quad.reserve(18);
	auto push = [&](const QVector3D &p) {
		quad.push_back(p.x());
		quad.push_back(p.y());
		quad.push_back(p.z());
	};
	// two triangles
	push(p00); push(p10); push(p11);
	push(p00); push(p11); push(p01);

	if (!planeVbo_.isCreated()) return;

	planeVbo_.bind();
	planeVbo_.allocate(quad.constData(), int(quad.size() * sizeof(float)));

	flatProg_.bind();
	flatProg_.setUniformValue("uMVP", mvp);
	flatProg_.setUniformValue("uColor", QVector4D(0.10f, 0.55f, 1.0f, 0.20f));

	flatProg_.enableAttributeArray(0);
	flatProg_.setAttributeBuffer(0, GL_FLOAT, 0, 3, 3 * int(sizeof(float)));
	glDrawArrays(GL_TRIANGLES, 0, 6);
	flatProg_.disableAttributeArray(0);

	flatProg_.release();
	planeVbo_.release();
}

} // namespace laserapp

