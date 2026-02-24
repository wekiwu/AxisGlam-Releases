#include "pch.h"
#include "gcode_raster_export.h"
#include <QtCore/QBuffer>
#include <QtCore/QUrl>
#include <QtGui/QImage>
#include <QtGui/QImageReader>
#include <QtCore/QRect>
#include <QtCore/QFileInfo>
#include "data_uri_utils.h"
#include "raster_toolchain.h"
#include <algorithm>
#include <cmath>
#include <limits>

namespace laserapp {

static QImage loadImageFromHref(const QString &hrefRaw) {
	const QString href = hrefRaw.trimmed();
	if (href.isEmpty()) {
		return QImage();
	}
	if (href.startsWith("data:", Qt::CaseInsensitive)) {
		return decodeImageFromDataHref(href);
	}

	QUrl url(href);
	QString localPath;
	if (url.isValid() && url.isLocalFile()) {
		localPath = url.toLocalFile();
	} else {
		// Try to treat as a plain local path.
		localPath = href;
	}
	if (localPath.isEmpty() || !QFileInfo::exists(localPath)) {
		return QImage();
	}

	QImageReader reader(localPath);
	reader.setAutoTransform(true);
	return reader.read();
}

static QRect cropRectPixels01(const QSize &sz, const QRectF &crop01In) {
	const int w = sz.width();
	const int h = sz.height();
	if (w <= 0 || h <= 0) {
		return QRect();
	}
	QRectF r = crop01In.normalized();
	const double x0 = std::clamp(r.x(), 0.0, 1.0);
	const double y0 = std::clamp(r.y(), 0.0, 1.0);
	const double x1 = std::clamp(r.x() + r.width(), 0.0, 1.0);
	const double y1 = std::clamp(r.y() + r.height(), 0.0, 1.0);
	if (x1 <= x0 + 1e-12 || y1 <= y0 + 1e-12) {
		return QRect();
	}
	const int ix0 = std::clamp(int(std::floor(x0 * double(w))), 0, w - 1);
	const int iy0 = std::clamp(int(std::floor(y0 * double(h))), 0, h - 1);
	const int ix1 = std::clamp(int(std::ceil(x1 * double(w))), ix0 + 1, w);
	const int iy1 = std::clamp(int(std::ceil(y1 * double(h))), iy0 + 1, h);
	return QRect(ix0, iy0, ix1 - ix0, iy1 - iy0);
}

static QImage applyImageCropIfEnabled(QImage img, const SvgShape &shape) {
	if (shape.type != SvgShapeType::Image) {
		return img;
	}
	if (!shape.cropEnabled) {
		return img;
	}
	if (img.isNull() || img.width() <= 0 || img.height() <= 0) {
		return img;
	}
	const QRect px = cropRectPixels01(img.size(), shape.cropRect01);
	if (!px.isValid() || px.width() <= 0 || px.height() <= 0) {
		return img;
	}
	if (px == QRect(0, 0, img.width(), img.height())) {
		return img;
	}
	return img.copy(px);
}

QPointF mapImageLocalToSvgScene(const SvgShape &shape, const QPointF &pLocal) {
	// For images, shape.rect is already in scene coordinates (applyTransformToShape
	// applies t.mapRect to rect), so pLocal is already in scene space. We only need
	// to add translate, NOT apply shape.transform again (which would double-transform).
	// The transform is still stored for other purposes, but for images with rect-based
	// coordinates, the rect already encodes the transform.
	QPointF p = pLocal + shape.translate;
	return p;
}

static bool hueInRangeDeg(int h, int start, int end) {
	start = (start % 360 + 360) % 360;
	end = (end % 360 + 360) % 360;
	h = (h % 360 + 360) % 360;
	if (start <= end) {
		return h >= start && h <= end;
	}
	// Wrapping range (e.g. 330..20)
	return h >= start || h <= end;
}

static int circularDistanceDeg(int a, int b) {
	a = (a % 360 + 360) % 360;
	b = (b % 360 + 360) % 360;
	const int d = std::abs(a - b);
	return std::min(d, 360 - d);
}

static double hueBandWeight01(const QRgb px, int startDeg, int endDeg, int overlapDeg, double neutralW) {
	const int a = qAlpha(px);
	if (a <= 0) {
		return 0.0;
	}
	QColor c = QColor::fromRgba(px);
	int hh = -1, ss = 0, vv = 0, aa = 0;
	c.getHsv(&hh, &ss, &vv, &aa);
	// Treat very low saturation as "neutral" (no defined hue).
	if (hh < 0 || ss < 16) {
		return std::clamp(neutralW, 0.0, 1.0);
	}
	if (hueInRangeDeg(hh, startDeg, endDeg)) {
		return 1.0;
	}
	if (overlapDeg > 0) {
		const int d = std::min(circularDistanceDeg(hh, startDeg), circularDistanceDeg(hh, endDeg));
		if (d <= overlapDeg) {
			return std::clamp(1.0 - (double(d) / double(overlapDeg)), 0.0, 1.0);
		}
	}
	return 0.0;
}
void emitImageRasterLaser(QStringList &lines,
						const SvgShape &shape,
						const ViewBox &vb,
						const GcodeSettings &s,
						double rapid,
						double feed,
						int maxPowerS,
						bool useM4,
						bool bidirectional,
						bool absolute,
						QPointF &curMm,
						double &curZ,
						QStringList &warnings) {
	if (maxPowerS <= 0) {
		warnings.push_back("Image layer powerS is <= 0; skipping image engraving.");
		return;
	}
	
	// Safety check for href
	if (shape.href.isEmpty()) {
		warnings.push_back("Image href is empty; skipping image engraving.");
		return;
	}
	
	QImage src;
	try {
		src = loadImageFromHref(shape.href);
	} catch (...) {
		warnings.push_back("Exception while loading image for engraving.");
		return;
	}
	
	if (src.isNull()) {
		warnings.push_back(QString("Failed to load image href for engraving: %1").arg(shape.href.left(100)));
		return;
	}
	
	QImage img = src.convertToFormat(QImage::Format_ARGB32);
	if (img.isNull()) {
		warnings.push_back("Failed to convert image to ARGB32 format.");
		return;
	}
	img = applyImageCropIfEnabled(std::move(img), shape);
	if (img.width() <= 0 || img.height() <= 0) {
		return;
	}

	// Map pixel grid to the SVG rect.
	// shape.rect is always the full uncropped display rect.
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
		warnings.push_back("Image has non-positive width/height in SVG; skipping.");
		return;
	}

