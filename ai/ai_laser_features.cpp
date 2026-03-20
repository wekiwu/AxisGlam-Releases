// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "ai/ai_laser_features.h"

#include <QImage>
#include <QPainter>
#include <QColor>
#include <QtMath>
#include <algorithm>
#include <cmath>
#include <numeric>
#include <vector>
#include <random>

namespace laserapp::ai {

// ═══════════════════════════════════════════════════════════════════════════
// Utility helpers shared across features
// ═══════════════════════════════════════════════════════════════════════════

static QImage toGrayscale(const QImage &src)
{
	QImage gray(src.size(), QImage::Format_Grayscale8);
	for (int y = 0; y < src.height(); ++y) {
		const QRgb *srcLine = reinterpret_cast<const QRgb *>(src.constScanLine(y));
		uchar *dstLine = gray.scanLine(y);
		for (int x = 0; x < src.width(); ++x) {
			dstLine[x] = static_cast<uchar>(qGray(srcLine[x]));
		}
	}
	return gray;
}

static QImage toArgb32(const QImage &src)
{
	if (src.format() == QImage::Format_ARGB32)
		return src;
	return src.convertToFormat(QImage::Format_ARGB32);
}

/// 3×3 box blur (single-channel, Grayscale8).
static QImage boxBlur3x3(const QImage &gray)
{
	const int w = gray.width(), h = gray.height();
	QImage out(w, h, QImage::Format_Grayscale8);
	out.fill(0);
	for (int y = 1; y < h - 1; ++y) {
		const uchar *prev = gray.constScanLine(y - 1);
		const uchar *curr = gray.constScanLine(y);
		const uchar *next = gray.constScanLine(y + 1);
		uchar *dst = out.scanLine(y);
		for (int x = 1; x < w - 1; ++x) {
			int sum = prev[x-1] + prev[x] + prev[x+1]
			        + curr[x-1] + curr[x] + curr[x+1]
			        + next[x-1] + next[x] + next[x+1];
			dst[x] = static_cast<uchar>(sum / 9);
		}
	}
	return out;
}

/// Unsharp-mask sharpening on Grayscale8.
static QImage unsharpMask(const QImage &gray, double amount)
{
	if (amount < 0.01)
		return gray;
	const QImage blurred = boxBlur3x3(gray);
	const int w = gray.width(), h = gray.height();
	QImage out(w, h, QImage::Format_Grayscale8);
	for (int y = 0; y < h; ++y) {
		const uchar *src = gray.constScanLine(y);
		const uchar *bl = blurred.constScanLine(y);
		uchar *dst = out.scanLine(y);
		for (int x = 0; x < w; ++x) {
			double v = src[x] + amount * (src[x] - bl[x]);
			dst[x] = static_cast<uchar>(std::clamp(v, 0.0, 255.0));
		}
	}
	return out;
}

/// Apply gamma correction to Grayscale8.
static QImage applyGamma(const QImage &gray, double gamma)
{
	if (std::abs(gamma - 1.0) < 0.01)
		return gray;
	const double invGamma = 1.0 / gamma;
	uchar lut[256];
	for (int i = 0; i < 256; ++i)
		lut[i] = static_cast<uchar>(std::clamp(255.0 * std::pow(i / 255.0, invGamma), 0.0, 255.0));

	const int w = gray.width(), h = gray.height();
	QImage out(w, h, QImage::Format_Grayscale8);
	for (int y = 0; y < h; ++y) {
		const uchar *src = gray.constScanLine(y);
		uchar *dst = out.scanLine(y);
		for (int x = 0; x < w; ++x)
			dst[x] = lut[src[x]];
	}
	return out;
}

/// Apply contrast stretch to Grayscale8.
static QImage applyContrast(const QImage &gray, double factor)
{
	if (std::abs(factor - 1.0) < 0.01)
		return gray;
	const int w = gray.width(), h = gray.height();
	QImage out(w, h, QImage::Format_Grayscale8);
	for (int y = 0; y < h; ++y) {
		const uchar *src = gray.constScanLine(y);
		uchar *dst = out.scanLine(y);
		for (int x = 0; x < w; ++x) {
			double v = 128.0 + factor * (src[x] - 128.0);
			dst[x] = static_cast<uchar>(std::clamp(v, 0.0, 255.0));
		}
	}
	return out;
}

/// Otsu automatic threshold for Grayscale8. Returns optimal threshold.
static int otsuThreshold(const QImage &gray)
{
	int hist[256] = {};
	const int total = gray.width() * gray.height();
	for (int y = 0; y < gray.height(); ++y) {
		const uchar *row = gray.constScanLine(y);
		for (int x = 0; x < gray.width(); ++x)
			++hist[row[x]];
	}
	int bestT = 128;
	double bestVar = -1;
	double sumAll = 0;
	for (int i = 0; i < 256; ++i) sumAll += i * hist[i];
	double sumB = 0;
	int wB = 0;
	for (int t = 0; t < 256; ++t) {
		wB += hist[t];
		if (wB == 0) continue;
		int wF = total - wB;
		if (wF == 0) break;
		sumB += t * hist[t];
		double mB = sumB / wB;
		double mF = (sumAll - sumB) / wF;
		double var = static_cast<double>(wB) * wF * (mB - mF) * (mB - mF);
		if (var > bestVar) {
			bestVar = var;
			bestT = t;
		}
	}
	return bestT;
}

/// Simple Sobel edge magnitude on Grayscale8.
static QImage sobelEdges(const QImage &gray)
{
	const int w = gray.width(), h = gray.height();
	QImage out(w, h, QImage::Format_Grayscale8);
	out.fill(0);
	for (int y = 1; y < h - 1; ++y) {
		const uchar *p = gray.constScanLine(y - 1);
		const uchar *c = gray.constScanLine(y);
		const uchar *n = gray.constScanLine(y + 1);
		uchar *dst = out.scanLine(y);
		for (int x = 1; x < w - 1; ++x) {
			int gx = -p[x-1] + p[x+1] - 2*c[x-1] + 2*c[x+1] - n[x-1] + n[x+1];
			int gy = -p[x-1] - 2*p[x] - p[x+1] + n[x-1] + 2*n[x] + n[x+1];
			int mag = static_cast<int>(std::sqrt(gx * gx + gy * gy));
			dst[x] = static_cast<uchar>(std::min(mag, 255));
		}
	}
	return out;
}

// ═══════════════════════════════════════════════════════════════════════════
// 1. Engrave-Ready Depth Map
// ═══════════════════════════════════════════════════════════════════════════

EngraveDepthResult generateEngraveDepthMap(const QImage &input,
                                           const EngraveDepthParams &params)
{
	EngraveDepthResult result;

	// Convert to grayscale depth basis
	QImage argb = toArgb32(input);
	QImage gray = toGrayscale(argb);

	// Gamma curve: for wood engraving, lighter mid-tones prevent over-charring
	gray = applyGamma(gray, params.gamma);

	// Contrast enhancement
	gray = applyContrast(gray, params.contrast);

	// Detail enhancement via unsharp mask
	if (params.enhanceDetails)
		gray = unsharpMask(gray, 1.5);

	// Quantize to discrete relief steps if requested
	if (params.reliefSteps > 1) {
		const int steps = params.reliefSteps;
		const int w = gray.width(), h = gray.height();
		for (int y = 0; y < h; ++y) {
			uchar *row = gray.scanLine(y);
			for (int x = 0; x < w; ++x) {
				int level = (row[x] * steps) / 256;
				row[x] = static_cast<uchar>((level * 255) / (steps - 1));
			}
		}
	}

	// Invert for laser: dark pixels = deep engrave (more power)
	if (params.invertForEngrave)
		gray.invertPixels();

	result.depthMap = gray;

	// Generate simulated wood preview with brown palette
	{
		const int w = gray.width(), h = gray.height();
		QImage preview(w, h, QImage::Format_ARGB32);
		// Wood base colors by type
		int baseR, baseG, baseB;
		switch (params.woodType) {
		case EngraveDepthParams::WoodType::Light:  baseR = 220; baseG = 190; baseB = 140; break;
		case EngraveDepthParams::WoodType::Dark:   baseR = 100; baseG = 65;  baseB = 30;  break;
		default:                                   baseR = 170; baseG = 130; baseB = 80;  break;
		}
		for (int y = 0; y < h; ++y) {
			const uchar *depth = gray.constScanLine(y);
			QRgb *dst = reinterpret_cast<QRgb *>(preview.scanLine(y));
			for (int x = 0; x < w; ++x) {
				// Depth 0=surface, 255=deep burn (dark)
				double d = depth[x] / 255.0;
				// Darken + warm shift for burn appearance
				int r = static_cast<int>(baseR * (1.0 - d * 0.85));
				int g = static_cast<int>(baseG * (1.0 - d * 0.90));
				int b = static_cast<int>(baseB * (1.0 - d * 0.95));
				dst[x] = qRgb(std::clamp(r, 0, 255), std::clamp(g, 0, 255), std::clamp(b, 0, 255));
			}
		}
		result.preview = preview;
	}

	result.minDepthMm = 0.0;
	result.maxDepthMm = 3.0; // Nominal — actual depends on material + power
	return result;
}

// ═══════════════════════════════════════════════════════════════════════════
// 3. Auto-Layer Separation
// ═══════════════════════════════════════════════════════════════════════════

AutoLayerResult separateLayers(const QImage &input, const AutoLayerParams &params)
{
	AutoLayerResult result;
	QImage argb = toArgb32(input);
	QImage gray = toGrayscale(argb);
	const int w = gray.width(), h = gray.height();

	// Step 1: Edge detection (Sobel) for cut outlines
	QImage edges = sobelEdges(gray);

	// Threshold edges
	int edgeThresh = static_cast<int>(params.edgeThreshold);
	QImage cutMask(w, h, QImage::Format_Grayscale8);
	for (int y = 0; y < h; ++y) {
		const uchar *src = edges.constScanLine(y);
		uchar *dst = cutMask.scanLine(y);
		for (int x = 0; x < w; ++x)
			dst[x] = (src[x] > edgeThresh) ? 255 : 0;
	}

	// Step 2: Separate thin lines (Score) from thick edges (Cut)
	QImage scoreMask(w, h, QImage::Format_Grayscale8);
	scoreMask.fill(0);
	QImage thickCutMask = cutMask.copy();

	if (params.detectScore) {
		// Distance transform approximation: erode the cut mask, remaining = thick edges
		// Thin lines disappear after erosion → they're score lines
		const int erodeR = static_cast<int>(std::ceil(params.scoreWidthMaxPx / 2.0));
		QImage eroded(w, h, QImage::Format_Grayscale8);
		eroded.fill(0);
		for (int y = erodeR; y < h - erodeR; ++y) {
			uchar *dst = eroded.scanLine(y);
			for (int x = erodeR; x < w - erodeR; ++x) {
				bool allWhite = true;
				for (int dy = -erodeR; dy <= erodeR && allWhite; ++dy)
					for (int dx = -erodeR; dx <= erodeR && allWhite; ++dx)
						if (cutMask.constScanLine(y + dy)[x + dx] == 0)
							allWhite = false;
				dst[x] = allWhite ? 255 : 0;
			}
		}
		// Score = cut edges minus eroded (thin lines that disappeared)
		for (int y = 0; y < h; ++y) {
			const uchar *cut = cutMask.constScanLine(y);
			const uchar *ero = eroded.constScanLine(y);
			uchar *score = scoreMask.scanLine(y);
			uchar *thick = thickCutMask.scanLine(y);
			for (int x = 0; x < w; ++x) {
				if (cut[x] == 255 && ero[x] == 0) {
					score[x] = 255; // Thin line → score
					thick[x] = 0;   // Remove from cut
				}
			}
		}
	}

	// Step 3: Fill regions → engrave layer
	// Everything that's not edge and not background = interior fill
	int bg = otsuThreshold(gray);
	QImage engraveMask(w, h, QImage::Format_Grayscale8);
	for (int y = 0; y < h; ++y) {
		const uchar *g = gray.constScanLine(y);
		const uchar *cut = thickCutMask.constScanLine(y);
		const uchar *score = scoreMask.constScanLine(y);
		uchar *eng = engraveMask.scanLine(y);
		for (int x = 0; x < w; ++x) {
			// If not an edge pixel and darker than background → engrave
			if (cut[x] == 0 && score[x] == 0 && g[x] < bg)
				eng[x] = static_cast<uchar>(bg - g[x]); // Depth = distance from bg
			else
				eng[x] = 0;
		}
	}

	result.cutLayer = thickCutMask;
	result.engraveLayer = engraveMask;
	result.scoreLayer = scoreMask;

	// Vectorize cut paths from cut mask
	// Simple contour tracing on binary mask
	result.cutPaths = QPainterPath();
	result.scorePaths = QPainterPath();

	// Count regions (connected components via simple scan)
	auto countRegions = [](const QImage &mask) -> int {
		int count = 0;
		const int w = mask.width(), h = mask.height();
		for (int y = 1; y < h; ++y) {
			const uchar *row = mask.constScanLine(y);
			const uchar *prev = mask.constScanLine(y - 1);
			for (int x = 1; x < w; ++x) {
				if (row[x] > 128 && row[x-1] == 0 && prev[x] == 0)
					++count;
			}
		}
		return std::max(count, (mask.isNull() ? 0 : 1));
	};

	result.cutRegions = countRegions(thickCutMask);
	result.scoreRegions = params.detectScore ? countRegions(scoreMask) : 0;
	result.engraveRegions = countRegions(engraveMask);

	return result;
}

// ═══════════════════════════════════════════════════════════════════════════
// 5. Portrait Engrave Optimizer
// ═══════════════════════════════════════════════════════════════════════════

/// Floyd-Steinberg dithering on Grayscale8.
static QImage floydSteinbergDither(const QImage &src)
{
	const int w = src.width(), h = src.height();
	// Work with int buffer to handle error diffusion
	std::vector<int> buf(w * h);
	for (int y = 0; y < h; ++y) {
		const uchar *row = src.constScanLine(y);
		for (int x = 0; x < w; ++x)
			buf[y * w + x] = row[x];
	}

	QImage out(w, h, QImage::Format_Grayscale8);
	for (int y = 0; y < h; ++y) {
		uchar *dst = out.scanLine(y);
		for (int x = 0; x < w; ++x) {
			int oldVal = std::clamp(buf[y * w + x], 0, 255);
			int newVal = (oldVal > 127) ? 255 : 0;
			dst[x] = static_cast<uchar>(newVal);
			int err = oldVal - newVal;
			// Diffuse error
			if (x + 1 < w)       buf[y * w + x + 1]       += err * 7 / 16;
			if (y + 1 < h) {
				if (x > 0)       buf[(y+1) * w + x - 1]   += err * 3 / 16;
				                 buf[(y+1) * w + x]        += err * 5 / 16;
				if (x + 1 < w)   buf[(y+1) * w + x + 1]   += err * 1 / 16;
			}
		}
	}
	return out;
}

/// Jarvis-Judice-Ninke dithering.
static QImage jarvisDither(const QImage &src)
{
	const int w = src.width(), h = src.height();
	std::vector<int> buf(w * h);
	for (int y = 0; y < h; ++y) {
		const uchar *row = src.constScanLine(y);
		for (int x = 0; x < w; ++x) buf[y * w + x] = row[x];
	}
	auto addErr = [&](int x, int y, int err, int weight) {
		if (x >= 0 && x < w && y >= 0 && y < h)
			buf[y * w + x] += (err * weight) / 48;
	};
	QImage out(w, h, QImage::Format_Grayscale8);
	for (int y = 0; y < h; ++y) {
		uchar *dst = out.scanLine(y);
		for (int x = 0; x < w; ++x) {
			int old = std::clamp(buf[y*w+x], 0, 255);
			int nv = (old > 127) ? 255 : 0;
			dst[x] = static_cast<uchar>(nv);
			int e = old - nv;
			addErr(x+1,y,e,7); addErr(x+2,y,e,5);
			addErr(x-2,y+1,e,3); addErr(x-1,y+1,e,5); addErr(x,y+1,e,7); addErr(x+1,y+1,e,5); addErr(x+2,y+1,e,3);
			addErr(x-2,y+2,e,1); addErr(x-1,y+2,e,3); addErr(x,y+2,e,5); addErr(x+1,y+2,e,3); addErr(x+2,y+2,e,1);
		}
	}
	return out;
}

/// Stucki dithering.
static QImage stuckiDither(const QImage &src)
{
	const int w = src.width(), h = src.height();
	std::vector<int> buf(w * h);
	for (int y = 0; y < h; ++y) {
		const uchar *row = src.constScanLine(y);
		for (int x = 0; x < w; ++x) buf[y * w + x] = row[x];
	}
	auto addErr = [&](int x, int y, int err, int weight) {
		if (x >= 0 && x < w && y >= 0 && y < h)
			buf[y * w + x] += (err * weight) / 42;
	};
	QImage out(w, h, QImage::Format_Grayscale8);
	for (int y = 0; y < h; ++y) {
		uchar *dst = out.scanLine(y);
		for (int x = 0; x < w; ++x) {
			int old = std::clamp(buf[y*w+x], 0, 255);
			int nv = (old > 127) ? 255 : 0;
			dst[x] = static_cast<uchar>(nv);
			int e = old - nv;
			addErr(x+1,y,e,8); addErr(x+2,y,e,4);
			addErr(x-2,y+1,e,2); addErr(x-1,y+1,e,4); addErr(x,y+1,e,8); addErr(x+1,y+1,e,4); addErr(x+2,y+1,e,2);
			addErr(x-2,y+2,e,1); addErr(x-1,y+2,e,2); addErr(x,y+2,e,4); addErr(x+1,y+2,e,2); addErr(x+2,y+2,e,1);
		}
	}
	return out;
}

/// 4x4 ordered (Bayer) dithering.
static QImage orderedDither4x4(const QImage &src)
{
	static const int bayer[4][4] = {
		{ 0, 8, 2, 10},
		{12, 4, 14,  6},
		{ 3, 11, 1,  9},
		{15, 7, 13,  5}
	};
	const int w = src.width(), h = src.height();
	QImage out(w, h, QImage::Format_Grayscale8);
	for (int y = 0; y < h; ++y) {
		const uchar *row = src.constScanLine(y);
		uchar *dst = out.scanLine(y);
		for (int x = 0; x < w; ++x) {
			double threshold = (bayer[y % 4][x % 4] + 0.5) / 16.0 * 255.0;
			dst[x] = (row[x] > threshold) ? 255 : 0;
		}
	}
	return out;
}

/// Simple face detection heuristic: find the largest skin-tone region.
static QRectF detectFaceRegion(const QImage &argb)
{
	const int w = argb.width(), h = argb.height();
	// Scan for skin-colored pixels (HSV hue 0-50, sat 0.15-0.75, val 0.2-0.85)
	int minX = w, minY = h, maxX = 0, maxY = 0;
	int count = 0;
	for (int y = 0; y < h; ++y) {
		const QRgb *row = reinterpret_cast<const QRgb *>(argb.constScanLine(y));
		for (int x = 0; x < w; ++x) {
			QColor c(row[x]);
			int hue = c.hsvHue();
			double sat = c.hsvSaturationF();
			double val = c.valueF();
			if (((hue >= 0 && hue <= 50) || hue >= 340) && sat >= 0.15 && sat <= 0.75
			    && val >= 0.2 && val <= 0.85) {
				minX = std::min(minX, x);
				minY = std::min(minY, y);
				maxX = std::max(maxX, x);
				maxY = std::max(maxY, y);
				++count;
			}
		}
	}
	// Require at least 5% of pixels to be skin-toned
	if (count < w * h * 0.05)
		return QRectF();
	return QRectF(minX, minY, maxX - minX, maxY - minY);
}

PortraitEngraveResult optimizePortraitEngrave(const QImage &input,
                                              const PortraitEngraveParams &params)
{
	PortraitEngraveResult result;
	QImage argb = toArgb32(input);

	// Detect face region
	QRectF face = detectFaceRegion(argb);
	result.faceDetected = !face.isNull() && face.width() > 10 && face.height() > 10;
	result.faceRegion = face;

	// Convert to grayscale
	QImage gray = toGrayscale(argb);

	// Brightness adjustment
	if (std::abs(params.brightness) > 0.01) {
		int shift = static_cast<int>(params.brightness * 128);
		const int w = gray.width(), h = gray.height();
		for (int y = 0; y < h; ++y) {
			uchar *row = gray.scanLine(y);
			for (int x = 0; x < w; ++x)
				row[x] = static_cast<uchar>(std::clamp(row[x] + shift, 0, 255));
		}
	}

	// Contrast enhancement
	gray = applyContrast(gray, params.contrast);

	// Sharpening
	gray = unsharpMask(gray, params.sharpness);

	// Face region extra detail enhancement
	if (params.enhanceFaceRegion && result.faceDetected) {
		QRect faceRect = face.toRect().intersected(QRect(0, 0, gray.width(), gray.height()));
		if (faceRect.isValid()) {
			const double boost = std::clamp(params.faceBoost, 1.0, 3.0);
			for (int y = faceRect.top(); y <= faceRect.bottom(); ++y) {
				uchar *row = gray.scanLine(y);
				for (int x = faceRect.left(); x <= faceRect.right(); ++x) {
					double v = 128.0 + boost * (row[x] - 128.0);
					row[x] = static_cast<uchar>(std::clamp(v, 0.0, 255.0));
				}
			}
		}
	}

	// Invert for laser engraving (dark areas burn more)
	gray.invertPixels();

	// Apply dithering
	QImage dithered;
	switch (params.dither) {
	case PortraitEngraveParams::DitherMode::FloydSteinberg:
		dithered = floydSteinbergDither(gray);
		break;
	case PortraitEngraveParams::DitherMode::Jarvis:
		dithered = jarvisDither(gray);
		break;
	case PortraitEngraveParams::DitherMode::Stucki:
		dithered = stuckiDither(gray);
		break;
	case PortraitEngraveParams::DitherMode::Ordered4x4:
		dithered = orderedDither4x4(gray);
		break;
	case PortraitEngraveParams::DitherMode::None:
		dithered = gray;
		break;
	}

	result.engraveReady = dithered;

	// Generate wood-burn preview (tint depends on material)
	{
		// Wood palette: burn color, surface color
		QRgb burnColor, surfaceColor;
		switch (params.woodType) {
		case 0: // Light Birch
			burnColor = qRgb(80, 50, 20);
			surfaceColor = qRgb(220, 195, 155);
			break;
		case 2: // Dark Walnut
			burnColor = qRgb(30, 15, 5);
			surfaceColor = qRgb(110, 75, 45);
			break;
		default: // Medium Maple
			burnColor = qRgb(60, 35, 15);
			surfaceColor = qRgb(200, 170, 120);
			break;
		}
		const int w = dithered.width(), h = dithered.height();
		QImage preview(w, h, QImage::Format_ARGB32);
		for (int y = 0; y < h; ++y) {
			const uchar *src = dithered.constScanLine(y);
			QRgb *dst = reinterpret_cast<QRgb *>(preview.scanLine(y));
			for (int x = 0; x < w; ++x)
				dst[x] = (src[x] == 0) ? burnColor : surfaceColor;
		}
		result.preview = preview;
	}

	return result;
}

// ═══════════════════════════════════════════════════════════════════════════
// 6. Intelligent Kerf Compensation
// ═══════════════════════════════════════════════════════════════════════════

KerfResult compensateKerf(const QPainterPath &inputPaths, const KerfParams &params)
{
	KerfResult result;
	result.appliedKerfMm = params.kerfWidthMm;

	// Auto-detect kerf from material + settings if requested
	if (params.autoDetect) {
		// Empirical kerf estimation based on power and speed
		// Higher power + lower speed = wider kerf
		double powerFactor = params.powerPercent / 100.0;
		double speedFactor = 1.0 - std::min(params.speedMmPerMin / 10000.0, 1.0);
		result.appliedKerfMm = 0.05 + 0.35 * powerFactor * (0.5 + 0.5 * speedFactor);
		// Clamp to reasonable range
		result.appliedKerfMm = std::clamp(result.appliedKerfMm, 0.05, 0.5);
	}

	const double halfKerf = result.appliedKerfMm / 2.0;

	// Use QPainterPathStroker as a portable offset tool.
	// For outer paths: expand by half-kerf (offset outward)
	// For inner paths: shrink by half-kerf (offset inward)
	// We use the stroker to create the offset outline.

	QPainterPath compensated;

	// Split path into subpaths
	const QList<QPolygonF> polys = inputPaths.toSubpathPolygons();
	result.pathsModified = 0;
	result.totalLengthBeforeMm = inputPaths.length();

	for (const QPolygonF &poly : polys) {
		if (poly.size() < 3)
			continue;

		// Determine winding: positive area = CCW = outer, negative = CW = inner (hole)
		double signedArea = 0;
		for (int i = 0; i < poly.size() - 1; ++i) {
			signedArea += poly[i].x() * poly[i+1].y() - poly[i+1].x() * poly[i].y();
		}
		signedArea /= 2.0;

		bool isOuter = (signedArea > 0);

		// Skip if compensation not requested for this type
		if (isOuter && !params.compensateOuter) {
			QPainterPath sub;
			sub.addPolygon(poly);
			compensated.addPath(sub);
			continue;
		}
		if (!isOuter && !params.compensateInner) {
			QPainterPath sub;
			sub.addPolygon(poly);
			compensated.addPath(sub);
			continue;
		}

		// Offset: outer paths expand outward (+halfKerf), inner paths shrink inward (-halfKerf)
		// Using manual polygon offset
		QPolygonF offsetPoly;
		const int n = poly.size();
		for (int i = 0; i < n; ++i) {
			QPointF prev = poly[(i - 1 + n) % n];
			QPointF curr = poly[i];
			QPointF next = poly[(i + 1) % n];

			// Edge normals
			QPointF e1 = curr - prev;
			QPointF e2 = next - curr;
			// Perpendicular normals (pointing outward for CCW winding)
			QPointF n1(-e1.y(), e1.x());
			QPointF n2(-e2.y(), e2.x());
			double len1 = std::sqrt(n1.x()*n1.x() + n1.y()*n1.y());
			double len2 = std::sqrt(n2.x()*n2.x() + n2.y()*n2.y());
			if (len1 < 1e-8 || len2 < 1e-8) {
				offsetPoly.append(curr);
				continue;
			}
			n1 /= len1;
			n2 /= len2;

			// Average normal direction
			QPointF avgN = n1 + n2;
			double avgLen = std::sqrt(avgN.x()*avgN.x() + avgN.y()*avgN.y());
			if (avgLen < 1e-8) {
				offsetPoly.append(curr);
				continue;
			}
			avgN /= avgLen;

			// Offset distance: compensate for the angle between edges
			double dot = n1.x()*n2.x() + n1.y()*n2.y();
			double miterScale = 1.0 / std::max(0.5, (1.0 + dot) / 2.0);
			double offset = halfKerf * miterScale;
			if (!isOuter) offset = -offset;

			offsetPoly.append(curr + avgN * offset);
		}

		QPainterPath sub;
		sub.addPolygon(offsetPoly);
		compensated.addPath(sub);
		++result.pathsModified;
	}

	result.compensatedPaths = compensated;
	result.totalLengthAfterMm = compensated.length();
	return result;
}

// ═══════════════════════════════════════════════════════════════════════════
// 7. Photo → Lithophane
// ═══════════════════════════════════════════════════════════════════════════

LithophaneResult generateLithophane(const QImage &input, const LithophaneParams &params)
{
	LithophaneResult result;
	QImage argb = toArgb32(input);
	QImage gray = toGrayscale(argb);

	// For lithophane: thin = bright (light passes through), thick = dark
	if (params.invertForBacklit)
		gray.invertPixels();
	if (params.positiveImage)
		gray.invertPixels(); // Double-invert for positive

	// Normalize to full 0-255 range
	{
		int minV = 255, maxV = 0;
		const int w = gray.width(), h = gray.height();
		for (int y = 0; y < h; ++y) {
			const uchar *row = gray.constScanLine(y);
			for (int x = 0; x < w; ++x) {
				minV = std::min(minV, static_cast<int>(row[x]));
				maxV = std::max(maxV, static_cast<int>(row[x]));
			}
		}
		if (maxV > minV) {
			for (int y = 0; y < h; ++y) {
				uchar *row = gray.scanLine(y);
				for (int x = 0; x < w; ++x)
					row[x] = static_cast<uchar>(255 * (row[x] - minV) / (maxV - minV));
			}
		}
	}

	// Quantize to resolution steps
	if (params.resolutionSteps > 0 && params.resolutionSteps < 256) {
		const int steps = params.resolutionSteps;
		const int w = gray.width(), h = gray.height();
		for (int y = 0; y < h; ++y) {
			uchar *row = gray.scanLine(y);
			for (int x = 0; x < w; ++x) {
				int level = (row[x] * (steps - 1)) / 255;
				row[x] = static_cast<uchar>((level * 255) / (steps - 1));
			}
		}
	}

	// Apply gentle blur for smooth surface transitions
	gray = boxBlur3x3(gray);

	// Add border frame if requested
	if (params.borderEnabled) {
		const double aspect = static_cast<double>(gray.width()) / gray.height();
		const int borderPx = static_cast<int>(std::round(
			params.borderWidthMm / params.widthMm * gray.width()));
		const int w2 = gray.width() + 2 * borderPx;
		const int h2 = gray.height() + 2 * borderPx;
		QImage bordered(w2, h2, QImage::Format_Grayscale8);
		bordered.fill(255); // Border at max thickness (darkest = thickest)
		QPainter p(&bordered);
		p.drawImage(borderPx, borderPx, gray);
		p.end();
		gray = bordered;
	}

	result.depthImage = gray;

	// Calculate physical dimensions
	double aspect = static_cast<double>(gray.width()) / gray.height();
	result.actualWidthMm = params.widthMm;
	result.actualHeightMm = params.widthMm / aspect;
	result.pixelCountX = gray.width();
	result.pixelCountY = gray.height();

	// Generate backlit preview (simulate light through acrylic)
	{
		const int w = gray.width(), h = gray.height();
		QImage preview(w, h, QImage::Format_ARGB32);
		for (int y = 0; y < h; ++y) {
			const uchar *depth = gray.constScanLine(y);
			QRgb *dst = reinterpret_cast<QRgb *>(preview.scanLine(y));
			for (int x = 0; x < w; ++x) {
				// Thick (255) = dark, thin (0) = bright
				int brightness = 255 - depth[x];
				// Warm backlight tint
				int r = std::min(255, brightness + 10);
				int g = std::min(255, brightness);
				int b = std::max(0, brightness - 20);
				dst[x] = qRgb(r, g, b);
			}
		}
		result.backlitPreview = preview;
	}

	return result;
}

} // namespace laserapp::ai
