// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once


#include <QOpenGLWidget>
#include <QOpenGLFunctions>
#include <QOpenGLShaderProgram>
#include <QOpenGLBuffer>
#include <QMatrix4x4>
#include <QVector3D>
#include <QPoint>

#include "mesh_import.h"
#include "mesh_slicer.h"

namespace laserapp {

class Gl3DPreviewWidget final : public QOpenGLWidget, protected QOpenGLFunctions {
	Q_OBJECT
public:
	enum class ViewMode {
		Assembled = 0,
		MeshSlicePlane = 1,
	};

	explicit Gl3DPreviewWidget(QWidget *parent = nullptr);
	~Gl3DPreviewWidget() override;

	void setViewMode(ViewMode m);
	ViewMode viewMode() const { return viewMode_; }

	void setShowMesh(bool on);
	bool showMesh() const { return showMesh_; }

	void setCurrentSliceIndex(int idx);
	int currentSliceIndex() const { return currentSliceIndex_; }

	// Provide mesh in millimeters.
	void setMeshMm(const TriangleMesh &meshMm);

	// Provide slice contours in millimeters (Clipper coords are already mm-scaled at 0.001mm).
	// axis: build axis for planePosMm.
	void setSlices(const SlicesResult &slices, SliceAxis axis);
	void setRibs(const SlicesResult &a, SliceAxis axisA, const SlicesResult &b, SliceAxis axisB);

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
	struct Range { int first = 0; int count = 0; };

	void rebuildMeshBuffers();
	void rebuildLineBuffers();
	void updateSceneBounds();
	QVector3D map2DTo3D(double uMm, double vMm, double planePosMm, SliceAxis axis) const;

	void ensureShaders();
	void drawMesh(const QMatrix4x4 &mvp, const QMatrix4x4 &model);
	void drawLines(const QMatrix4x4 &mvp, const QVector4D &rgba, int firstVertex, int vertexCount, float lineWidth);
	void drawPlane(const QMatrix4x4 &mvp, SliceAxis axis, double planePosMm);

	// Data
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

	QVector<float> lineVerts_; // xyz packed
	QVector<Range> sliceRanges_; // ranges for main slice set (for highlight)
	QVector<Range> allRanges_;   // range[0]=all assembled lines

	// Derived scene metrics
	QVector3D sceneMin_{0, 0, 0};
	QVector3D sceneMax_{0, 0, 0};
	QVector3D sceneCenter_{0, 0, 0};
	float sceneRadius_ = 1.0f;

	// GL resources
	bool shadersReady_ = false;
	QOpenGLShaderProgram meshProg_;
	QOpenGLShaderProgram flatProg_;
	QOpenGLBuffer meshVbo_{QOpenGLBuffer::VertexBuffer};
	QOpenGLBuffer meshNbo_{QOpenGLBuffer::VertexBuffer};
	QOpenGLBuffer meshIbo_{QOpenGLBuffer::IndexBuffer};
	QOpenGLBuffer lineVbo_{QOpenGLBuffer::VertexBuffer};
	QOpenGLBuffer planeVbo_{QOpenGLBuffer::VertexBuffer};

	ViewMode viewMode_ = ViewMode::Assembled;
	bool showMesh_ = true;
	int currentSliceIndex_ = 0;

	// Camera
	QPoint lastMousePos_;
	float yawDeg_ = 25.0f;
	float pitchDeg_ = -20.0f;
	float distance_ = 250.0f;
};

} // namespace laserapp