	// Heuristic: if the SVG has no viewBox and units look like px (mmPerSvgUnit=1) but
	// the image is far larger than the machine bed, treat SVG units as px @ 96 DPI.
	GcodeSettings sLocal = s;
	bool assumedPxUnits = false;
	if (!vb.valid && std::abs(s.mmPerSvgUnit - 1.0) < 1e-6) {
		const double cw = std::max(1.0, s.canvasWidthMm);
		const double ch = std::max(1.0, s.canvasHeightMm);
		const double wMm = r.width() * s.mmPerSvgUnit;
		const double hMm = r.height() * s.mmPerSvgUnit;
		const double mmPerPx = 25.4 / 96.0;
		const double wMmPx = r.width() * mmPerPx;
		const double hMmPx = r.height() * mmPerPx;
		const bool tooLarge = (wMm > cw * 1.5) || (hMm > ch * 1.5);
		const bool fitsPx = (wMmPx <= cw * 1.5) && (hMmPx <= ch * 1.5);
		if (tooLarge && fitsPx) {
			sLocal.mmPerSvgUnit = mmPerPx;
			assumedPxUnits = true;
			warnings.push_back("Image units appear to be pixels; assuming 96 DPI (1 px = 0.2646 mm).");
		}
	}
	const GcodeSettings &gs = assumedPxUnits ? sLocal : s;
	ViewBox vbUse = vb;
	if (!vbUse.valid && gs.invertY) {
		const double unit = std::max(1e-9, gs.mmPerSvgUnit);
		vbUse.valid = true;
		vbUse.minX = 0.0;
		vbUse.minY = 0.0;
		vbUse.width = std::max(0.0, gs.canvasWidthMm / unit);
		vbUse.height = std::max(0.0, gs.canvasHeightMm / unit);
	}

	// Clip the image raster area to the workspace.  Images positioned partially
	// or fully outside the canvas (e.g. at negative SVG coords) would generate
	// G-code moves that exceed machine limits.  Crop to the valid region.
	{
		const QRectF sceneRect(r.topLeft() + shape.translate, r.size());
		const double mmUnit = std::max(1e-9, gs.mmPerSvgUnit);
		const QRectF workspaceSvg = vbUse.valid
			? QRectF(vbUse.minX, vbUse.minY, vbUse.width, vbUse.height)
			: QRectF(0, 0, gs.canvasWidthMm / mmUnit, gs.canvasHeightMm / mmUnit);
		const QRectF clippedScene = sceneRect.intersected(workspaceSvg);
		if (clippedScene.width() < 1e-6 || clippedScene.height() < 1e-6) {
			warnings.push_back("Image is entirely outside the workspace; skipping raster engraving.");
			return;
		}
		if (clippedScene != sceneRect) {
			const QRectF clippedLocal(clippedScene.topLeft() - shape.translate, clippedScene.size());
			const double fx0 = std::clamp((clippedLocal.left() - r.left()) / r.width(), 0.0, 1.0);
			const double fy0 = std::clamp((clippedLocal.top() - r.top()) / r.height(), 0.0, 1.0);
			const double fx1 = std::clamp((clippedLocal.right() - r.left()) / r.width(), 0.0, 1.0);
			const double fy1 = std::clamp((clippedLocal.bottom() - r.top()) / r.height(), 0.0, 1.0);
			int px0 = int(std::floor(fx0 * img.width()));
			int py0 = int(std::floor(fy0 * img.height()));
			int px1 = int(std::ceil(fx1 * img.width()));
			int py1 = int(std::ceil(fy1 * img.height()));
			px0 = std::clamp(px0, 0, img.width());
			py0 = std::clamp(py0, 0, img.height());
			px1 = std::clamp(px1, std::min(px0 + 1, img.width()), img.width());
			py1 = std::clamp(py1, std::min(py0 + 1, img.height()), img.height());
			if (px1 - px0 <= 0 || py1 - py0 <= 0) {
				return;
			}
			img = img.copy(px0, py0, px1 - px0, py1 - py0);
			if (img.isNull() || img.width() <= 0 || img.height() <= 0) {
				return;
			}
			r = clippedLocal;
			warnings.push_back("Image extends outside canvas; raster area clipped to workspace.");
		}
	}

