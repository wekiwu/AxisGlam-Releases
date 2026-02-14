#pragma once

#if !defined(__ANDROID__)

#include "3d_preview_interface.h"

#include <QVector>
#include <memory>

namespace laserapp {

// Forward declaration
class Gl3DPreviewWindow;

/**
 * @brief Desktop implementation wrapper for 3D preview window.
 *
 * Wraps the existing Gl3DPreviewWindow (OpenGL-based) and provides
 * the I3DPreviewWindow interface for platform-independent code.
 */
class Gl3DPreviewDesktop : public I3DPreviewWindow {
public:
	explicit Gl3DPreviewDesktop(Gl3DPreviewWindow *glWindow);
	~Gl3DPreviewDesktop() override;

	// I3DPreviewWindow implementation
	void setViewMode(ViewMode m) override;
	ViewMode viewMode() const override;

	void setShowMesh(bool on) override;
	bool showMesh() const override;

	void setShowGrid(bool on) override;
	bool showGrid() const override;

	void setCurrentSliceIndex(int idx) override;
	int currentSliceIndex() const override;

	void setSlabThicknessMm(double tMm) override;
	double slabThicknessMm() const override;

	void setMeshMm(const TriangleMesh &meshMm) override;
	void setSlices(const SlicesResult &slices, SliceAxis axis) override;
	void setRibs(const SlicesResult &a, SliceAxis axisA, const SlicesResult &b, SliceAxis axisB) override;
	void setRasterQuads(const QVector<RasterQuad> &quads) override;

	void resetCamera() override;
	void clearAll() override;

	// Get the underlying QWindow for layout purposes
	QWindow* getQWindow() const override { return glWindow_ ? reinterpret_cast<QWindow*>(glWindow_) : nullptr; }

	// Access to underlying window for layout purposes
	Gl3DPreviewWindow* glWindow() const { return glWindow_; }

private:
	Gl3DPreviewWindow *glWindow_;
};

} // namespace laserapp

#endif // !defined(__ANDROID__)
