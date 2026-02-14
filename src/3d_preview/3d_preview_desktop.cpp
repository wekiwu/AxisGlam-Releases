#include "3d_preview_desktop.h"

#if !defined(__ANDROID__)

#include "gl_3d_preview_window.h"

namespace laserapp {

Gl3DPreviewDesktop::Gl3DPreviewDesktop(Gl3DPreviewWindow *glWindow)
	: glWindow_(glWindow) {
}

Gl3DPreviewDesktop::~Gl3DPreviewDesktop() = default;

void Gl3DPreviewDesktop::setViewMode(ViewMode m) {
	if (!glWindow_) return;
	glWindow_->setViewMode(static_cast<Gl3DPreviewWindow::ViewMode>(m));
}

I3DPreviewWindow::ViewMode Gl3DPreviewDesktop::viewMode() const {
	if (!glWindow_) return ViewMode::Assembled;
	return static_cast<ViewMode>(glWindow_->viewMode());
}

void Gl3DPreviewDesktop::setShowMesh(bool on) {
	if (!glWindow_) return;
	glWindow_->setShowMesh(on);
}

bool Gl3DPreviewDesktop::showMesh() const {
	if (!glWindow_) return false;
	return glWindow_->showMesh();
}

void Gl3DPreviewDesktop::setShowGrid(bool on) {
	if (!glWindow_) return;
	glWindow_->setShowGrid(on);
}

bool Gl3DPreviewDesktop::showGrid() const {
	if (!glWindow_) return false;
	return glWindow_->showGrid();
}

void Gl3DPreviewDesktop::setCurrentSliceIndex(int idx) {
	if (!glWindow_) return;
	glWindow_->setCurrentSliceIndex(idx);
}

int Gl3DPreviewDesktop::currentSliceIndex() const {
	if (!glWindow_) return 0;
	return glWindow_->currentSliceIndex();
}

void Gl3DPreviewDesktop::setSlabThicknessMm(double tMm) {
	if (!glWindow_) return;
	glWindow_->setSlabThicknessMm(tMm);
}

double Gl3DPreviewDesktop::slabThicknessMm() const {
	if (!glWindow_) return 0.0;
	return glWindow_->slabThicknessMm();
}

void Gl3DPreviewDesktop::setMeshMm(const TriangleMesh &meshMm) {
	if (!glWindow_) return;
	glWindow_->setMeshMm(meshMm);
}

void Gl3DPreviewDesktop::setSlices(const SlicesResult &slices, SliceAxis axis) {
	if (!glWindow_) return;
	glWindow_->setSlices(slices, axis);
}

void Gl3DPreviewDesktop::setRibs(const SlicesResult &a, SliceAxis axisA, const SlicesResult &b, SliceAxis axisB) {
	if (!glWindow_) return;
	glWindow_->setRibs(a, axisA, b, axisB);
}

void Gl3DPreviewDesktop::setRasterQuads(const QVector<RasterQuad> &quads) {
	if (!glWindow_) return;
	QVector<Gl3DPreviewWindow::RasterQuad> glQuads;
	for (const auto &quad : quads) {
		Gl3DPreviewWindow::RasterQuad glQuad;
		glQuad.image = quad.image;
		glQuad.cropRect01 = quad.cropRect01;
		glQuad.p00 = quad.p00;
		glQuad.p10 = quad.p10;
		glQuad.p11 = quad.p11;
		glQuad.p01 = quad.p01;
		glQuads.append(glQuad);
	}
	glWindow_->setRasterQuads(glQuads);
}

void Gl3DPreviewDesktop::resetCamera() {
	if (!glWindow_) return;
	glWindow_->resetCamera();
}

void Gl3DPreviewDesktop::clearAll() {
	if (!glWindow_) return;
	glWindow_->clearAll();
}

std::unique_ptr<I3DPreviewWindow> create3DPreviewWindow() {
	auto *glWindow = new Gl3DPreviewWindow();
	return std::make_unique<Gl3DPreviewDesktop>(glWindow);
}

} // namespace laserapp

#endif // !defined(__ANDROID__)
