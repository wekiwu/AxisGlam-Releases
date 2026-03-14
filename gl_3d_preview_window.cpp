// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "gl_3d_preview_window.h"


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

Gl3DPreviewWindow::Gl3DPreviewWindow(QWindow *parent) : QOpenGLWindow(NoPartialUpdate, parent) {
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
	gridVbo_.setUsagePattern(QOpenGLBuffer::StaticDraw);
	rasterVbo_.setUsagePattern(QOpenGLBuffer::StaticDraw);
}

Gl3DPreviewWindow::~Gl3DPreviewWindow() {
	makeCurrent();
	meshVbo_.destroy();
	meshNbo_.destroy();
	meshIbo_.destroy();
	lineVbo_.destroy();
	planeVbo_.destroy();
	gridVbo_.destroy();
	rasterVbo_.destroy();
	meshProg_.removeAllShaders();
	flatProg_.removeAllShaders();
	texProg_.removeAllShaders();
	rasterTextures_.clear();
	doneCurrent();
}

void Gl3DPreviewWindow::setViewMode(ViewMode m) {
	if (viewMode_ == m) return;
	viewMode_ = m;
	update();
}

void Gl3DPreviewWindow::setShowMesh(bool on) {
	if (showMesh_ == on) return;
	showMesh_ = on;
	update();
}

void Gl3DPreviewWindow::setShowGrid(bool on) {
	if (showGrid_ == on) return;
	showGrid_ = on;
	if (showGrid_) {
		rebuildGridBuffers();
	}
	update();
}

