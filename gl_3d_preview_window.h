#pragma once

#if !defined(__ANDROID__)

#include <QOpenGLWindow>
#include <QOpenGLFunctions>
#include <QOpenGLShaderProgram>
#include <QOpenGLBuffer>
#include <QOpenGLTexture>
#include <QMatrix4x4>
#include <QVector3D>
#include <QPoint>
#include <QImage>

#include <memory>
#include <vector>

#include "mesh_import.h"
#include "mesh_slicer.h"

namespace laserapp {

class Gl3DPreviewWindow final : public QOpenGLWindow, protected QOpenGLFunctions {
	Q_OBJECT
public:
	enum class ViewMode {
		Assembled = 0,
		MeshSlicePlane = 1,
	};

	explicit Gl3DPreviewWindow(QWindow *parent = nullptr);
	~Gl3DPreviewWindow() override;

	void setViewMode(ViewMode m);
	ViewMode viewMode() const { return viewMode_; }

	void setShowMesh(bool on);
	bool showMesh() const { return showMesh_; }

	void setShowGrid(bool on);
	bool showGrid() const { return showGrid_; }

	void setCurrentSliceIndex(int idx);
	int currentSliceIndex() const { return currentSliceIndex_; }

	void setSlabThicknessMm(double tMm);
	double slabThicknessMm() const { return slabThicknessMm_; }

	// Provide mesh in millimeters.
	void setMeshMm(const TriangleMesh &meshMm);

	// Provide slice contours in millimeters (Clipper coords are already mm-scaled at 0.001mm).
	// axis: build axis for planePosMm.
	void setSlices(const SlicesResult &slices, SliceAxis axis);
	void setRibs(const SlicesResult &a, SliceAxis axisA, const SlicesResult &b, SliceAxis axisB);
	void resetCamera();

	struct RasterQuad {
		QImage image; // should be in the same document coordinate system as the quad
		QRectF cropRect01 = QRectF(0.0, 0.0, 1.0, 1.0); // normalized crop in source image space (top-left origin)
		QVector3D p00;
		QVector3D p10;
		QVector3D p11;
		QVector3D p01;
	};

	// Provide raster images (PNG/JPG/etc) as textured quads in millimeters (typically Z=0 plane).
	void setRasterQuads(const QVector<RasterQuad> &quads);

	void clearAll();

signals:
	void sliceCountChanged(int count);
	void currentSliceInfoChanged(QString text);

protected:
	void initializeGL() override;
	void resizeGL(int w, int h) override;
	void paintGL() override;

	void mousePressEvent(QMouseEvent *e) override;
	void mouseMoveEvent(QMouseEvent *e) override;
	void wheelEvent(QWheelEvent *e) override;

private:
	struct Range {
		int first = 0;
		int count = 0;
	};
	struct RasterRange {
		int first = 0;
		int count = 0;
		int texIndex = -1;
	};

	void rebuildMeshBuffers();
	void rebuildLineBuffers();
	void rebuildGridBuffers();
	void rebuildRasterBuffers();
	void rebuildRasterTextures();
	void updateSceneBounds();
	QVector3D map2DTo3D(double uMm, double vMm, double planePosMm, SliceAxis axis) const;

	void ensureShaders();
	void drawMesh(const QMatrix4x4 &mvp, const QMatrix4x4 &model);
	void drawGrid(const QMatrix4x4 &mvp);
	void drawLines(const QMatrix4x4 &mvp, const QVector4D &rgba, int firstVertex, int vertexCount, float lineWidth);
	void drawRasters(const QMatrix4x4 &mvp);
	void drawPlane(const QMatrix4x4 &mvp, SliceAxis axis, double planePosMm);
	void drawSlabOutline(const QMatrix4x4 &mvp, SliceAxis axis, double planePosMm, double thicknessMm);

	TriangleMesh meshMm_;
	QVector<QVector3D> meshNormals_;
	QVector<unsigned int> meshIndices_;

	struct SliceSet {
		SlicesResult slices;
		SliceAxis axis = SliceAxis::Z;
	};
	SliceSet slicesMain_;
	SliceSet ribsA_;
	SliceSet ribsB_;
	bool hasRibs_ = false;

