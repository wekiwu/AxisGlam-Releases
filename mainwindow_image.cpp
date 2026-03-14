// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "mainwindow.h"
#include "raster_toolchain.h"
#include <QImage>
#include <QStatusBar>
#include <cmath>
#include <algorithm>
#include "potrace_curve_fit.h"
#include "main_parts/offset_helpers.h"

void MainWindow::traceSelectedImageBitmapQuick() {

		if (!structuredDoc_.has_value() || !preview_ || !preview_->isStructuredMode()) {

			statusBar()->showMessage("Trace requires structured edit (simple SVG).", 5000);

			return;

		}

		const int idx = selectedImageShapeIndex();

		if (idx < 0 || idx >= structuredDoc_->shapes.size()) {

			statusBar()->showMessage("Select exactly one image to trace.", 5000);

			return;

		}

		auto &shape = structuredDoc_->shapes[idx];

		if (shape.type != laserapp::SvgShapeType::Image) {

			statusBar()->showMessage("Selected shape is not an image.", 5000);

			return;

		}

		if (!shape.rasterOverridesEnabled) {

			statusBar()->showMessage("Trace Bitmap requires Raster Overrides. Enable Raster Overrides in the Image tools panel, then retry.", 6000);

			return;

		}



		QImage src = loadImageFromHref(shape.href);

		src = applyImageCropIfEnabled(std::move(src), shape);

		if (src.isNull()) {

			statusBar()->showMessage("Trace Bitmap: failed to load image.", 5000);

			return;

		}



		const QRectF r = shape.rect.normalized();

		if (r.width() <= 0.0 || r.height() <= 0.0) {

			statusBar()->showMessage("Trace Bitmap: image has non-positive bounds.", 5000);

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

			statusBar()->showMessage("Trace Bitmap: image too small after resample.", 5000);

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

			statusBar()->showMessage("Trace Bitmap: no geometry produced.", 5000);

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

			statusBar()->showMessage("Trace Bitmap: no geometry produced.", 5000);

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
		statusBar()->showMessage("Alpha Outline requires structured edit (simple SVG).", 5000);
		return;
	}

	const int idx = selectedImageShapeIndex();
	if (idx < 0 || idx >= structuredDoc_->shapes.size()) {
		statusBar()->showMessage("Select exactly one image to outline.", 5000);
		return;
	}

	auto &shape = structuredDoc_->shapes[idx];
	if (shape.type != laserapp::SvgShapeType::Image) {
		statusBar()->showMessage("Selected shape is not an image.", 5000);
		return;
	}

	QImage src = loadImageFromHref(shape.href);
	src = applyImageCropIfEnabled(std::move(src), shape);
	if (src.isNull()) {
		statusBar()->showMessage("Alpha Outline: failed to load image.", 5000);
		return;
	}

	// shape.rect is always the FULL uncropped display rect.
	// When the image is cropped, compute the display rect for the cropped portion.
	QRectF r = shape.rect.normalized();
	if (shape.cropEnabled && shape.cropRect01.isValid() &&
		shape.cropRect01.width() > 1e-9 && shape.cropRect01.height() > 1e-9) {
		const QRectF cr = shape.cropRect01;
		r = QRectF(r.x() + cr.x() * r.width(),
				   r.y() + cr.y() * r.height(),
				   cr.width() * r.width(),
				   cr.height() * r.height());
	}
	if (r.width() <= 0.0 || r.height() <= 0.0) {
		statusBar()->showMessage("Alpha Outline: image has non-positive bounds.", 5000);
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
		statusBar()->showMessage("Alpha Outline: image too small.", 5000);
		return;
	}

	if (shape.hasClipPath && !shape.clipPath.isEmpty()) {
		img = laserapp::applyClipPathMask(std::move(img), shape.clipPath, r);
	}

	// Trace purely by alpha channel — any non-transparent pixel is "on"
	const QPainterPath rawTraced = laserapp::traceAlphaOutlinePath(img, r);
	if (rawTraced.isEmpty()) {
		statusBar()->showMessage("Alpha Outline: no opaque regions found.", 5000);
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
		statusBar()->showMessage("Alpha Outline: no geometry produced.", 5000);
		return;
	}

	// Apply a small outward offset so the cut outline is slightly bigger than the design.
	constexpr double kOutlineOffsetMm = 0.5;
	{
		const QList<QPolygonF> subpolys = traced.toSubpathPolygons();
		QVector<QPolygonF> closedPolys;
		closedPolys.reserve(subpolys.size());
		for (const QPolygonF &p : subpolys) {
			if (p.size() >= 3) closedPolys.push_back(p);
		}
		if (!closedPolys.isEmpty()) {
			QPainterPath offsetResult = main_parts::offset_helpers::computeOffsetFromClosedPolygons(
				closedPolys, kOutlineOffsetMm, CornerStyle::Round,
				2.0, 0.05, Qt::WindingFill);
			if (!offsetResult.isEmpty()) {
				traced = offsetResult;
			}
		}
	}

	const laserapp::SvgDocument before = *structuredDoc_;
	laserapp::SvgDocument after = *structuredDoc_;

	// Set up layer separation: outline on a Cut layer, source image on an Engrave layer.
	// Find or create an Engrave layer for the source image.
	int engraveLayerIdx = -1;
	for (int i = 0; i < after.layers.size(); ++i) {
		if (after.layers[i].opType == laserapp::LayerOperationType::Engrave) {
			engraveLayerIdx = i;
			break;
		}
	}
	if (engraveLayerIdx < 0) {
		laserapp::SvgLayer engraveLayer;
		engraveLayer.name = QStringLiteral("Engrave");
		engraveLayer.opType = laserapp::LayerOperationType::Engrave;
		engraveLayer.color = nextLayerColor(after.layers.size());
		engraveLayer.powerS = 750; // 75%
		engraveLayer.feedRateMmPerMin = 1000.0;
		engraveLayerIdx = after.layers.size();
		after.layers.push_back(engraveLayer);
	}

	// Find or create a Cut layer for the outline.
	int cutLayerIdx = -1;
	for (int i = 0; i < after.layers.size(); ++i) {
		if (after.layers[i].opType == laserapp::LayerOperationType::Cut) {
			cutLayerIdx = i;
			break;
		}
	}
	if (cutLayerIdx < 0) {
		laserapp::SvgLayer cutLayer;
		cutLayer.name = QStringLiteral("Cut");
		cutLayer.opType = laserapp::LayerOperationType::Cut;
		cutLayer.color = nextLayerColor(after.layers.size());
		cutLayer.powerS = 1000; // 100%
		cutLayer.feedRateMmPerMin = 800.0;
		cutLayerIdx = after.layers.size();
		after.layers.push_back(cutLayer);
	}

	// Move the source image to the Engrave layer (so it gets engraved, not cut).
	after.shapes[idx].layerIndex = engraveLayerIdx;

	laserapp::SvgShape ns;
	ns.type = laserapp::SvgShapeType::Path;
	ns.id.clear();
	ns.style = laserapp::SvgStyle();
	ns.style.fillNone = true;
	ns.style.strokeWidth = 1.0;
	ns.style.stroke = after.layers[cutLayerIdx].color;
	ns.layerIndex = cutLayerIdx;
	ns.groupId = 0;
	ns.outputEnabled = true;
	ns.translate = shape.translate;
	ns.transform = shape.transform;
	ns.path = traced;
	after.shapes.push_back(ns);

	pendingReselectIndices_ = QVector<int>{int(after.shapes.size() - 1)};
	undoStack_.push(new ReplaceDocumentCommand(this, "Alpha Outline", before, after));
}