void Gl3DPreviewWindow::setCurrentSliceIndex(int idx) {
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

void Gl3DPreviewWindow::setSlabThicknessMm(double tMm) {
	tMm = std::max(0.0, tMm);
	if (qFuzzyCompare(slabThicknessMm_ + 1.0, tMm + 1.0)) return;
	slabThicknessMm_ = tMm;
	update();
}

void Gl3DPreviewWindow::setMeshMm(const TriangleMesh &meshMm) {
	meshMm_ = meshMm;
	meshIndices_.clear();
	meshIndices_.reserve(meshMm_.indices.size());
	for (int idx : meshMm_.indices) {
		meshIndices_.push_back(static_cast<unsigned int>(std::max(0, idx)));
	}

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
	if (showGrid_) rebuildGridBuffers();
	update();
}

void Gl3DPreviewWindow::setRasterQuads(const QVector<RasterQuad> &quads) {
	rasterQuads_ = quads;
	rasterVerts_.clear();
	rasterRanges_.clear();
	rasterBoundsValid_ = false;

	if (!rasterQuads_.isEmpty()) {
		rasterBoundsValid_ = true;
		rasterMin_ = rasterQuads_[0].p00;
		rasterMax_ = rasterQuads_[0].p00;
		for (const auto &q : rasterQuads_) {
			rasterMin_ = vmin3(rasterMin_, q.p00);
			rasterMin_ = vmin3(rasterMin_, q.p10);
			rasterMin_ = vmin3(rasterMin_, q.p11);
			rasterMin_ = vmin3(rasterMin_, q.p01);
			rasterMax_ = vmax3(rasterMax_, q.p00);
			rasterMax_ = vmax3(rasterMax_, q.p10);
			rasterMax_ = vmax3(rasterMax_, q.p11);
			rasterMax_ = vmax3(rasterMax_, q.p01);
		}
	}

	// Build interleaved vertex buffer.
	auto push = [&](const QVector3D &p, float u, float v) {
		rasterVerts_.push_back(p.x());
		rasterVerts_.push_back(p.y());
		rasterVerts_.push_back(p.z());
		rasterVerts_.push_back(u);
		rasterVerts_.push_back(v);
	};

	for (int i = 0; i < rasterQuads_.size(); ++i) {
		const RasterQuad &q = rasterQuads_[i];
		const int firstVertex = rasterVerts_.size() / 5;
		QRectF cr = q.cropRect01.normalized();
		cr.setX(std::clamp(cr.x(), 0.0, 1.0));
		cr.setY(std::clamp(cr.y(), 0.0, 1.0));
		cr.setWidth(std::clamp(cr.width(), 0.0, 1.0 - cr.x()));
		cr.setHeight(std::clamp(cr.height(), 0.0, 1.0 - cr.y()));
		if (cr.width() <= 1e-9 || cr.height() <= 1e-9) {
			cr = QRectF(0.0, 0.0, 1.0, 1.0);
		}
		const float u0 = float(cr.x());
		const float u1 = float(cr.x() + cr.width());
		// Use v=1 at the top edge so images aren't upside-down.
		const float vTop = float(1.0 - cr.y());
		const float vBot = float(1.0 - (cr.y() + cr.height()));
		// p00: top-left, p10: top-right, p11: bottom-right, p01: bottom-left
		push(q.p00, u0, vTop);
		push(q.p10, u1, vTop);
		push(q.p11, u1, vBot);
		push(q.p00, u0, vTop);
		push(q.p11, u1, vBot);
		push(q.p01, u0, vBot);
		const int endVertex = rasterVerts_.size() / 5;
		rasterRanges_.push_back(RasterRange{firstVertex, endVertex - firstVertex, i});
	}

	updateSceneBounds();
	if (showGrid_) rebuildGridBuffers();
	rebuildRasterBuffers();
	rebuildRasterTextures();
	update();
}

void Gl3DPreviewWindow::setSlices(const SlicesResult &slices, SliceAxis axis) {
	hasRibs_ = false;
	slicesMain_.slices = slices;
	slicesMain_.axis = axis;
	currentSliceIndex_ = 0;
	rebuildLineBuffers();
	updateSceneBounds();
	if (showGrid_) rebuildGridBuffers();
	emit sliceCountChanged(slicesMain_.slices.slices.size());
	setCurrentSliceIndex(0);
	update();
}

void Gl3DPreviewWindow::setRibs(const SlicesResult &a, SliceAxis axisA, const SlicesResult &b, SliceAxis axisB) {
	hasRibs_ = true;
	ribsA_.slices = a;
	ribsA_.axis = axisA;
	ribsB_.slices = b;
	ribsB_.axis = axisB;
	slicesMain_ = ribsA_;
	currentSliceIndex_ = 0;
	rebuildLineBuffers();
	updateSceneBounds();
	if (showGrid_) rebuildGridBuffers();
	emit sliceCountChanged(slicesMain_.slices.slices.size());
	setCurrentSliceIndex(0);
	update();
}

void Gl3DPreviewWindow::resetCamera() {
	const float base = std::max(1.0f, sceneRadius_);
	distance_ = std::max(150.0f, base * 2.6f);
	yawDeg_ = 25.0f;
	pitchDeg_ = -20.0f;
	panX_ = 0.0f;
	panY_ = 0.0f;
	update();
}

void Gl3DPreviewWindow::clearAll() {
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
	gridVerts_.clear();
	gridRange_ = {};
	rasterQuads_.clear();
	rasterVerts_.clear();
	rasterRanges_.clear();
	rasterBoundsValid_ = false;
	if (context()) {
		makeCurrent();
		rasterTextures_.clear();
		doneCurrent();
	}
	updateSceneBounds();
	rebuildMeshBuffers();
	rebuildLineBuffers();
	rebuildRasterBuffers();
	if (showGrid_) rebuildGridBuffers();
	emit sliceCountChanged(0);
	emit currentSliceInfoChanged(QString());
	update();
}

void Gl3DPreviewWindow::initializeGL() {

	glEnable(GL_DEPTH_TEST);
	glEnable(GL_BLEND);
	glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

	meshVbo_.create();
	meshNbo_.create();
	meshIbo_.create();
	lineVbo_.create();
	planeVbo_.create();
	gridVbo_.create();
	rasterVbo_.create();

	ensureShaders();
	rebuildMeshBuffers();
	rebuildLineBuffers();
	rebuildRasterBuffers();
	rebuildRasterTextures();
	if (showGrid_) rebuildGridBuffers();
}

void Gl3DPreviewWindow::resizeGL(int, int) {
	// nothing
}

void Gl3DPreviewWindow::paintGL() {
	ensureShaders();
	glClearColor(0.08f, 0.09f, 0.10f, 1.0f);
	glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

	QMatrix4x4 proj;
	const float aspect = (height() > 0) ? float(width()) / float(height()) : 1.0f;
	proj.perspective(45.0f, aspect, 0.1f, std::max(1000.0f, sceneRadius_ * 20.0f));

	QMatrix4x4 view;
	view.translate(panX_, panY_, -distance_);  // Apply pan offset before camera transforms
	view.rotate(pitchDeg_, 1, 0, 0);
	view.rotate(yawDeg_, 0, 1, 0);
	view.translate(-sceneCenter_);

	QMatrix4x4 model;
	QMatrix4x4 mvp = proj * view * model;

	if (showGrid_) {
		drawGrid(mvp);
	}

	if (showMesh_ && meshMm_.isValid()) {
		drawMesh(mvp, model);
	}

	// Draw flat overlays (raster + linework) on top.
	glDisable(GL_DEPTH_TEST);
	drawRasters(mvp);

	if (!slicesMain_.slices.ok() || slicesMain_.slices.slices.isEmpty()) {
		if (slabThicknessMm_ > 0.0 && rasterBoundsValid_) {
			drawSlabOutline(mvp, SliceAxis::Z, 0.0, slabThicknessMm_);
		}
		glEnable(GL_DEPTH_TEST);
		return;
	}

	if (viewMode_ == ViewMode::Assembled) {
		if (!allRanges_.isEmpty()) {
			drawLines(mvp, QVector4D(0.35f, 0.90f, 0.80f, 0.85f), allRanges_[0].first, allRanges_[0].count, 1.25f);
		}
		if (slabThicknessMm_ > 0.0) {
			const int count = slicesMain_.slices.slices.size();
			for (int i = 0; i < count; ++i) {
				drawSlabOutline(mvp, slicesMain_.axis, slicesMain_.slices.slices[i].planePosMm, slabThicknessMm_);
			}
		}
	} else {
		const int count = slicesMain_.slices.slices.size();
		const int idx = std::clamp(currentSliceIndex_, 0, count - 1);
		const double pos = slicesMain_.slices.slices[idx].planePosMm;
		drawPlane(mvp, slicesMain_.axis, pos);
		if (idx >= 0 && idx < sliceRanges_.size()) {
			const Range r = sliceRanges_[idx];
			drawLines(mvp, QVector4D(1.0f, 0.85f, 0.25f, 1.0f), r.first, r.count, 2.75f);
		}
	}
	glEnable(GL_DEPTH_TEST);
}

void Gl3DPreviewWindow::mousePressEvent(QMouseEvent *e) {
	lastMousePos_ = e->pos();
	e->accept();
}

void Gl3DPreviewWindow::mouseMoveEvent(QMouseEvent *e) {
	const QPoint delta = e->pos() - lastMousePos_;
	lastMousePos_ = e->pos();
	if (e->buttons() & Qt::LeftButton) {
		yawDeg_ += delta.x() * 0.5f;
		pitchDeg_ += delta.y() * 0.5f;
		pitchDeg_ = std::clamp(pitchDeg_, -89.0f, 89.0f);
		update();
	} else if ((e->buttons() & Qt::MiddleButton) || (e->buttons() & Qt::RightButton)) {
		// Pan the view
		const float panSpeed = distance_ * 0.002f;  // Scale pan with zoom distance
		panX_ += delta.x() * panSpeed;
		panY_ -= delta.y() * panSpeed;  // Invert Y for natural panning
		update();
	}
	e->accept();
}

void Gl3DPreviewWindow::wheelEvent(QWheelEvent *e) {
	const QPoint numDegrees = e->angleDelta() / 8;
	if (!numDegrees.isNull()) {
		const float step = float(numDegrees.y()) / 15.0f;
		const float factor = std::pow(0.9f, step);
		distance_ = std::clamp(distance_ * factor, 1.0f, std::max(5.0f, sceneRadius_ * 50.0f));
		update();
	}
	e->accept();
}

QVector3D Gl3DPreviewWindow::map2DTo3D(double uMm, double vMm, double planePosMm, SliceAxis axis) const {
	if (axis == SliceAxis::Z) {
		return QVector3D(float(uMm), float(vMm), float(planePosMm));
	}
	if (axis == SliceAxis::Y) {
		return QVector3D(float(uMm), float(planePosMm), float(vMm));
	}
	return QVector3D(float(planePosMm), float(uMm), float(vMm));
}

void Gl3DPreviewWindow::updateSceneBounds() {
	if (!meshMm_.isValid() || meshMm_.vertices.isEmpty()) {
		bool any = false;
		QVector3D mn(0, 0, 0);
		QVector3D mx(0, 0, 0);
		if (lineVerts_.size() >= 3) {
			mn = QVector3D(lineVerts_[0], lineVerts_[1], lineVerts_[2]);
			mx = mn;
			for (int i = 3; i + 2 < lineVerts_.size(); i += 3) {
				const QVector3D v(lineVerts_[i + 0], lineVerts_[i + 1], lineVerts_[i + 2]);
				mn = vmin3(mn, v);
				mx = vmax3(mx, v);
			}
			any = true;
		}
		if (rasterBoundsValid_) {
			if (!any) {
				mn = rasterMin_;
				mx = rasterMax_;
				any = true;
			} else {
				mn = vmin3(mn, rasterMin_);
				mx = vmax3(mx, rasterMax_);
			}
		}
		if (any) {
			sceneMin_ = mn;
			sceneMax_ = mx;
			sceneCenter_ = (mn + mx) * 0.5f;
			sceneRadius_ = std::max(1.0f, (mx - mn).length() * 0.5f);
			distance_ = std::max(10.0f, sceneRadius_ * 2.2f);
			return;
		}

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

void Gl3DPreviewWindow::rebuildMeshBuffers() {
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

void Gl3DPreviewWindow::rebuildLineBuffers() {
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
			for (const auto &path : sr.infillOpen) {
				const int n = int(path.size());
				if (n < 2) continue;
				for (int i = 0; i + 1 < n; ++i) {
					const auto &a = path[size_t(i)];
					const auto &b = path[size_t(i + 1)];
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

void Gl3DPreviewWindow::rebuildGridBuffers() {
	gridVerts_.clear();
	gridRange_ = {};
	if (!showGrid_) return;

	// Simple XY grid at Z=0 centered around sceneCenter.
	const float z = 0.0f;
	const float extent = std::max(50.0f, sceneRadius_ * 1.5f);

	// Pick a step size in mm.
	float step = 10.0f;
	if (extent > 800.0f) step = 50.0f;
	else if (extent > 300.0f) step = 25.0f;
	else if (extent < 120.0f) step = 5.0f;

	const float cx = sceneCenter_.x();
	const float cy = sceneCenter_.y();
	const float x0 = cx - extent;
	const float x1 = cx + extent;
	const float y0 = cy - extent;
	const float y1 = cy + extent;

	auto push = [&](float x, float y, float zz) {
		gridVerts_.push_back(x);
		gridVerts_.push_back(y);
		gridVerts_.push_back(zz);
	};

	const int first = 0;
	for (float x = std::floor(x0 / step) * step; x <= x1 + 0.5f * step; x += step) {
		push(x, y0, z);
		push(x, y1, z);
	}
	for (float y = std::floor(y0 / step) * step; y <= y1 + 0.5f * step; y += step) {
		push(x0, y, z);
		push(x1, y, z);
	}
	const int count = gridVerts_.size() / 3;
	if (count <= 0) return;
	gridRange_ = Range{first, count};

	if (!context() || !gridVbo_.isCreated()) return;
	gridVbo_.bind();
	gridVbo_.allocate(gridVerts_.constData(), int(gridVerts_.size() * sizeof(float)));
	gridVbo_.release();
}

void Gl3DPreviewWindow::rebuildRasterBuffers() {
	if (!context()) return;
	if (!rasterVbo_.isCreated()) return;
	rasterVbo_.bind();
	if (rasterVerts_.isEmpty()) {
		rasterVbo_.allocate(nullptr, 0);
	} else {
		rasterVbo_.allocate(rasterVerts_.constData(), int(rasterVerts_.size() * sizeof(float)));
	}
	rasterVbo_.release();
}

void Gl3DPreviewWindow::rebuildRasterTextures() {
	if (!context()) return;
	if (rasterQuads_.isEmpty()) {
		rasterTextures_.clear();
		return;
	}
	rasterTextures_.clear();
	rasterTextures_.reserve(size_t(rasterQuads_.size()));
	for (const auto &q : rasterQuads_) {
		QImage img = q.image;
		if (img.isNull()) {
			rasterTextures_.push_back(std::unique_ptr<QOpenGLTexture>());
			continue;
		}
		if (img.format() != QImage::Format_RGBA8888) {
			img = img.convertToFormat(QImage::Format_RGBA8888);
		}
		auto tex = std::make_unique<QOpenGLTexture>(QOpenGLTexture::Target2D);
		tex->setWrapMode(QOpenGLTexture::ClampToEdge);
		tex->setMinMagFilters(QOpenGLTexture::Linear, QOpenGLTexture::Linear);
		tex->setData(img);
		rasterTextures_.push_back(std::move(tex));
	}
}

void Gl3DPreviewWindow::ensureShaders() {
	if (shadersReady_) return;
	if (!context()) return;

	const QSurfaceFormat fmt = context()->format();
	const bool useModern = (fmt.majorVersion() >= 3);

	meshProg_.removeAllShaders();
	flatProg_.removeAllShaders();
	texProg_.removeAllShaders();

	QString meshVert;
	QString meshFrag;
	QString flatVert;
	QString flatFrag;
	QString texVert;
	QString texFrag;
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
		texVert =
			"#version 330\n"
			"layout(location=0) in vec3 aPos;\n"
			"layout(location=1) in vec2 aUV;\n"
			"uniform mat4 uMVP;\n"
			"out vec2 vUV;\n"
			"void main(){ vUV = aUV; gl_Position = uMVP * vec4(aPos,1.0); }\n";
		texFrag =
			"#version 330\n"
			"in vec2 vUV;\n"
			"uniform sampler2D uTex;\n"
			"uniform float uOpacity;\n"
			"out vec4 fragColor;\n"
			"void main(){ vec4 c = texture(uTex, vUV); fragColor = vec4(c.rgb, c.a * uOpacity); }\n";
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
		texVert =
			"#version 120\n"
			"attribute vec3 aPos;\n"
			"attribute vec2 aUV;\n"
			"uniform mat4 uMVP;\n"
			"varying vec2 vUV;\n"
			"void main(){ vUV = aUV; gl_Position = uMVP * vec4(aPos,1.0); }\n";
		texFrag =
			"#version 120\n"
			"varying vec2 vUV;\n"
			"uniform sampler2D uTex;\n"
			"uniform float uOpacity;\n"
			"void main(){ vec4 c = texture2D(uTex, vUV); gl_FragColor = vec4(c.rgb, c.a * uOpacity); }\n";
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

	texProg_.addShaderFromSourceCode(QOpenGLShader::Vertex, texVert);
	texProg_.addShaderFromSourceCode(QOpenGLShader::Fragment, texFrag);
	texProg_.bindAttributeLocation("aPos", 0);
	texProg_.bindAttributeLocation("aUV", 1);
	texProg_.link();

	shadersReady_ = meshProg_.isLinked() && flatProg_.isLinked() && texProg_.isLinked();
}

void Gl3DPreviewWindow::drawRasters(const QMatrix4x4 &mvp) {
	if (!shadersReady_) return;
	if (rasterRanges_.isEmpty()) return;
	if (!rasterVbo_.isCreated()) return;
	if (rasterTextures_.empty()) return;

	texProg_.bind();
	texProg_.setUniformValue("uMVP", mvp);
	texProg_.setUniformValue("uOpacity", 1.0f);

	rasterVbo_.bind();
	texProg_.enableAttributeArray(0);
	texProg_.enableAttributeArray(1);
	const int stride = 5 * int(sizeof(float));
	texProg_.setAttributeBuffer(0, GL_FLOAT, 0, 3, stride);
	texProg_.setAttributeBuffer(1, GL_FLOAT, 3 * int(sizeof(float)), 2, stride);

	for (const auto &r : rasterRanges_) {
		if (r.count <= 0 || r.first < 0) continue;
		if (r.texIndex < 0 || size_t(r.texIndex) >= rasterTextures_.size()) continue;
		QOpenGLTexture *tex = rasterTextures_[size_t(r.texIndex)].get();
		if (!tex) continue;
		tex->bind(0);
		texProg_.setUniformValue("uTex", 0);
		glDrawArrays(GL_TRIANGLES, r.first, r.count);
		tex->release();
	}

	texProg_.disableAttributeArray(0);
	texProg_.disableAttributeArray(1);
	rasterVbo_.release();
	texProg_.release();
}

void Gl3DPreviewWindow::drawMesh(const QMatrix4x4 &mvp, const QMatrix4x4 &model) {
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

void Gl3DPreviewWindow::drawLines(const QMatrix4x4 &mvp, const QVector4D &rgba, int firstVertex, int vertexCount, float lineWidth) {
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

void Gl3DPreviewWindow::drawGrid(const QMatrix4x4 &mvp) {
	if (!showGrid_) return;
	if (!shadersReady_) return;
	if (!gridVbo_.isCreated() || gridRange_.count <= 0) return;

	flatProg_.bind();
	flatProg_.setUniformValue("uMVP", mvp);
	flatProg_.setUniformValue("uColor", QVector4D(0.20f, 0.22f, 0.25f, 0.80f));

	gridVbo_.bind();
	flatProg_.enableAttributeArray(0);
	flatProg_.setAttributeBuffer(0, GL_FLOAT, 0, 3, 3 * int(sizeof(float)));

	glLineWidth(1.0f);
	glDrawArrays(GL_LINES, 0, gridRange_.count);
	glLineWidth(1.0f);

	flatProg_.disableAttributeArray(0);
	gridVbo_.release();
	flatProg_.release();
}

void Gl3DPreviewWindow::drawPlane(const QMatrix4x4 &mvp, SliceAxis axis, double planePosMm) {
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

void Gl3DPreviewWindow::drawSlabOutline(const QMatrix4x4 &mvp, SliceAxis axis, double planePosMm, double thicknessMm) {
	// Draw a thin-outline box between planePosMm and planePosMm+thicknessMm spanning scene bounds.
	const QVector3D mn = sceneMin_;
	const QVector3D mx = sceneMax_;
	const float p0 = float(planePosMm);
	const float p1 = float(planePosMm + thicknessMm);

	QVector3D a0, b0, c0, d0, a1, b1, c1, d1;
	if (axis == SliceAxis::Z) {
		a0 = QVector3D(mn.x(), mn.y(), p0);
		b0 = QVector3D(mx.x(), mn.y(), p0);
		c0 = QVector3D(mx.x(), mx.y(), p0);
		d0 = QVector3D(mn.x(), mx.y(), p0);
		a1 = QVector3D(mn.x(), mn.y(), p1);
		b1 = QVector3D(mx.x(), mn.y(), p1);
		c1 = QVector3D(mx.x(), mx.y(), p1);
		d1 = QVector3D(mn.x(), mx.y(), p1);
	} else if (axis == SliceAxis::Y) {
		a0 = QVector3D(mn.x(), p0, mn.z());
		b0 = QVector3D(mx.x(), p0, mn.z());
		c0 = QVector3D(mx.x(), p0, mx.z());
		d0 = QVector3D(mn.x(), p0, mx.z());
		a1 = QVector3D(mn.x(), p1, mn.z());
		b1 = QVector3D(mx.x(), p1, mn.z());
		c1 = QVector3D(mx.x(), p1, mx.z());
		d1 = QVector3D(mn.x(), p1, mx.z());
	} else {
		a0 = QVector3D(p0, mn.y(), mn.z());
		b0 = QVector3D(p0, mx.y(), mn.z());
		c0 = QVector3D(p0, mx.y(), mx.z());
		d0 = QVector3D(p0, mn.y(), mx.z());
		a1 = QVector3D(p1, mn.y(), mn.z());
		b1 = QVector3D(p1, mx.y(), mn.z());
		c1 = QVector3D(p1, mx.y(), mx.z());
		d1 = QVector3D(p1, mn.y(), mx.z());
	}

	QVector<float> lines;
	lines.reserve(24 * 3);
	auto push = [&](const QVector3D &p) {
		lines.push_back(p.x());
		lines.push_back(p.y());
		lines.push_back(p.z());
	};
	auto edge = [&](const QVector3D &u, const QVector3D &v) { push(u); push(v); };
	// bottom
	edge(a0, b0); edge(b0, c0); edge(c0, d0); edge(d0, a0);
	// top
	edge(a1, b1); edge(b1, c1); edge(c1, d1); edge(d1, a1);
	// verticals
	edge(a0, a1); edge(b0, b1); edge(c0, c1); edge(d0, d1);

	if (!planeVbo_.isCreated()) return;
	planeVbo_.bind();
	planeVbo_.allocate(lines.constData(), int(lines.size() * sizeof(float)));

	flatProg_.bind();
	flatProg_.setUniformValue("uMVP", mvp);
	flatProg_.setUniformValue("uColor", QVector4D(0.20f, 0.65f, 1.0f, 0.35f));
	flatProg_.enableAttributeArray(0);
	flatProg_.setAttributeBuffer(0, GL_FLOAT, 0, 3, 3 * int(sizeof(float)));
	glLineWidth(2.5f);
	glDrawArrays(GL_LINES, 0, lines.size() / 3);
	flatProg_.disableAttributeArray(0);
	flatProg_.release();
	planeVbo_.release();
}

} // namespace laserapp