	QVector<float> lineVerts_;
	QVector<Range> sliceRanges_;
	QVector<Range> allRanges_;

	QVector<float> gridVerts_;
	Range gridRange_;

	QVector<RasterQuad> rasterQuads_;
	QVector<float> rasterVerts_; // interleaved {x,y,z,u,v}
	QVector<RasterRange> rasterRanges_;
	std::vector<std::unique_ptr<QOpenGLTexture>> rasterTextures_;
	QVector3D rasterMin_{0, 0, 0};
	QVector3D rasterMax_{0, 0, 0};
	bool rasterBoundsValid_ = false;

	QVector3D sceneMin_{0, 0, 0};
	QVector3D sceneMax_{0, 0, 0};
	QVector3D sceneCenter_{0, 0, 0};
	float sceneRadius_ = 1.0f;

	bool shadersReady_ = false;
	QOpenGLShaderProgram meshProg_;
	QOpenGLShaderProgram flatProg_;
	QOpenGLShaderProgram texProg_;
	QOpenGLBuffer meshVbo_{QOpenGLBuffer::VertexBuffer};
	QOpenGLBuffer meshNbo_{QOpenGLBuffer::VertexBuffer};
	QOpenGLBuffer meshIbo_{QOpenGLBuffer::IndexBuffer};
	QOpenGLBuffer lineVbo_{QOpenGLBuffer::VertexBuffer};
	QOpenGLBuffer planeVbo_{QOpenGLBuffer::VertexBuffer};
	QOpenGLBuffer gridVbo_{QOpenGLBuffer::VertexBuffer};
	QOpenGLBuffer rasterVbo_{QOpenGLBuffer::VertexBuffer};

	ViewMode viewMode_ = ViewMode::Assembled;
	bool showMesh_ = true;
	bool showGrid_ = false;
	int currentSliceIndex_ = 0;
	double slabThicknessMm_ = 0.0;

	QPoint lastMousePos_;
	float yawDeg_ = 25.0f;
	float pitchDeg_ = -20.0f;
	float distance_ = 250.0f;
	float panX_ = 0.0f;  // pan offset in view-space
	float panY_ = 0.0f;
};

} // namespace laserapp

#else // __ANDROID__ stub — GL not available, provide no-op class for pointer members

#include <QWindow>
#include <QImage>
#include <QRectF>
#include <QVector>
#include <QVector3D>
#include "mesh_import.h"
#include "mesh_slicer.h"

namespace laserapp {

class Gl3DPreviewWindow : public QWindow {
	Q_OBJECT
public:
	enum class ViewMode { Assembled = 0, MeshSlicePlane = 1 };

	explicit Gl3DPreviewWindow(QWindow *parent = nullptr) : QWindow(parent) {}
	~Gl3DPreviewWindow() override = default;

	void setViewMode(ViewMode) {}
	ViewMode viewMode() const { return ViewMode::Assembled; }
	void setShowMesh(bool) {}
	bool showMesh() const { return false; }
	void setShowGrid(bool) {}
	bool showGrid() const { return false; }
	void setCurrentSliceIndex(int) {}
	int currentSliceIndex() const { return 0; }
	void setSlabThicknessMm(double) {}
	double slabThicknessMm() const { return 0.0; }
	void setMeshMm(const TriangleMesh &) {}
	void setSlices(const SlicesResult &, SliceAxis) {}
	void setRibs(const SlicesResult &, SliceAxis, const SlicesResult &, SliceAxis) {}
	void resetCamera() {}
	struct RasterQuad {
		QImage image;
		QRectF cropRect01 = QRectF(0.0, 0.0, 1.0, 1.0);
		QVector3D p00, p10, p11, p01;
	};
	void setRasterQuads(const QVector<RasterQuad> &) {}
	void clearAll() {}

signals:
	void sliceCountChanged(int count);
	void currentSliceInfoChanged(QString text);
};

} // namespace laserapp

#endif  // !defined(__ANDROID__)