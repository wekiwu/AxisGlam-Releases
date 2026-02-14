#pragma once

#if !defined(__ANDROID__)
#include <QOpenGLWidget>
#include <QOpenGLFunctions>
#include <QOpenGLShaderProgram>
#include <QOpenGLBuffer>
#include <QOpenGLTexture>
#else
#include <QWidget>
#endif

#include <QMatrix4x4>
#include <QVector3D>
#include <QPoint>
#include <QPointF>
#include <QImage>
#include <QRectF>
#include <QVector>

#include <memory>

namespace laserapp {

// Material type for texture selection — always available
enum class MaterialType {
	Wood,
	Plywood,
	MDF,
	Acrylic,
	Leather,
	Cardboard,
	Paper,
	Custom,
};

QString materialTypeName(MaterialType type);
QImage generateMaterialTexture(MaterialType type, int size = 512);

#if !defined(__ANDROID__)
// 3D preview widget showing the design applied to a material workpiece
class MaterialPreview3DWidget final : public QOpenGLWidget, protected QOpenGLFunctions {
	Q_OBJECT

public:
	explicit MaterialPreview3DWidget(QWidget *parent = nullptr);
	~MaterialPreview3DWidget() override;

	// Set the workpiece dimensions in mm
	void setWorkpieceSizeMm(double widthMm, double heightMm, double thicknessMm);

	// Set the material type (loads built-in texture)
	void setMaterialType(MaterialType type);
	MaterialType materialType() const { return materialType_; }

	// Set a custom material texture
	void setMaterialTexture(const QImage &texture);

	// Set the design image (rendered SVG/shapes with transparency)
	// This should be pre-rendered at appropriate resolution
	void setDesignImage(const QImage &design, const QRectF &designRectMm);

	// Set simulated laser burn effect intensity (0.0 = none, 1.0 = full char)
	void setBurnIntensity(double intensity);
	double burnIntensity() const { return burnIntensity_; }

	// Show/hide the grid on the bed
	void setShowGrid(bool show);
	bool showGrid() const { return showGrid_; }

	// Show/hide cut lines (paths that cut through material)
	void setShowCutLines(bool show);
	bool showCutLines() const { return showCutLines_; }

	// Set cut paths (polylines in mm coordinates)
	void setCutPaths(const QVector<QVector<QPointF>> &paths);

	// Reset camera to default view
	void resetCamera();

	// Clear all content
	void clearAll();

signals:
	void materialChanged();

protected:
	void initializeGL() override;
	void resizeGL(int w, int h) override;
	void paintGL() override;

	void mousePressEvent(QMouseEvent *e) override;
	void mouseMoveEvent(QMouseEvent *e) override;
	void wheelEvent(QWheelEvent *e) override;

private:
	void ensureShaders();
	void rebuildWorkpieceBuffers();
	void rebuildGridBuffers();
	void rebuildCutLineBuffers();
	void loadBuiltinMaterialTexture(MaterialType type);
	QImage generateMaterialTexture(MaterialType type);

	void drawWorkpiece(const QMatrix4x4 &mvp, const QMatrix4x4 &model);
	void drawGrid(const QMatrix4x4 &mvp);
	void drawCutLines(const QMatrix4x4 &mvp);

	// Workpiece geometry
	double workpieceWidthMm_ = 200.0;
	double workpieceHeightMm_ = 200.0;
	double workpieceThicknessMm_ = 3.0;

	MaterialType materialType_ = MaterialType::Plywood;
	double burnIntensity_ = 0.7;
	bool showGrid_ = true;
	bool showCutLines_ = true;

	// Textures
	std::unique_ptr<QOpenGLTexture> materialTexture_;
	std::unique_ptr<QOpenGLTexture> designTexture_;
	QRectF designRectMm_;
	bool hasDesign_ = false;

	// Cut paths
	QVector<QVector<QPointF>> cutPaths_;
	QVector<float> cutLineVerts_;

	// GL resources
	bool shadersReady_ = false;
	QOpenGLShaderProgram materialProg_;
	QOpenGLShaderProgram flatProg_;
	QOpenGLBuffer workpieceVbo_{QOpenGLBuffer::VertexBuffer};
	QOpenGLBuffer workpieceIbo_{QOpenGLBuffer::IndexBuffer};
	QOpenGLBuffer gridVbo_{QOpenGLBuffer::VertexBuffer};
	QOpenGLBuffer cutLineVbo_{QOpenGLBuffer::VertexBuffer};

	int gridVertexCount_ = 0;
	int cutLineVertexCount_ = 0;

	// Camera
	QPoint lastMousePos_;
	float yawDeg_ = 30.0f;
	float pitchDeg_ = -25.0f;
	float distance_ = 400.0f;
	QVector3D cameraTarget_{0, 0, 0};
};

#else // __ANDROID__ stub

class MaterialPreview3DWidget : public QWidget {
public:
	explicit MaterialPreview3DWidget(QWidget *parent = nullptr) : QWidget(parent) {}
	~MaterialPreview3DWidget() override = default;

	void setWorkpieceSizeMm(double, double, double) {}
	void setMaterialType(MaterialType) {}
	MaterialType materialType() const { return MaterialType::Plywood; }
	void setMaterialTexture(const QImage &) {}
	void setDesignImage(const QImage &, const QRectF &) {}
	void setBurnIntensity(double) {}
	double burnIntensity() const { return 0.0; }
	void setShowGrid(bool) {}
	bool showGrid() const { return false; }
	void setShowCutLines(bool) {}
	bool showCutLines() const { return false; }
	void setCutPaths(const QVector<QVector<QPointF>> &) {}
	void resetCamera() {}
	void clearAll() {}
};

#endif // !defined(__ANDROID__)

} // namespace laserapp
