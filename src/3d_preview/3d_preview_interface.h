#pragma once

#include <QVector>
#include <QImage>
#include <QRectF>
#include <QVector3D>
#include <memory>

#include "mesh_import.h"
#include "mesh_slicer.h"

class QWindow;  // Forward declaration

namespace laserapp {

/**
 * @brief Abstract interface for 3D preview window (desktop and Android).
 *
 * This interface defines the common contract between desktop OpenGL rendering
 * (Gl3DPreviewWindow) and Android stub implementations, enabling clean separation
 * of platform-specific code.
 */
class I3DPreviewWindow {
public:
	enum class ViewMode {
		Assembled = 0,
		MeshSlicePlane = 1,
	};

	struct RasterQuad {
		QImage image; // should be in the same document coordinate system as the quad
		QRectF cropRect01 = QRectF(0.0, 0.0, 1.0, 1.0); // normalized crop in source image space (top-left origin)
		QVector3D p00;
		QVector3D p10;
		QVector3D p11;
		QVector3D p01;
	};

	virtual ~I3DPreviewWindow() = default;

	// View mode control
	virtual void setViewMode(ViewMode m) = 0;
	virtual ViewMode viewMode() const = 0;

	// Mesh visibility
	virtual void setShowMesh(bool on) = 0;
	virtual bool showMesh() const = 0;

	// Grid visibility
	virtual void setShowGrid(bool on) = 0;
	virtual bool showGrid() const = 0;

	// Slice navigation
	virtual void setCurrentSliceIndex(int idx) = 0;
	virtual int currentSliceIndex() const = 0;

	// Slab thickness for visualization
	virtual void setSlabThicknessMm(double tMm) = 0;
	virtual double slabThicknessMm() const = 0;

	// Mesh and geometry data
	virtual void setMeshMm(const TriangleMesh &meshMm) = 0;
	virtual void setSlices(const SlicesResult &slices, SliceAxis axis) = 0;
	virtual void setRibs(const SlicesResult &a, SliceAxis axisA, const SlicesResult &b, SliceAxis axisB) = 0;
	virtual void setRasterQuads(const QVector<RasterQuad> &quads) = 0;

	// Camera and scene
	virtual void resetCamera() = 0;

	// Clear all data
	virtual void clearAll() = 0;

	// Get the underlying QWindow for layout purposes (nullptr on platforms without windowing)
	virtual QWindow* getQWindow() const = 0;
};

/**
 * @brief Factory function to create the platform-appropriate 3D preview window.
 *
 * On desktop (non-Android), returns a Gl3DPreviewWindow wrapper.
 * On Android, returns a stub implementation.
 *
 * @return A unique_ptr to I3DPreviewWindow instance
 */
std::unique_ptr<I3DPreviewWindow> create3DPreviewWindow();

} // namespace laserapp