	// Resample to requested raster DPI to control scanline density.
	const int dpi = std::clamp(gs.rasterDpi, 50, 20000);
	const double pxSizeMm = 25.4 / double(dpi);
	const double pxSizeSvg = (gs.mmPerSvgUnit > 0.0) ? (pxSizeMm / gs.mmPerSvgUnit) : pxSizeMm;
	const int targetW = std::max(1, int(std::lround(r.width() / pxSizeSvg)));
	const int targetH = std::max(1, int(std::lround(r.height() / pxSizeSvg)));
	if (targetW != img.width() || targetH != img.height()) {
		img = img.scaled(targetW, targetH, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
		if (img.isNull() || img.width() <= 0 || img.height() <= 0) {
			warnings.push_back("Image resample failed; skipping image engraving.");
			return;
		}
	}

	// Apply optional hue-band filtering (match preview behavior), by scaling alpha.
	if (shape.hueBandEnabled) {
		const int start = std::clamp(shape.hueStartDeg, 0, 359);
		const int end = std::clamp(shape.hueEndDeg, 0, 359);
		const int overlap = std::clamp(shape.hueOverlapDeg, 0, 180);
		const double neutralW = std::clamp(shape.hueNeutralAlpha, 0, 255) / 255.0;
		for (int y = 0; y < img.height(); ++y) {
			QRgb *row = reinterpret_cast<QRgb *>(img.scanLine(y));
			for (int x = 0; x < img.width(); ++x) {
				const QRgb px = row[x];
				const int a = qAlpha(px);
				if (a == 0) {
					continue;
				}
				const double wgt = hueBandWeight01(px, start, end, overlap, neutralW);
				const int na = int(std::round(double(a) * wgt));
				row[x] = qRgba(qRed(px), qGreen(px), qBlue(px), na);
			}
		}
	}

	// Apply optional clip-path (match preview behavior) by masking alpha.
	if (shape.hasClipPath && !shape.clipPath.isEmpty()) {
		img = applyClipPathMask(std::move(img), shape.clipPath, r);
	}

	// Preprocess: optional brightness/sharpen/autolevel/contrast/despeckle and optional tone/levels; then optional threshold.
	RasterToneSettings tone;
	tone.enabled = gs.rasterToneEnabled;
	tone.black = gs.rasterToneBlack;
	tone.white = gs.rasterToneWhite;
	tone.gamma100 = gs.rasterToneGamma100;
	img = applyRasterPreprocess(std::move(img), gs.rasterAutoLevel, gs.rasterBrightness, gs.rasterContrast, gs.rasterSharpen, gs.rasterDespeckle, tone);
	if (gs.rasterThresholdEnabled) {
		RasterThresholdSettings ts;
		ts.enabled = true;
		ts.autoThreshold = gs.rasterThresholdAuto;
		ts.threshold = gs.rasterThresholdValue;
		img = applyBinaryThreshold(std::move(img), ts, /*invertForDecision=*/gs.rasterInvert, nullptr);
	}

	const double dx = r.width() / img.width();
	const double dy = r.height() / img.height();
	const double overscanSvg = (gs.mmPerSvgUnit > 0.0) ? std::max(0.0, gs.rasterOverScanMm / gs.mmPerSvgUnit) : 0.0;

	// Reduce command count by quantizing power.
	const int levels = std::clamp(gs.rasterPowerLevels, 2, 256);
	const int powerStep = std::max(1, maxPowerS / levels);
	const int minPowerS = std::clamp(gs.rasterMinPowerS, 0, maxPowerS);
	auto quantizePowerWithInvert = [&](int gray0to255, bool invertFlag) {
		const int g = std::clamp(gray0to255, 0, 255);
		const int burn = invertFlag ? g : (255 - g);
		int sRaw = minPowerS + ((burn * (maxPowerS - minPowerS) + 127) / 255);
		sRaw = std::clamp(sRaw, 0, maxPowerS);
		int q = ((sRaw + powerStep / 2) / powerStep) * powerStep;
		return std::clamp(q, 0, maxPowerS);
	};
	auto quantizePower = [&](int gray0to255) {
		return quantizePowerWithInvert(gray0to255, gs.rasterInvert);
	};

	// Convert alpha into a burn-scaling mask (so hue-band overlaps produce real power gradients).
	auto grayWithMask = [&](const QRgb px) -> int {
		const int a = qAlpha(px);
		if (a <= 0) {
			return 255;
		}
		const double m = std::clamp(double(a) / 255.0, 0.0, 1.0);
		const int g = qGray(px);
		if (gs.rasterInvert) {
			return std::clamp(int(std::lround(double(g) * m)), 0, 255);
		}
		// Default: treat alpha as blending toward white (no burn).
		return std::clamp(int(std::lround(255.0 - (255.0 - double(g)) * m)), 0, 255);
	};
	auto grayWithMaskForInvert = [&](const QRgb px, bool invertFlag) -> int {
		const int a = qAlpha(px);
		if (a <= 0) {
			return 255;
		}
		const double m = std::clamp(double(a) / 255.0, 0.0, 1.0);
		const int g = qGray(px);
		if (invertFlag) {
			return std::clamp(int(std::lround(double(g) * m)), 0, 255);
		}
		return std::clamp(int(std::lround(255.0 - (255.0 - double(g)) * m)), 0, 255);
	};

	// Common emission for a raster pass (power grid => scanlines).
	// Optional clip parameters restrict emission to a sub-region (used by
	// Islands auto-split to emit per-component bounding boxes).
	auto emitRasterPass = [&](const QVector<QVector<int>> &passPower,
						const QString &passLabel,
						bool useZPass,
						double passDepthMm,
						int clipTop = 0, int clipBot = -1,
						int clipLeft = 0, int clipRight = -1,
						bool startLeftToRight = true,
						bool scanTopToBottom = true) {
		const int yStart = std::max(0, clipTop);
		const int yEnd = (clipBot < 0) ? img.height() : std::min(clipBot, img.height());
		const int xMin = std::max(0, clipLeft);
		const int xMax = (clipRight < 0) ? img.width() : std::min(clipRight, img.width());
		if (yStart >= yEnd || xMin >= xMax) return;

		lines.push_back(QString("; image raster %1x%2 @%3dpi mode=%4%5 into rect %6x%7")
				 .arg(img.width())
				 .arg(img.height())
				 .arg(std::clamp(gs.rasterDpi, 50, 20000))
				 .arg(int(gs.rasterMode))
				 .arg(passLabel)
				 .arg(fmt(r.width()))
				 .arg(fmt(r.height())));
		if (useZPass) {
			const double safeZ = std::max(0.0, gs.rasterHeightMapZSafeMm);
			appendMoveZ(lines, curZ, safeZ, rapid, absolute);
			appendCutZ(lines, curZ, -std::max(0.0, passDepthMm), feed, absolute);
		}
		lines.push_back(useM4 ? QString("M4 S0") : QString("M3 S0"));
		const double maxOnSec = std::max(0.0, gs.maxContinuousLaserOnSec);
		double onAccumSec = 0.0;

		// Blank-gap skip threshold in pixels.  When the scan strategy is not
		// Standard, blank runs wider than this trigger a G0 rapid instead of
		// a continuous G1 S0 feed move.
		const bool skipBlanks = (gs.rasterScanStrategy != RasterScanStrategy::Standard);
		const double pixelMm = dx * std::max(1e-9, gs.mmPerSvgUnit);
		const double imageWidthMm = r.width() * std::max(1e-9, gs.mmPerSvgUnit);
		const double effectiveGapMm = std::min(gs.rasterSkipBlankGapMm, imageWidthMm * 0.05);
		const double gapThreshPx = skipBlanks
			? std::max(1.0, effectiveGapMm / pixelMm) : 1e18;

		QVector<char> rowHasOn(yEnd - yStart, 0);
		for (int yy = yStart; yy < yEnd; ++yy) {
			for (int xx = xMin; xx < xMax; ++xx) {
				if (passPower[yy][xx] > 0) { rowHasOn[yy - yStart] = 1; break; }
			}
		}

		const int yFirst = scanTopToBottom ? yStart : (yEnd - 1);
		const int yLast  = scanTopToBottom ? yEnd : (yStart - 1);
		const int yStep  = scanTopToBottom ? 1 : -1;

		for (int y = yFirst; y != yLast; y += yStep) {
			if (!rowHasOn[y - yStart]) continue;
			const int rowIdx = scanTopToBottom ? (y - yStart) : (yEnd - 1 - y);
			const bool baseDir = bidirectional ? ((rowIdx % 2) == 0) : true;
			const bool leftToRight = startLeftToRight ? baseDir : !baseDir;
			const double yLocal = r.top() + (y + 0.5) * dy;
			// Compute leftmost/rightmost non-empty pixels for this row so we
			// only traverse the meaningful span.
			int leftMost = -1, rightMost = -1;
			for (int xi = xMin; xi < xMax; ++xi) {
				if (passPower[y][xi] > 0) {
					if (leftMost < 0) leftMost = xi;
					rightMost = xi;
				}
			}
			if (leftMost < 0) continue;

			// Determine scan segments for this row.  In Standard mode there
			// is one segment covering the full [leftMost..rightMost] span.
			// In SkipBlanks/Islands mode, contiguous non-blank groups are
			// found and merged when the gap between them is smaller than the
			// configured threshold.
			struct ScanSeg { int first, last; };
			QVector<ScanSeg> segments;
			if (skipBlanks) {
				int x = leftMost;
				while (x <= rightMost) {
					while (x <= rightMost && passPower[y][x] <= 0) ++x;
					if (x > rightMost) break;
					int segStart = x;
					while (x <= rightMost && passPower[y][x] > 0) ++x;
					int segEnd = x - 1;
					if (!segments.isEmpty() &&
						(segStart - segments.last().last - 1) < gapThreshPx) {
						segments.last().last = segEnd; // merge small gap
					} else {
						segments.push_back({segStart, segEnd});
					}
				}
			}
			if (segments.isEmpty()) {
				segments.push_back({leftMost, rightMost});
			}
			if (!leftToRight) {
				std::reverse(segments.begin(), segments.end());
			}

			// Emit each segment with its own overscan entry/exit.
			for (const ScanSeg &seg : segments) {
				const int segFirst = leftToRight ? seg.first : seg.last;
				const int segLast = leftToRight ? seg.last : seg.first;

				const double xStartBoundary = leftToRight
					? (r.left() + segFirst * dx) : (r.left() + (segFirst + 1) * dx);
				const double xEndBoundary = leftToRight
					? (r.left() + (segLast + 1) * dx) : (r.left() + segLast * dx);
				double xPre = xStartBoundary;
				double xPost = xEndBoundary;
				if (overscanSvg > 1e-9) {
					xPre = xStartBoundary + (leftToRight ? -overscanSvg : overscanSvg);
					xPost = xEndBoundary + (leftToRight ? overscanSvg : -overscanSvg);
				}
				QPointF startSvg = mapImageLocalToSvgScene(shape, QPointF(xPre, yLocal));
				QPointF startMm = svgToMachine(startSvg, vbUse, gs);
				appendMove(lines, curMm, startMm, rapid, absolute);
				onAccumSec = 0.0;
				if (overscanSvg > 1e-9) {
					QPointF entrySvg = mapImageLocalToSvgScene(shape, QPointF(xStartBoundary, yLocal));
					QPointF entryMm = svgToMachine(entrySvg, vbUse, gs);
					appendMove(lines, curMm, entryMm, rapid, absolute);
				}

				const int x0 = segFirst;
				const int xEndExclusive = leftToRight ? (segLast + 1) : (segLast - 1);
				const int step = leftToRight ? 1 : -1;

				int runPower = passPower[y][x0];
				int runLast = x0;
				for (int x = x0; x != xEndExclusive; x += step) {
					const int p = passPower[y][x];
					const bool isFirst = (x == x0);
					if (isFirst) {
						runPower = p;
						runLast = x;
						continue;
					}
					if (p == runPower) {
						runLast = x;
						continue;
					}

					// Emit previous run ending at the boundary after runLast.
					double xBoundary;
					if (leftToRight) {
						xBoundary = r.left() + (runLast + 1) * dx;
					} else {
						xBoundary = r.left() + (runLast) * dx;
					}
					QPointF endSvg = mapImageLocalToSvgScene(shape, QPointF(xBoundary, yLocal));
					QPointF endMm = svgToMachine(endSvg, vbUse, gs);
					if (runPower <= 0) {
						if (maxOnSec > 0.0) {
							onAccumSec = 0.0;
						}
						if (gs.rasterFastBlankTravel) {
							appendMove(lines, curMm, endMm, rapid, absolute);
						} else {
							appendCutLineWithS(lines, curMm, endMm, feed, 0, absolute);
						}
					} else {
						// Enforce optional max continuous on-time by splitting long segments.
						QPointF target = endMm;
						while (true) {
							const double segSec = segmentTimeSec(curMm, target, feed);
							if (maxOnSec <= 0.0) {
								appendCutLineWithS(lines, curMm, target, feed, runPower, absolute);
								break;
							}
							double remaining = maxOnSec - onAccumSec;
							if (remaining <= 1e-9) {
								enforceMaxLaserOnIfNeeded(lines, useM4, onAccumSec, maxOnSec);
								remaining = maxOnSec;
							}
							if (segSec <= remaining + 1e-9) {
								appendCutLineWithS(lines, curMm, target, feed, runPower, absolute);
								onAccumSec += segSec;
								break;
							}

							// Split at the time limit.
							const double t = (segSec > 1e-12) ? (remaining / segSec) : 1.0;
							const QPointF mid(curMm.x() + (target.x() - curMm.x()) * t,
										curMm.y() + (target.y() - curMm.y()) * t);
							appendCutLineWithS(lines, curMm, mid, feed, runPower, absolute);
							onAccumSec += remaining;
							enforceMaxLaserOnIfNeeded(lines, useM4, onAccumSec, maxOnSec);
							// Continue remaining portion to original target.
						}
					}

					runPower = p;
					runLast = x;
				}

				// Emit final run to the segment's last non-empty pixel boundary.
				// If the final run is blank (power=0), skip it -- the next
				// segment's G0 rapid or the overscan exit will reposition the head.
				if (runPower > 0) {
					double xBoundaryFinal;
					if (leftToRight) {
						xBoundaryFinal = r.left() + (segLast + 1) * dx;
					} else {
						xBoundaryFinal = r.left() + (segLast) * dx;
					}
					QPointF endSvg = mapImageLocalToSvgScene(shape, QPointF(xBoundaryFinal, yLocal));
					QPointF endMm = svgToMachine(endSvg, vbUse, gs);
					QPointF target = endMm;
					while (true) {
						const double segSec2 = segmentTimeSec(curMm, target, feed);
						if (maxOnSec <= 0.0) {
							appendCutLineWithS(lines, curMm, target, feed, runPower, absolute);
							break;
						}
						double remaining = maxOnSec - onAccumSec;
						if (remaining <= 1e-9) {
							enforceMaxLaserOnIfNeeded(lines, useM4, onAccumSec, maxOnSec);
							remaining = maxOnSec;
						}
						if (segSec2 <= remaining + 1e-9) {
							appendCutLineWithS(lines, curMm, target, feed, runPower, absolute);
							onAccumSec += segSec2;
							break;
						}
						const double t = (segSec2 > 1e-12) ? (remaining / segSec2) : 1.0;
						const QPointF mid(curMm.x() + (target.x() - curMm.x()) * t,
										curMm.y() + (target.y() - curMm.y()) * t);
						appendCutLineWithS(lines, curMm, mid, feed, runPower, absolute);
						onAccumSec += remaining;
						enforceMaxLaserOnIfNeeded(lines, useM4, onAccumSec, maxOnSec);
					}
				}
				if (overscanSvg > 1e-9) {
					QPointF postSvg = mapImageLocalToSvgScene(shape, QPointF(xPost, yLocal));
					QPointF postMm = svgToMachine(postSvg, vbUse, gs);
					appendMove(lines, curMm, postMm, rapid, absolute);
				}
			} // end segment loop
		}

		lines.push_back("M5");
		if (useZPass) {
			const double safeZ = std::max(0.0, gs.rasterHeightMapZSafeMm);
			appendMoveZ(lines, curZ, safeZ, rapid, absolute);
		}
	};

	// Precompute per-pixel power for grayscale or dithering modes.
	QVector<QVector<int>> power;
	power.resize(img.height());
	for (int y = 0; y < img.height(); ++y) {
		power[y].resize(img.width());
	}

	const RasterMode mode = gs.rasterMode;
	if (mode == RasterMode::HeightMapRelief) {
		const int steps = std::clamp(gs.rasterHeightMapSteps, 2, 64);
		const double depthMm = std::max(0.0, gs.rasterHeightMapDepthMm);
		const bool useZ = gs.rasterHeightMapUseZ && (depthMm > 0.0);
		// Compute per-pixel depth in [0..255].
		QVector<QVector<int>> depth;
		depth.resize(img.height());
		for (int y = 0; y < img.height(); ++y) {
			depth[y].resize(img.width());
			const QRgb *scanline = reinterpret_cast<const QRgb *>(img.constScanLine(y));
			for (int x = 0; x < img.width(); ++x) {
				const QRgb px = scanline[x];
				const int a = qAlpha(px);
				if (a <= 8) {
					depth[y][x] = 0;
					continue;
				}
				const int g = grayWithMask(px);
				const int d = gs.rasterInvert ? g : (255 - g);
				depth[y][x] = std::clamp(d, 0, 255);
			}
		}

		const int levels = std::clamp(gs.rasterPowerLevels, 2, 256);
		const int powerStep = std::max(1, maxPowerS / levels);
		auto quantizeS = [&](int sRaw) {
			int clamped = std::clamp(sRaw, 0, maxPowerS);
			int q = ((clamped + powerStep / 2) / powerStep) * powerStep;
			return std::clamp(q, 0, maxPowerS);
		};

		for (int pi = 1; pi <= steps; ++pi) {
			const double t01 = double(pi) / double(steps);
			const int thresh = std::clamp(int(std::lround(t01 * 255.0)), 0, 255);
			const int passPowerRaw = int(std::lround(double(gs.rasterMinPowerS) + (double(maxPowerS - gs.rasterMinPowerS) * t01)));
			const int passPower = quantizeS(passPowerRaw);
			if (passPower <= 0) {
				continue;
			}
			bool any = false;
			for (int y = 0; y < img.height(); ++y) {
				for (int x = 0; x < img.width(); ++x) {
					const int on = (depth[y][x] >= thresh) ? passPower : 0;
					power[y][x] = on;
					if (on > 0) any = true;
				}
			}
			if (!any) {
				continue;
			}
			const double passDepthMm = depthMm * t01;
			const QString passLabel = QString(" heightmap pass %1/%2 depth=%3mm power=%4")
										.arg(pi)
										.arg(steps)
										.arg(fmt(passDepthMm))
										.arg(passPower);
			emitRasterPass(power, passLabel, useZ, passDepthMm);
		}
		return;
	}

	if (mode == RasterMode::JarvisDither || mode == RasterMode::FloydSteinbergDither
		|| mode == RasterMode::AtkinsonDither || mode == RasterMode::SierraDither
		|| mode == RasterMode::StuckiDither || mode == RasterMode::BurkesDither
		|| mode == RasterMode::InvertDither) {
		struct DitherTap {
			int dx;
			int dy;
			double w;
		};
		auto runErrorDiffusion = [&](const QVector<DitherTap> &taps, double div, bool invertFlag) {
			int maxDy = 0;
			for (const auto &t : taps) maxDy = std::max(maxDy, t.dy);
			QVector<QVector<double>> err(maxDy + 1, QVector<double>(img.width(), 0.0));
			auto addErr = [&](int dy, int x, double e, double w) {
				if (dy < 0 || dy >= err.size()) return;
				if (x < 0 || x >= err[dy].size()) return;
				err[dy][x] += e * w;
			};
			for (int y = 0; y < img.height(); ++y) {
				const bool leftToRight = bidirectional ? ((y % 2) == 0) : true;
				const int dir = leftToRight ? 1 : -1;
				const QRgb *scanline = reinterpret_cast<const QRgb *>(img.constScanLine(y));
			for (int xi = 0; xi < img.width(); ++xi) {
					const int x = leftToRight ? xi : (img.width() - 1 - xi);
					const QRgb px = scanline[x];
					const int a = qAlpha(px);
					if (a <= 8) {
						power[y][x] = 0;
						continue;
					}
					double lum = double(grayWithMaskForInvert(px, invertFlag)) + err[0][x];
					lum = std::clamp(lum, 0.0, 255.0);
					const int outGray = (lum >= 128.0) ? 255 : 0;
					power[y][x] = quantizePowerWithInvert(outGray, invertFlag);
					const double e = lum - double(outGray);
					for (const auto &t : taps) {
						addErr(t.dy, x + dir * t.dx, e, t.w / div);
					}
				}
				// Roll error buffers forward.
				if (!err.isEmpty()) {
					err[0].fill(0.0);
					for (int i = 0; i + 1 < err.size(); ++i) {
						err[i].swap(err[i + 1]);
					}
					if (!err.isEmpty()) err.last().fill(0.0);
				}
			}
		};

		const bool invertFlag = (mode == RasterMode::InvertDither) ? !gs.rasterInvert : gs.rasterInvert;
		if (mode == RasterMode::JarvisDither) {
			const QVector<DitherTap> taps = {
				{1, 0, 7}, {2, 0, 5},
				{-2, 1, 3}, {-1, 1, 5}, {0, 1, 7}, {1, 1, 5}, {2, 1, 3},
				{-2, 2, 1}, {-1, 2, 3}, {0, 2, 5}, {1, 2, 3}, {2, 2, 1},
			};
			runErrorDiffusion(taps, 48.0, invertFlag);
		} else if (mode == RasterMode::FloydSteinbergDither || mode == RasterMode::InvertDither) {
			const QVector<DitherTap> taps = {
				{1, 0, 7},
				{-1, 1, 3}, {0, 1, 5}, {1, 1, 1},
			};
			runErrorDiffusion(taps, 16.0, invertFlag);
		} else if (mode == RasterMode::AtkinsonDither) {
			const QVector<DitherTap> taps = {
				{1, 0, 1}, {2, 0, 1},
				{-1, 1, 1}, {0, 1, 1}, {1, 1, 1},
				{0, 2, 1},
			};
			runErrorDiffusion(taps, 8.0, invertFlag);
		} else if (mode == RasterMode::SierraDither) {
			const QVector<DitherTap> taps = {
				{1, 0, 5}, {2, 0, 3},
				{-2, 1, 2}, {-1, 1, 4}, {0, 1, 5}, {1, 1, 4}, {2, 1, 2},
				{-1, 2, 2}, {0, 2, 3}, {1, 2, 2},
			};
			runErrorDiffusion(taps, 32.0, invertFlag);
		} else if (mode == RasterMode::StuckiDither) {
			const QVector<DitherTap> taps = {
				{1, 0, 8}, {2, 0, 4},
				{-2, 1, 2}, {-1, 1, 4}, {0, 1, 8}, {1, 1, 4}, {2, 1, 2},
				{-2, 2, 1}, {-1, 2, 2}, {0, 2, 4}, {1, 2, 2}, {2, 2, 1},
			};
			runErrorDiffusion(taps, 42.0, invertFlag);
		} else if (mode == RasterMode::BurkesDither) {
			const QVector<DitherTap> taps = {
				{1, 0, 8}, {2, 0, 4},
				{-2, 1, 2}, {-1, 1, 4}, {0, 1, 8}, {1, 1, 4}, {2, 1, 2},
			};
			runErrorDiffusion(taps, 32.0, invertFlag);
		}
	} else if (mode == RasterMode::Bayer4x4Halftone || mode == RasterMode::Bayer8x8Halftone || mode == RasterMode::DotScreenHalftone) {
		// Ordered dither (halftone) with a 4x4 Bayer matrix.
		// Values in [0..15]; threshold = (v + 0.5) / 16.
		static const int bayer4[4][4] = {
			{0, 8, 2, 10},
			{12, 4, 14, 6},
			{3, 11, 1, 9},
			{15, 7, 13, 5},
		};
		static const int bayer8[8][8] = {
			{0, 48, 12, 60, 3, 51, 15, 63},
			{32, 16, 44, 28, 35, 19, 47, 31},
			{8, 56, 4, 52, 11, 59, 7, 55},
			{40, 24, 36, 20, 43, 27, 39, 23},
			{2, 50, 14, 62, 1, 49, 13, 61},
			{34, 18, 46, 30, 33, 17, 45, 29},
			{10, 58, 6, 54, 9, 57, 5, 53},
			{42, 26, 38, 22, 41, 25, 37, 21},
		};
		const double dotMax = std::sqrt(2.0) * 3.5;
		for (int y = 0; y < img.height(); ++y) {
			const QRgb *scanline = reinterpret_cast<const QRgb *>(img.constScanLine(y));
			for (int x = 0; x < img.width(); ++x) {
				const QRgb px = scanline[x];
				const int a = qAlpha(px);
				if (a <= 8) {
					power[y][x] = 0;
					continue;
				}
				const int g = grayWithMask(px);
				const double lum = double(g) / 255.0;
				double t = 0.0;
				if (mode == RasterMode::Bayer8x8Halftone) {
					t = (double(bayer8[y & 7][x & 7]) + 0.5) / 64.0;
				} else if (mode == RasterMode::DotScreenHalftone) {
					const double dx = double((x & 7)) - 3.5;
					const double dy = double((y & 7)) - 3.5;
					const double dist = std::sqrt(dx * dx + dy * dy);
					t = std::clamp(dist / dotMax, 0.0, 1.0);
				} else {
					t = (double(bayer4[y & 3][x & 3]) + 0.5) / 16.0;
				}
				const int outGray = (lum >= t) ? 255 : 0;
				power[y][x] = quantizePower(outGray);
			}
		}
	} else if (mode == RasterMode::AdaptiveThreshold) {
		const int w = img.width();
		const int h = img.height();
		QVector<int> lum(w * h, 255);
		for (int y = 0; y < h; ++y) {
			const QRgb *scanline = reinterpret_cast<const QRgb *>(img.constScanLine(y));
			for (int x = 0; x < w; ++x) {
				lum[y * w + x] = grayWithMask(scanline[x]);
			}
		}
		QVector<qint64> integral((w + 1) * (h + 1), 0);
		for (int y = 1; y <= h; ++y) {
			qint64 rowSum = 0;
			for (int x = 1; x <= w; ++x) {
				rowSum += lum[(y - 1) * w + (x - 1)];
				integral[y * (w + 1) + x] = integral[(y - 1) * (w + 1) + x] + rowSum;
			}
		}
		const int radius = 7;
		const double bias = (double(std::clamp(gs.rasterThresholdValue, 0, 255)) - 128.0) / 2.0;
		for (int y = 0; y < h; ++y) {
			for (int x = 0; x < w; ++x) {
				const int x0 = std::max(0, x - radius);
				const int y0 = std::max(0, y - radius);
				const int x1 = std::min(w - 1, x + radius);
				const int y1 = std::min(h - 1, y + radius);
				const int ia = (y0) * (w + 1) + (x0);
				const int ib = (y0) * (w + 1) + (x1 + 1);
				const int ic = (y1 + 1) * (w + 1) + (x0);
				const int id = (y1 + 1) * (w + 1) + (x1 + 1);
				const qint64 sum = integral[id] - integral[ib] - integral[ic] + integral[ia];
				const int area = (x1 - x0 + 1) * (y1 - y0 + 1);
				const double mean = (area > 0) ? double(sum) / double(area) : 255.0;
				const double thr = std::clamp(mean + bias, 0.0, 255.0);
				const int g = lum[y * w + x];
				const int outGray = (double(g) >= thr) ? 255 : 0;
				power[y][x] = quantizePower(outGray);
			}
		}
	} else if (mode == RasterMode::EdgeDetect) {
		const int w = img.width();
		const int h = img.height();
		QVector<int> lum(w * h, 255);
		for (int y = 0; y < h; ++y) {
			const QRgb *scanline = reinterpret_cast<const QRgb *>(img.constScanLine(y));
			for (int x = 0; x < w; ++x) {
				lum[y * w + x] = grayWithMask(scanline[x]);
			}
		}
		const int thr = std::clamp(gs.rasterThresholdValue, 0, 255);
		for (int y = 0; y < h; ++y) {
			for (int x = 0; x < w; ++x) {
				if (x == 0 || y == 0 || x == w - 1 || y == h - 1) {
					power[y][x] = 0;
					continue;
				}
				const int p00 = lum[(y - 1) * w + (x - 1)];
				const int p10 = lum[(y - 1) * w + x];
				const int p20 = lum[(y - 1) * w + (x + 1)];
				const int p01 = lum[y * w + (x - 1)];
				const int p21 = lum[y * w + (x + 1)];
				const int p02 = lum[(y + 1) * w + (x - 1)];
				const int p12 = lum[(y + 1) * w + x];
				const int p22 = lum[(y + 1) * w + (x + 1)];
				const int gx = (p20 + 2 * p21 + p22) - (p00 + 2 * p01 + p02);
				const int gy = (p02 + 2 * p12 + p22) - (p00 + 2 * p10 + p20);
				const int mag = std::clamp(int(std::hypot(double(gx), double(gy)) / 4.0), 0, 255);
				const int outGray = (mag >= thr) ? 0 : 255;
				power[y][x] = quantizePower(outGray);
			}
		}
	} else if (mode == RasterMode::GrayscaleFixedPower) {
		const int thr = gs.rasterThresholdEnabled ? std::clamp(gs.rasterThresholdValue, 0, 255) : 128;
		for (int y = 0; y < img.height(); ++y) {
			const QRgb *scanline = reinterpret_cast<const QRgb *>(img.constScanLine(y));
			for (int x = 0; x < img.width(); ++x) {
				const QRgb px = scanline[x];
				const int a = qAlpha(px);
				if (a <= 8) {
					power[y][x] = 0;
					continue;
				}
				const int g = grayWithMask(px);
				const int outGray = (g >= thr) ? 255 : 0;
				power[y][x] = quantizePower(outGray);
			}
		}
	} else if (mode == RasterMode::NewsprintHalftone) {
		const int cellSize = 6;
		for (int y = 0; y < img.height(); ++y) {
			const QRgb *scanline = reinterpret_cast<const QRgb *>(img.constScanLine(y));
			for (int x = 0; x < img.width(); ++x) {
				const QRgb px = scanline[x];
				const int a = qAlpha(px);
				if (a <= 8) {
					power[y][x] = 0;
					continue;
				}
				const double lum = double(grayWithMask(px)) / 255.0;
				const int cx = x % cellSize;
				const int cy = y % cellSize;
				const double dx = double(cx) - double(cellSize - 1) / 2.0;
				const double dy = double(cy) - double(cellSize - 1) / 2.0;
				const double dist = std::sqrt(dx * dx + dy * dy);
				const double maxDist = double(cellSize) / 2.0 * std::sqrt(2.0);
				const double dotRadius = (1.0 - lum) * maxDist;
				const int outGray = (dist <= dotRadius) ? 0 : 255;
				power[y][x] = quantizePower(outGray);
			}
		}
	} else if (mode == RasterMode::CrossHatch) {
		const int w = img.width();
		const int h = img.height();
		QVector<int> lum(w * h, 255);
		for (int y = 0; y < h; ++y) {
			const QRgb *scanline = reinterpret_cast<const QRgb *>(img.constScanLine(y));
			for (int x = 0; x < w; ++x) {
				lum[y * w + x] = grayWithMask(scanline[x]);
			}
		}
		for (int y = 0; y < h; ++y) {
			for (int x = 0; x < w; ++x) {
				const int gray = lum[y * w + x];
				bool hatch = false;
				if (gray < 64 && ((x + y) % 3 == 0)) hatch = true;
				if (gray < 128 && ((x - y + 1000) % 4 == 0)) hatch = true;
				if (gray < 192 && (y % 5 == 0)) hatch = true;
				if (gray < 224 && (x % 6 == 0)) hatch = true;
				power[y][x] = quantizePower(hatch ? 0 : 255);
			}
		}
	} else if (mode == RasterMode::Posterize) {
		const int levels = std::clamp(gs.rasterPowerLevels, 2, 16);
		const double step = 255.0 / double(levels - 1);
		for (int y = 0; y < img.height(); ++y) {
			const QRgb *scanline = reinterpret_cast<const QRgb *>(img.constScanLine(y));
			for (int x = 0; x < img.width(); ++x) {
				const QRgb px = scanline[x];
				const int a = qAlpha(px);
				if (a <= 8) {
					power[y][x] = 0;
					continue;
				}
				const int gray = grayWithMask(px);
				const int level = int(std::round(double(gray) / 255.0 * double(levels - 1)));
				const int out = std::clamp(int(std::round(double(level) * step)), 0, 255);
				power[y][x] = quantizePower(out);
			}
		}
	} else if (mode == RasterMode::Sketch) {
		const int w = img.width();
		const int h = img.height();
		if (w < 3 || h < 3) {
			for (int y = 0; y < h; ++y)
				for (int x = 0; x < w; ++x)
					power[y][x] = 0;
		} else {
			QVector<int> lum(w * h, 255);
			for (int y = 0; y < h; ++y) {
				const QRgb *scanline = reinterpret_cast<const QRgb *>(img.constScanLine(y));
				for (int x = 0; x < w; ++x) {
					lum[y * w + x] = grayWithMask(scanline[x]);
				}
			}
			for (int y = 0; y < h; ++y) {
				for (int x = 0; x < w; ++x) {
					if (x == 0 || y == 0 || x == w - 1 || y == h - 1) {
						power[y][x] = 0;
						continue;
					}
					const int p00 = lum[(y - 1) * w + (x - 1)];
					const int p10 = lum[(y - 1) * w + x];
					const int p20 = lum[(y - 1) * w + (x + 1)];
					const int p01 = lum[y * w + (x - 1)];
					const int p11 = lum[y * w + x];
					const int p21 = lum[y * w + (x + 1)];
					const int p02 = lum[(y + 1) * w + (x - 1)];
					const int p12 = lum[(y + 1) * w + x];
					const int p22 = lum[(y + 1) * w + (x + 1)];
					const int gx = (p20 + 2 * p21 + p22) - (p00 + 2 * p01 + p02);
					const int gy = (p02 + 2 * p12 + p22) - (p00 + 2 * p10 + p20);
					int edge = std::clamp(int(std::hypot(double(gx), double(gy)) / 2.0), 0, 255);
					const int invOrig = 255 - p11;
					const int sketch = std::clamp(255 - std::max(edge, invOrig / 2), 0, 255);
					power[y][x] = quantizePower(sketch);
				}
			}
		}
	} else if (mode == RasterMode::LineArt) {
		// Pure black outlines on white (coloring book style)
		const int w = img.width();
		const int h = img.height();
		if (w < 3 || h < 3) {
			for (int y = 0; y < h; ++y)
				for (int x = 0; x < w; ++x)
					power[y][x] = 0;
		} else {
			QVector<int> lum(w * h, 255);
			for (int y = 0; y < h; ++y) {
				const QRgb *scanline = reinterpret_cast<const QRgb *>(img.constScanLine(y));
				for (int x = 0; x < w; ++x) {
					lum[y * w + x] = grayWithMask(scanline[x]);
				}
			}
			const int lowThreshold = 20;
			const int highThreshold = 50;
			for (int y = 0; y < h; ++y) {
				for (int x = 0; x < w; ++x) {
					if (x == 0 || y == 0 || x == w - 1 || y == h - 1) {
						power[y][x] = 0;
						continue;
					}
					const int p00 = lum[(y - 1) * w + (x - 1)];
					const int p10 = lum[(y - 1) * w + x];
					const int p20 = lum[(y - 1) * w + (x + 1)];
					const int p01 = lum[y * w + (x - 1)];
					const int p21 = lum[y * w + (x + 1)];
					const int p02 = lum[(y + 1) * w + (x - 1)];
					const int p12 = lum[(y + 1) * w + x];
					const int p22 = lum[(y + 1) * w + (x + 1)];
					const int gx = (p20 + 2 * p21 + p22) - (p00 + 2 * p01 + p02);
					const int gy = (p02 + 2 * p12 + p22) - (p00 + 2 * p10 + p20);
					const int mag = int(std::hypot(double(gx), double(gy)) / 4.0);
					const int out = (mag >= highThreshold) ? 0 : 
					               ((mag >= lowThreshold) ? 128 : 255);
					const int final = (out < 192) ? 0 : 255;
					power[y][x] = quantizePower(final);
				}
			}
		}
	} else if (mode == RasterMode::Cartoon) {
		// Bold outlines with flat posterized fills
		const int w = img.width();
		const int h = img.height();
		if (w < 3 || h < 3) {
			for (int y = 0; y < h; ++y)
				for (int x = 0; x < w; ++x)
					power[y][x] = 0;
		} else {
			QVector<int> lum(w * h, 255);
			for (int y = 0; y < h; ++y) {
				const QRgb *scanline = reinterpret_cast<const QRgb *>(img.constScanLine(y));
				for (int x = 0; x < w; ++x) {
					lum[y * w + x] = grayWithMask(scanline[x]);
				}
			}
			// Posterize to 4 levels
			const int levels = 4;
			const double step = 255.0 / double(levels - 1);
			QVector<int> poster(w * h, 255);
			for (int i = 0; i < w * h; ++i) {
				const int level = int(std::round(double(lum[i]) / 255.0 * double(levels - 1)));
				poster[i] = std::clamp(int(std::round(double(level) * step)), 0, 255);
			}
			const int edgeThreshold = 30;
			for (int y = 0; y < h; ++y) {
				for (int x = 0; x < w; ++x) {
					if (x == 0 || y == 0 || x == w - 1 || y == h - 1) {
						power[y][x] = quantizePower(poster[y * w + x]);
						continue;
					}
					const int p00 = lum[(y - 1) * w + (x - 1)];
					const int p10 = lum[(y - 1) * w + x];
					const int p20 = lum[(y - 1) * w + (x + 1)];
					const int p01 = lum[y * w + (x - 1)];
					const int p21 = lum[y * w + (x + 1)];
					const int p02 = lum[(y + 1) * w + (x - 1)];
					const int p12 = lum[(y + 1) * w + x];
					const int p22 = lum[(y + 1) * w + (x + 1)];
					const int gx = (p20 + 2 * p21 + p22) - (p00 + 2 * p01 + p02);
					const int gy = (p02 + 2 * p12 + p22) - (p00 + 2 * p10 + p20);
					const int mag = int(std::hypot(double(gx), double(gy)) / 4.0);
					const int out = (mag >= edgeThreshold) ? 0 : poster[y * w + x];
					power[y][x] = quantizePower(out);
				}
			}
		}
	} else {
		// Grayscale: variable power per pixel.
		for (int y = 0; y < img.height(); ++y) {
			const QRgb *scanline = reinterpret_cast<const QRgb *>(img.constScanLine(y));
			for (int x = 0; x < img.width(); ++x) {
				const QRgb px = scanline[x];
				const int a = qAlpha(px);
				if (a <= 8) {
					power[y][x] = 0;
					continue;
				}
				power[y][x] = quantizePower(grayWithMask(px));
			}
		}
	}

	// Islands strategy: auto-split the raster image into connected components
	// and emit each component's bounding box separately to avoid traversing
	// empty regions.  Works for all modes except HeightMapRelief (which has
	// its own multi-pass depth emission).
	const bool autoSplitAllowed = (mode != RasterMode::HeightMapRelief);
	if (gs.rasterScanStrategy == RasterScanStrategy::Islands && autoSplitAllowed) {
		QVector<SplitComponent> comps = autoSplitImage(img, 64, 24);
		if (!comps.isEmpty()) {
			const int w = img.width();
			const int h = img.height();
			QVector<uint8_t> keep(w * h);
			keep.fill(0);
			for (const SplitComponent &c : comps) {
				const QRect &bb = c.bbox;
				for (int yy = 0; yy < c.mask.height(); ++yy) {
					const QRgb *mrow = reinterpret_cast<const QRgb *>(c.mask.constScanLine(yy));
					for (int xx = 0; xx < c.mask.width(); ++xx) {
						if (mrow[xx] != 0) {
							const int gx = bb.left() + xx;
							const int gy = bb.top() + yy;
							if (gx >= 0 && gx < w && gy >= 0 && gy < h) {
								keep[gy * w + gx] = 1;
							}
						}
					}
				}
			}
			for (int y = 0; y < h; ++y) {
				for (int x = 0; x < w; ++x) {
					if (!keep[y * w + x]) power[y][x] = 0;
				}
			}

			// Plan island emission order using nearest-neighbor from current head position.
			// For each island, determine optimal entry corner (which sets scan direction
			// and whether to scan top-to-bottom or bottom-to-top).
			struct IslandPlan {
				int compIndex;
				bool startLeftToRight;
				bool scanTopToBottom;
			};
			QVector<IslandPlan> plans;
			plans.reserve(comps.size());

			struct IslandCorners {
				int compIndex;
				QPointF topLeft, topRight, bottomLeft, bottomRight;
			};
			QVector<IslandCorners> islands;
			islands.reserve(comps.size());
			for (int i = 0; i < comps.size(); ++i) {
				const QRect &bb = comps[i].bbox;
				if (bb.width() <= 0 || bb.height() <= 0) continue;
				IslandCorners ic;
				ic.compIndex = i;
				auto toMm = [&](int px, int py) {
					QPointF local(r.left() + px * dx, r.top() + py * dy);
					QPointF svg = mapImageLocalToSvgScene(shape, local);
					return svgToMachine(svg, vbUse, gs);
				};
				ic.topLeft     = toMm(bb.left(), bb.top());
				ic.topRight    = toMm(bb.left() + bb.width(), bb.top());
				ic.bottomLeft  = toMm(bb.left(), bb.top() + bb.height());
				ic.bottomRight = toMm(bb.left() + bb.width(), bb.top() + bb.height());
				islands.push_back(ic);
			}

			// Greedy nearest-neighbor: pick closest corner, derive scan direction
			QVector<bool> visited(islands.size(), false);
			QPointF pos = curMm;
			for (int iter = 0; iter < islands.size(); ++iter) {
				int bestIdx = -1;
				double bestDist = std::numeric_limits<double>::max();
				bool bestIsLeft = true, bestIsTop = true;

				for (int i = 0; i < islands.size(); ++i) {
					if (visited[i]) continue;
					const IslandCorners &c = islands[i];
					struct { QPointF pt; bool isLeft; bool isTop; } corners[4] = {
						{c.topLeft,     true,  true},
						{c.topRight,    false, true},
						{c.bottomLeft,  true,  false},
						{c.bottomRight, false, false}
					};
					for (const auto &corner : corners) {
						const double d = std::hypot(pos.x() - corner.pt.x(),
													pos.y() - corner.pt.y());
						if (d < bestDist) {
							bestDist = d;
							bestIdx = i;
							bestIsLeft = corner.isLeft;
							bestIsTop = corner.isTop;
						}
					}
				}
				if (bestIdx < 0) break;
				visited[bestIdx] = true;

				IslandPlan plan;
				plan.compIndex = islands[bestIdx].compIndex;
				plan.startLeftToRight = bestIsLeft;
				plan.scanTopToBottom = bestIsTop;

				const IslandCorners &c = islands[bestIdx];
				if (plan.scanTopToBottom) {
					pos = plan.startLeftToRight ? c.bottomLeft : c.bottomRight;
				} else {
					pos = plan.startLeftToRight ? c.topLeft : c.topRight;
				}
				plans.push_back(plan);
			}

			// Emit islands in optimized order
			for (const auto &plan : plans) {
				const QRect &bb = comps[plan.compIndex].bbox;
				const QString label = QString(" island %1,%2 %3x%4")
					.arg(bb.left()).arg(bb.top()).arg(bb.width()).arg(bb.height());
				emitRasterPass(power, label, /*useZPass=*/false, /*passDepthMm=*/0.0,
					bb.top(), bb.top() + bb.height(),
					bb.left(), bb.left() + bb.width(),
					plan.startLeftToRight, plan.scanTopToBottom);
			}
			return;
		}
	}

	// Fallback: emit full-image raster pass
	emitRasterPass(power, QString(), /*useZPass=*/false, /*passDepthMm=*/0.0);
}

} // namespace laserapp
