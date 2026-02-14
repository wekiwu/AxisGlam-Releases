#include "3d_preview_interface.h"

#ifdef __ANDROID__

namespace laserapp {

/**
 * @brief Android stub implementation of I3DPreviewWindow.
 *
 * On Android, 3D OpenGL preview is not available. This stub provides
 * an empty implementation that satisfies the interface contract.
 * All methods are no-ops.
 */
class Gl3DPreviewWindowStub : public I3DPreviewWindow {
public:
	Gl3DPreviewWindowStub() = default;
	~Gl3DPreviewWindowStub() override = default;

	void setViewMode(ViewMode m) override {}
	ViewMode viewMode() const override { return ViewMode::Assembled; }

	void setShowMesh(bool on) override {}
	bool showMesh() const override { return false; }

	void setShowGrid(bool on) override {}
	bool showGrid() const override { return false; }

	void setCurrentSliceIndex(int idx) override {}
	int currentSliceIndex() const override { return 0; }

	void setSlabThicknessMm(double tMm) override {}
	double slabThicknessMm() const override { return 0.0; }

	void setMeshMm(const TriangleMesh &meshMm) override {}
	void setSlices(const SlicesResult &slices, SliceAxis axis) override {}
	void setRibs(const SlicesResult &a, SliceAxis axisA, const SlicesResult &b, SliceAxis axisB) override {}
	void setRasterQuads(const QVector<RasterQuad> &quads) override {}

	void resetCamera() override {}
	void clearAll() override {}

	QWindow* getQWindow() const override { return nullptr; }
};

std::unique_ptr<I3DPreviewWindow> create3DPreviewWindow() {
	return std::make_unique<Gl3DPreviewWindowStub>();
}

} // namespace laserapp

#endif // __ANDROID__
