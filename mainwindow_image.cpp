#include "mainwindow.h"
#include <QImage>
#include <QStatusBar>
#include <cmath>
#include <algorithm>
#include "potrace_curve_fit.h"

void MainWindow::traceSelectedImageBitmapQuick() {

		if (!structuredDoc_.has_value() || !preview_ || !preview_->isStructuredMode()) {

			statusBar()->showMessage("Trace requires structured edit (simple SVG).", 2500);

			return;

		}

		const int idx = selectedImageShapeIndex();

		if (idx < 0 || idx >= structuredDoc_->shapes.size()) {

			statusBar()->showMessage("Select exactly one image to trace.", 2500);

			return;

		}

		auto &shape = structuredDoc_->shapes[idx];

		if (shape.type != laserapp::SvgShapeType::Image) {

			statusBar()->showMessage("Selected shape is not an image.", 2500);

			return;

		}

		if (!shape.rasterOverridesEnabled) {

			statusBar()->showMessage("Enable Raster overrides to use Trace Bitmap.", 2500);

			return;

		}



		QImage src = loadImageFromHref(shape.href);

		src = applyImageCropIfEnabled(std::move(src), shape);

		if (src.isNull()) {

			statusBar()->showMessage("Trace Bitmap: failed to load image.", 2500);

			return;

		}



		const QRectF r = shape.rect.normalized();

		if (r.width() <= 0.0 || r.height() <= 0.0) {

			statusBar()->showMessage("Trace Bitmap: image has non-positive bounds.", 2500);

			return;

		}



		// Resample based on DPI so trace detail matches raster workflow.

		QImage img = src.convertToFormat(QImage::Format_ARGB32);

		const int dpi = std::clamp(shape.rasterDpiOverride, 50, 20000);

		const double pxSizeMm = 25.4 / double(dpi);

		const double mmPerSvgUnit = (lastGcodeSettings_.mmPerSvgUnit > 1e-12) ? lastGcodeSettings_.mmPerSvgUnit : 1.0;

		const double pxSizeSvg = pxSizeMm / mmPerSvgUnit;

		int targetW = std::max(1, int(std::lround(r.width() / pxSizeSvg)));

		int targetH = std::max(1, int(std::lround(r.height() / pxSizeSvg)));

		// Cap to keep tracing responsive.

		constexpr int kMaxDim = 1200;

		if (std::max(targetW, targetH) > kMaxDim) {

			const double s = double(kMaxDim) / double(std::max(targetW, targetH));

			targetW = std::max(1, int(std::lround(double(targetW) * s)));

			targetH = std::max(1, int(std::lround(double(targetH) * s)));

		}

		if (img.width() != targetW || img.height() != targetH) {

			img = img.scaled(targetW, targetH, Qt::IgnoreAspectRatio, Qt::FastTransformation);

		}

		if (img.isNull() || img.width() <= 1 || img.height() <= 1) {

			statusBar()->showMessage("Trace Bitmap: image too small after resample.", 2500);

			return;

		}



		if (shape.hasClipPath && !shape.clipPath.isEmpty()) {

			img = laserapp::applyClipPathMask(std::move(img), shape.clipPath, r);

		}



		laserapp::RasterToneSettings tone;

		tone.enabled = shape.rasterToneEnabled;

		tone.black = shape.rasterToneBlack;

		tone.white = shape.rasterToneWhite;

		tone.gamma100 = shape.rasterToneGamma100;

		img = laserapp::applyRasterPreprocess(std::move(img), shape.rasterAutoLevelOverride, 

			shape.rasterBrightnessOverride, shape.rasterContrastOverride, 

			shape.rasterSharpenOverride, shape.rasterDespeckleOverride, tone);



		laserapp::RasterThresholdSettings ts;

		ts.enabled = true;

		ts.autoThreshold = shape.rasterThresholdEnabled ? shape.rasterThresholdAuto : true;

		ts.threshold = shape.rasterThresholdEnabled ? shape.rasterThresholdValue : 128;

		img = laserapp::applyBinaryThreshold(std::move(img), ts, /*invertForDecision=*/shape.rasterInvertOverride, nullptr);



		const QPainterPath rawTraced = laserapp::traceBinaryMaskToPath(img, r);

		if (rawTraced.isEmpty()) {

			statusBar()->showMessage("Trace Bitmap: no geometry produced.", 2500);

			return;

		}

		// Apply Potrace-style cubic Bezier curve fitting to smooth the polylines.
		QPainterPath traced;
		{
			// Extract subpath polygons from the raw polyline path.
			const QList<QPolygonF> subpolys = rawTraced.toSubpathPolygons();
			laserapp::CurveFitOptions cfOpts;
			cfOpts.alphaMax = 1.0;
			cfOpts.optimizeCurves = true;
			cfOpts.optTolerance = 0.2;
			for (const QPolygonF &poly : subpolys) {
				if (poly.size() < 4) continue;
				traced.addPath(laserapp::fitCurvesToPolygon(poly, cfOpts));
			}
		}

		if (traced.isEmpty()) {

			statusBar()->showMessage("Trace Bitmap: no geometry produced.", 2500);

			return;

		}



		const laserapp::SvgDocument before = *structuredDoc_;

		laserapp::SvgDocument after = *structuredDoc_;

		laserapp::SvgShape ns;

		ns.type = laserapp::SvgShapeType::Path;

		ns.id.clear();

		ns.style = laserapp::SvgStyle();

		ns.style.fillNone = true;

		ns.style.strokeWidth = 1.0;

		ns.layerIndex = shape.layerIndex;

		ns.groupId = 0;

		ns.outputEnabled = true;

		ns.translate = shape.translate;

		ns.transform = shape.transform;

		ns.path = traced;

		after.shapes.push_back(ns);



		pendingReselectIndices_ = QVector<int>{int(after.shapes.size() - 1)};

		undoStack_.push(new ReplaceDocumentCommand(this, "Trace Bitmap", before, after));

	}

void MainWindow::traceSelectedImageAlphaOutline() {
	if (!structuredDoc_.has_value() || !preview_ || !preview_->isStructuredMode()) {
		statusBar()->showMessage("Alpha Outline requires structured edit (simple SVG).", 2500);
		return;
	}

	const int idx = selectedImageShapeIndex();
	if (idx < 0 || idx >= structuredDoc_->shapes.size()) {
		statusBar()->showMessage("Select exactly one image to outline.", 2500);
		return;
	}

	auto &shape = structuredDoc_->shapes[idx];
	if (shape.type != laserapp::SvgShapeType::Image) {
		statusBar()->showMessage("Selected shape is not an image.", 2500);
		return;
	}

	QImage src = loadImageFromHref(shape.href);
	src = applyImageCropIfEnabled(std::move(src), shape);
	if (src.isNull()) {
		statusBar()->showMessage("Alpha Outline: failed to load image.", 2500);
		return;
	}

	const QRectF r = shape.rect.normalized();
	if (r.width() <= 0.0 || r.height() <= 0.0) {
		statusBar()->showMessage("Alpha Outline: image has non-positive bounds.", 2500);
		return;
	}

	QImage img = src.convertToFormat(QImage::Format_ARGB32);

	// Scale to a reasonable resolution for tracing
	constexpr int kMaxDim = 1200;
	int targetW = img.width();
	int targetH = img.height();
	if (std::max(targetW, targetH) > kMaxDim) {
		const double s = double(kMaxDim) / double(std::max(targetW, targetH));
		targetW = std::max(1, int(std::lround(double(targetW) * s)));
		targetH = std::max(1, int(std::lround(double(targetH) * s)));
	}
	if (img.width() != targetW || img.height() != targetH) {
		img = img.scaled(targetW, targetH, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
	}
	if (img.isNull() || img.width() <= 1 || img.height() <= 1) {
		statusBar()->showMessage("Alpha Outline: image too small.", 2500);
		return;
	}

	if (shape.hasClipPath && !shape.clipPath.isEmpty()) {
		img = laserapp::applyClipPathMask(std::move(img), shape.clipPath, r);
	}

	// Trace purely by alpha channel — any non-transparent pixel is "on"
	const QPainterPath rawTraced = laserapp::traceAlphaOutlinePath(img, r);
	if (rawTraced.isEmpty()) {
		statusBar()->showMessage("Alpha Outline: no opaque regions found.", 2500);
		return;
	}

	// Apply Potrace-style cubic Bezier curve fitting to smooth the polylines.
	QPainterPath traced;
	{
		const QList<QPolygonF> subpolys = rawTraced.toSubpathPolygons();
		laserapp::CurveFitOptions cfOpts;
		cfOpts.alphaMax = 1.0;
		cfOpts.optimizeCurves = true;
		cfOpts.optTolerance = 0.2;
		for (const QPolygonF &poly : subpolys) {
			if (poly.size() < 4) continue;
			traced.addPath(laserapp::fitCurvesToPolygon(poly, cfOpts));
		}
	}

	if (traced.isEmpty()) {
		statusBar()->showMessage("Alpha Outline: no geometry produced.", 2500);
		return;
	}

	const laserapp::SvgDocument before = *structuredDoc_;
	laserapp::SvgDocument after = *structuredDoc_;
	laserapp::SvgShape ns;
	ns.type = laserapp::SvgShapeType::Path;
	ns.id.clear();
	ns.style = laserapp::SvgStyle();
	ns.style.fillNone = true;
	ns.style.strokeWidth = 1.0;
	ns.layerIndex = shape.layerIndex;
	ns.groupId = 0;
	ns.outputEnabled = true;
	ns.translate = shape.translate;
	ns.transform = shape.transform;
	ns.path = traced;
	after.shapes.push_back(ns);

	pendingReselectIndices_ = QVector<int>{int(after.shapes.size() - 1)};
	undoStack_.push(new ReplaceDocumentCommand(this, "Alpha Outline", before, after));
}