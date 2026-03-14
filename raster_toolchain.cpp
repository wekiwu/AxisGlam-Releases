// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "raster_toolchain.h"
#include "gcode_export.h"

#include <QtGui/QColor>
#include <QtGui/QPainter>
#include <QtCore/QQueue>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace laserapp {

// --- Named constants for raster mode parameters ---
namespace {
constexpr int kAdaptiveThresholdRadius = 7;
constexpr int kNewsprintCellSize = 6;
constexpr int kCrossHatchDarkest = 64;
constexpr int kCrossHatchDark = 128;
constexpr int kCrossHatchMedium = 192;
constexpr int kCrossHatchLight = 224;
constexpr int kLineArtLowThreshold = 20;
constexpr int kLineArtHighThreshold = 50;
constexpr int kCartoonLevels = 4;
constexpr int kCartoonEdgeThreshold = 30;
constexpr int kSketchBlurPasses = 2;
constexpr int kSketchMinBlurRadius = 3;
constexpr int kSketchBlurRadiusDivisor = 40;
} // anonymous namespace

// ---------- auto-split implementation ----------

static inline int sqDistRgb(const QRgb &a, const QRgb &b)
{
	int dr = int(qRed(a)) - int(qRed(b));
	int dg = int(qGreen(a)) - int(qGreen(b));
	int db = int(qBlue(a)) - int(qBlue(b));
	return dr*dr + dg*dg + db*db;
}

QVector<SplitComponent> autoSplitImage(const QImage &img_, int minComponentArea, int colorTolerance)
{
	QImage img = img_.convertToFormat(QImage::Format_ARGB32);
	const int w = img.width();
	const int h = img.height();
	QVector<SplitComponent> out;
	if (w == 0 || h == 0) return out;

	// 1) Estimate background/dominant border color by sampling OPAQUE border pixels only.
	// Transparent border pixels (common in PNGs) have meaningless RGB and would bias
	// the average toward black, incorrectly classifying dark opaque pixels as background.
	qint64 r=0,g=0,b=0,count=0;
	int totalBorder=0;
	auto sampleBorder = [&](QRgb px) {
		++totalBorder;
		if (qAlpha(px) >= 128) {
			r += qRed(px); g += qGreen(px); b += qBlue(px); ++count;
		}
	};
	{
		const QRgb *topRow = reinterpret_cast<const QRgb *>(img.constScanLine(0));
		const QRgb *botRow = reinterpret_cast<const QRgb *>(img.constScanLine(h - 1));
		for (int x = 0; x < w; ++x) {
			sampleBorder(topRow[x]);
			sampleBorder(botRow[x]);
		}
	}
	for (int y = 1; y < h-1; ++y) {
		const QRgb *row = reinterpret_cast<const QRgb *>(img.constScanLine(y));
		sampleBorder(row[0]);
		sampleBorder(row[w - 1]);
	}
	if (totalBorder == 0) return out;
	// If most border pixels are transparent, use alpha-only foreground detection.
	const bool alphaOnlyMode = (count < totalBorder / 4);
	QRgb bg = (count > 0) ? qRgb(int(r/count), int(g/count), int(b/count)) : qRgb(0,0,0);
	const int tol2 = colorTolerance*colorTolerance;

	// 2) Build a binary foreground mask.
	// In alpha-only mode (transparent-bg images): any pixel with alpha > 16 is foreground.
	// Otherwise: foreground if color distance > tol OR alpha < 255 (non-bg).
	QVector<uint8_t> maskData(w*h);
	for (int y=0;y<h;++y) {
		const QRgb *line = reinterpret_cast<const QRgb *>(img.constScanLine(y));
		for (int x=0;x<w;++x) {
			QRgb px = line[x];
			if (alphaOnlyMode) {
				maskData[y*w + x] = (qAlpha(px) > 16) ? 1 : 0;
			} else if (qAlpha(px) != 255) {
				maskData[y*w + x] = (qAlpha(px) > 16) ? 1 : 0;
			} else {
				int d2 = sqDistRgb(px, bg);
				maskData[y*w + x] = (d2 > tol2) ? 1 : 0;
			}
		}
	}

	// 3) Connected components labeling using BFS, extract bbox and area
	QVector<int> visited(w*h); visited.fill(0);
	const int dx[4] = {1,-1,0,0};
	const int dy[4] = {0,0,1,-1};

	for (int y=0;y<h;++y) {
		for (int x=0;x<w;++x) {
			int idx = y*w + x;
			if (visited[idx] || maskData[idx] == 0) continue;
			// BFS
			int minx=x,maxx=x,miny=y,maxy=y,area=0;
			QQueue<int> q; q.enqueue(idx); visited[idx]=1;
			while (!q.isEmpty()) {
				int cur = q.dequeue();
				int cx = cur % w; int cy = cur / w;
				++area;
				minx = qMin(minx, cx); maxx = qMax(maxx, cx);
				miny = qMin(miny, cy); maxy = qMax(maxy, cy);
				for (int k=0;k<4;++k) {
					int nx = cx + dx[k]; int ny = cy + dy[k];
					if (nx < 0 || ny < 0 || nx >= w || ny >= h) continue;
					int nidx = ny*w + nx;
					if (!visited[nidx] && maskData[nidx]) { visited[nidx]=1; q.enqueue(nidx); }
				}
			}

			if (area < minComponentArea) continue;
			QRect bbox(minx, miny, maxx-minx+1, maxy-miny+1);

			// Create cropped mask image for component
			QImage compMask(bbox.size(), QImage::Format_ARGB32);
			compMask.fill(Qt::transparent);
			for (int yy=bbox.top(); yy<=bbox.bottom(); ++yy) {
				QRgb *dst = reinterpret_cast<QRgb*>(compMask.scanLine(yy - bbox.top()));
				for (int xx=bbox.left(); xx<=bbox.right(); ++xx) {
					if (maskData[yy*w + xx]) dst[xx - bbox.left()] = qRgba(255,255,255,255);
				}
			}

			// thumbnail for UI
			QImage thumb = img.copy(bbox).convertToFormat(QImage::Format_ARGB32);
			// apply mask to the thumbnail to show only foreground
			for (int yy=0; yy<thumb.height(); ++yy) {
				QRgb *line = reinterpret_cast<QRgb*>(thumb.scanLine(yy));
				const QRgb *mline = reinterpret_cast<const QRgb*>(compMask.constScanLine(yy));
				for (int xx=0; xx<thumb.width(); ++xx) {
					if (mline[xx] == 0) line[xx] = qRgba(qRed(line[xx]), qGreen(line[xx]), qBlue(line[xx]), 0);
				}
			}
			QImage small = thumb.scaled(120,120, Qt::KeepAspectRatio, Qt::SmoothTransformation);

			// trace path from mask
			QPainterPath path = traceBinaryMaskToPath(compMask, QRectF(bbox));

			// decide suggested op heuristically: large filled area -> Cut, else Engrave
			int fillPixels = 0;
			for (int yy=0; yy<compMask.height(); ++yy) {
				const QRgb *line = reinterpret_cast<const QRgb*>(compMask.constScanLine(yy));
				for (int xx=0; xx<compMask.width(); ++xx) if (line[xx] != 0) ++fillPixels;
			}
			double fillRatio = double(fillPixels) / (compMask.width()*compMask.height());

			SplitComponent c;
			c.mask = compMask;
			c.bbox = bbox;
			c.thumb = small;
			c.path = path;
			c.suggested = (fillRatio > 0.2 && area > 500) ? SplitComponent::SuggestedOp::Cut : SplitComponent::SuggestedOp::Engrave;
			out.append(c);
		}
	}

	return out;
}

QImage applyRasterModeEffect(QImage img, const RasterModeParams &params) {
	try {
		if (img.isNull() || img.width() <= 0 || img.height() <= 0) {
			return img;
		}
		if (params.mode <= 0) {
			return img;
		}
		if (img.format() != QImage::Format_ARGB32 && img.format() != QImage::Format_ARGB32_Premultiplied && img.format() != QImage::Format_RGB32) {
			img = img.convertToFormat(QImage::Format_ARGB32);
			if (img.isNull()) return img;
		}

	const RasterMode mode = RasterMode(params.mode);
	const bool invertFlag = (mode == RasterMode::InvertDither) ? !params.invert : params.invert;
	
	// Helper to compute display gray value
	auto displayGrayFromPixel = [&](QRgb px, bool invert) -> int {
		const int g = qGray(px);
		const int burn = invert ? g : (255 - g);
		return std::clamp(255 - burn, 0, 255);
	};

	const int w = img.width();
	const int h = img.height();

	// GrayscalePower - simple grayscale conversion
	if (mode == RasterMode::GrayscalePower) {
		for (int y = 0; y < h; ++y) {
			QRgb *row = reinterpret_cast<QRgb *>(img.scanLine(y));
			for (int x = 0; x < w; ++x) {
				const QRgb px = row[x];
				const int a = qAlpha(px);
				if (a <= 0) continue;
				const int out = displayGrayFromPixel(px, invertFlag);
				row[x] = qRgba(out, out, out, a);
			}
		}
		return img;
	}

	// GrayscaleFixedPower - binary threshold
	if (mode == RasterMode::GrayscaleFixedPower) {
		const int thr = std::clamp(params.thresholdValue, 0, 255);
		for (int y = 0; y < h; ++y) {
			QRgb *row = reinterpret_cast<QRgb *>(img.scanLine(y));
			for (int x = 0; x < w; ++x) {
				const QRgb px = row[x];
				const int a = qAlpha(px);
				if (a <= 0) continue;
				const int lum = displayGrayFromPixel(px, invertFlag);
				const int out = (lum >= thr) ? 255 : 0;
				row[x] = qRgba(out, out, out, a);
			}
		}
		return img;
	}

	// Halftone modes (Bayer matrices and dot screen)
	if (mode == RasterMode::Bayer4x4Halftone || mode == RasterMode::Bayer8x8Halftone || mode == RasterMode::DotScreenHalftone) {
		static const int bayer4[4][4] = {
			{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5},
		};
		static const int bayer8[8][8] = {
			{0, 48, 12, 60, 3, 51, 15, 63}, {32, 16, 44, 28, 35, 19, 47, 31},
			{8, 56, 4, 52, 11, 59, 7, 55}, {40, 24, 36, 20, 43, 27, 39, 23},
			{2, 50, 14, 62, 1, 49, 13, 61}, {34, 18, 46, 30, 33, 17, 45, 29},
			{10, 58, 6, 54, 9, 57, 5, 53}, {42, 26, 38, 22, 41, 25, 37, 21},
		};
		const double dotMax = std::sqrt(2.0) * 3.5;
		for (int y = 0; y < h; ++y) {
			QRgb *row = reinterpret_cast<QRgb *>(img.scanLine(y));
			for (int x = 0; x < w; ++x) {
				const QRgb px = row[x];
				const int a = qAlpha(px);
				if (a <= 0) continue;
				const double lum = double(displayGrayFromPixel(px, invertFlag)) / 255.0;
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
				const int out = (lum >= t) ? 255 : 0;
				row[x] = qRgba(out, out, out, a);
			}
		}
		return img;
	}

	// HeightMapRelief - emboss/bas-relief effect
	if (mode == RasterMode::HeightMapRelief) {
		if (w < 2 || h < 2) return img;
		// Limit size to prevent memory issues with large images
		const int maxPixels = 2000000; // 2 million pixels max
		if (w * h > maxPixels) {
			// Just return grayscale for very large images
			for (int y = 0; y < h; ++y) {
				QRgb *row = reinterpret_cast<QRgb *>(img.scanLine(y));
				if (!row) continue;
				for (int x = 0; x < w; ++x) {
					const QRgb px = row[x];
					const int a = qAlpha(px);
					if (a <= 0) continue;
					const int g = qGray(px);
					row[x] = qRgba(g, g, g, a);
				}
			}
			return img;
		}
		QVector<double> heightMap;
		try {
			heightMap.resize(w * h);
		} catch (...) {
			return img; // Return unchanged on allocation failure
		}
		for (int y = 0; y < h; ++y) {
			const QRgb *row = reinterpret_cast<const QRgb *>(img.constScanLine(y));
			if (!row) continue;
			for (int x = 0; x < w; ++x) {
				const QRgb px = row[x];
				const double g = double(qGray(px)) / 255.0;
				heightMap[y * w + x] = params.invert ? (1.0 - g) : g;
			}
		}
		const double lx = -0.5, ly = -0.5, lz = 0.707;
		const double reliefStrength = 2.0;
		auto getHeight = [&](int px, int py) -> double {
			px = std::clamp(px, 0, w - 1);
			py = std::clamp(py, 0, h - 1);
			return heightMap[py * w + px];
		};
		for (int y = 0; y < h; ++y) {
			QRgb *row = reinterpret_cast<QRgb *>(img.scanLine(y));
			for (int x = 0; x < w; ++x) {
				const QRgb px = row[x];
				const int a = qAlpha(px);
				if (a <= 0) continue;
				double gx = -getHeight(x-1, y-1) - 2.0*getHeight(x-1, y) - getHeight(x-1, y+1)
				          + getHeight(x+1, y-1) + 2.0*getHeight(x+1, y) + getHeight(x+1, y+1);
				double gy = -getHeight(x-1, y-1) - 2.0*getHeight(x, y-1) - getHeight(x+1, y-1)
				          + getHeight(x-1, y+1) + 2.0*getHeight(x, y+1) + getHeight(x+1, y+1);
				gx *= reliefStrength;
				gy *= reliefStrength;
				const double nx = -gx, ny = -gy, nz = 1.0;
				const double nLen = std::sqrt(nx*nx + ny*ny + nz*nz);
				double lighting = (nx*lx + ny*ly + nz*lz) / nLen;
				lighting = 0.3 + 0.7 * std::max(0.0, lighting);
				lighting = std::clamp(lighting, 0.0, 1.0);
				const int out = int(std::lround(lighting * 255.0));
				row[x] = qRgba(out, out, out, a);
			}
		}
		return img;
	}

	// Edge detection
	if (mode == RasterMode::EdgeDetect) {
		QVector<int> lum(w * h, 255);
		for (int y = 0; y < h; ++y) {
			const QRgb *scanline = reinterpret_cast<const QRgb *>(img.constScanLine(y));
			for (int x = 0; x < w; ++x) {
				lum[y * w + x] = displayGrayFromPixel(scanline[x], invertFlag);
			}
		}
		const int thr = std::clamp(params.thresholdValue, 0, 255);
		for (int y = 0; y < h; ++y) {
			QRgb *row = reinterpret_cast<QRgb *>(img.scanLine(y));
			for (int x = 0; x < w; ++x) {
				if (x == 0 || y == 0 || x == w - 1 || y == h - 1) {
					row[x] = qRgba(255, 255, 255, qAlpha(row[x]));
					continue;
				}
				const int p00 = lum[(y-1)*w+(x-1)], p10 = lum[(y-1)*w+x], p20 = lum[(y-1)*w+(x+1)];
				const int p01 = lum[y*w+(x-1)], p21 = lum[y*w+(x+1)];
				const int p02 = lum[(y+1)*w+(x-1)], p12 = lum[(y+1)*w+x], p22 = lum[(y+1)*w+(x+1)];
				const int gx = (p20 + 2*p21 + p22) - (p00 + 2*p01 + p02);
				const int gy = (p02 + 2*p12 + p22) - (p00 + 2*p10 + p20);
				const int mag = std::clamp(int(std::hypot(double(gx), double(gy)) / 4.0), 0, 255);
				const int out = (mag >= thr) ? 0 : 255;
				row[x] = qRgba(out, out, out, qAlpha(row[x]));
			}
		}
		return img;
	}

	// Newsprint halftone
	if (mode == RasterMode::NewsprintHalftone) {
		const int cellSize = kNewsprintCellSize;
		for (int y = 0; y < h; ++y) {
			QRgb *row = reinterpret_cast<QRgb *>(img.scanLine(y));
			for (int x = 0; x < w; ++x) {
				const QRgb px = row[x];
				const int a = qAlpha(px);
				if (a <= 0) continue;
				const double lum = double(displayGrayFromPixel(px, invertFlag)) / 255.0;
				const int cx = x % cellSize, cy = y % cellSize;
				const double dx = double(cx) - double(cellSize - 1) / 2.0;
				const double dy = double(cy) - double(cellSize - 1) / 2.0;
				const double dist = std::sqrt(dx*dx + dy*dy);
				const double maxDist = double(cellSize) / 2.0 * std::sqrt(2.0);
				const double dotRadius = (1.0 - lum) * maxDist;
				const int out = (dist <= dotRadius) ? 0 : 255;
				row[x] = qRgba(out, out, out, a);
			}
		}
		return img;
	}

	// CrossHatch
	if (mode == RasterMode::CrossHatch) {
		QVector<int> lum(w * h, 255);
		for (int y = 0; y < h; ++y) {
			const QRgb *scanline = reinterpret_cast<const QRgb *>(img.constScanLine(y));
			for (int x = 0; x < w; ++x) {
				lum[y * w + x] = displayGrayFromPixel(scanline[x], invertFlag);
			}
		}
		for (int y = 0; y < h; ++y) {
			QRgb *row = reinterpret_cast<QRgb *>(img.scanLine(y));
			for (int x = 0; x < w; ++x) {
				const int gray = lum[y * w + x];
				const int a = qAlpha(row[x]);
				bool hatch = false;
				if (gray < kCrossHatchDarkest && ((x + y) % 3 == 0)) hatch = true;
				if (gray < kCrossHatchDark && ((x - y + 1000) % 4 == 0)) hatch = true;
				if (gray < kCrossHatchMedium && (y % 5 == 0)) hatch = true;
				if (gray < kCrossHatchLight && (x % 6 == 0)) hatch = true;
				row[x] = qRgba(hatch ? 0 : 255, hatch ? 0 : 255, hatch ? 0 : 255, a);
			}
		}
		return img;
	}

	// Posterize
	if (mode == RasterMode::Posterize) {
		const int levels = std::clamp(params.powerLevels, 2, 16);
		const double step = 255.0 / double(levels - 1);
		for (int y = 0; y < h; ++y) {
			QRgb *row = reinterpret_cast<QRgb *>(img.scanLine(y));
			for (int x = 0; x < w; ++x) {
				const QRgb px = row[x];
				const int a = qAlpha(px);
				if (a <= 0) continue;
				const int gray = displayGrayFromPixel(px, invertFlag);
				const int level = int(std::round(double(gray) / 255.0 * double(levels - 1)));
				const int out = std::clamp(int(std::round(double(level) * step)), 0, 255);
				row[x] = qRgba(out, out, out, a);
			}
		}
		return img;
	}

	// Sketch / Pencil effect - classic Photoshop technique
	if (mode == RasterMode::Sketch) {
		if (w < 3 || h < 3) return img;
		
		// Step 1: Convert to grayscale
		QVector<int> gray(w * h);
		for (int y = 0; y < h; ++y) {
			const QRgb *scanline = reinterpret_cast<const QRgb *>(img.constScanLine(y));
			for (int x = 0; x < w; ++x) {
				gray[y * w + x] = qGray(scanline[x]);
			}
		}
		
		// Step 2: Create inverted copy
		QVector<int> inverted(w * h);
		for (int i = 0; i < w * h; ++i) {
			inverted[i] = 255 - gray[i];
		}
		
		// Step 3: Apply strong Gaussian blur to inverted image
		QVector<int> blurred = inverted;
		const int blurRadius = std::max(kSketchMinBlurRadius, std::min(w, h) / kSketchBlurRadiusDivisor);
		for (int pass = 0; pass < kSketchBlurPasses; ++pass) {
			QVector<int> temp(w * h, 0);
			for (int y = 0; y < h; ++y) {
				for (int x = 0; x < w; ++x) {
					int sum = 0, count = 0;
					for (int dx = -blurRadius; dx <= blurRadius; ++dx) {
						const int nx = std::clamp(x + dx, 0, w - 1);
						sum += blurred[y * w + nx];
						++count;
					}
					temp[y * w + x] = sum / count;
				}
			}
			for (int y = 0; y < h; ++y) {
				for (int x = 0; x < w; ++x) {
					int sum = 0, count = 0;
					for (int dy = -blurRadius; dy <= blurRadius; ++dy) {
						const int ny = std::clamp(y + dy, 0, h - 1);
						sum += temp[ny * w + x];
						++count;
					}
					blurred[y * w + x] = sum / count;
				}
			}
		}
		
		// Step 4: Color Dodge blend
		for (int y = 0; y < h; ++y) {
			QRgb *row = reinterpret_cast<QRgb *>(img.scanLine(y));
			for (int x = 0; x < w; ++x) {
				const int a = qAlpha(row[x]);
				if (a <= 0) continue;
				
				const int g = gray[y * w + x];
				const int b = blurred[y * w + x];
				
				int result;
				if (b >= 255) {
					result = 255;
				} else {
					result = std::clamp((g * 255) / (255 - b + 1), 0, 255);
				}
				
				result = std::clamp((result - 128) * 2 + 128, 0, 255);
				
				if (invertFlag) {
					result = 255 - result;
				}
				
				row[x] = qRgba(result, result, result, a);
			}
		}
		return img;
	}

	// Line Art - pure black outlines on white
	if (mode == RasterMode::LineArt) {
		if (w < 3 || h < 3) return img;
		QVector<int> lum(w * h, 255);
		for (int y = 0; y < h; ++y) {
			const QRgb *scanline = reinterpret_cast<const QRgb *>(img.constScanLine(y));
			for (int x = 0; x < w; ++x) {
				lum[y * w + x] = displayGrayFromPixel(scanline[x], invertFlag);
			}
		}
		const int lowThreshold = kLineArtLowThreshold, highThreshold = kLineArtHighThreshold;
		for (int y = 0; y < h; ++y) {
			QRgb *row = reinterpret_cast<QRgb *>(img.scanLine(y));
			for (int x = 0; x < w; ++x) {
				const int a = qAlpha(row[x]);
				if (x == 0 || y == 0 || x == w - 1 || y == h - 1) {
					row[x] = qRgba(255, 255, 255, a);
					continue;
				}
				const int p00 = lum[(y-1)*w+(x-1)], p10 = lum[(y-1)*w+x], p20 = lum[(y-1)*w+(x+1)];
				const int p01 = lum[y*w+(x-1)], p21 = lum[y*w+(x+1)];
				const int p02 = lum[(y+1)*w+(x-1)], p12 = lum[(y+1)*w+x], p22 = lum[(y+1)*w+(x+1)];
				const int gx = (p20 + 2*p21 + p22) - (p00 + 2*p01 + p02);
				const int gy = (p02 + 2*p12 + p22) - (p00 + 2*p10 + p20);
				const int mag = int(std::hypot(double(gx), double(gy)) / 4.0);
				const int out = (mag >= highThreshold) ? 0 : ((mag >= lowThreshold) ? 128 : 255);
				const int finalGray = (out < 192) ? 0 : 255;
				row[x] = qRgba(finalGray, finalGray, finalGray, a);
			}
		}
		return img;
	}

	// Cartoon - bold outlines with flat posterized fills
	if (mode == RasterMode::Cartoon) {
		if (w < 3 || h < 3) return img;
		QVector<int> lum(w * h, 255);
		for (int y = 0; y < h; ++y) {
			const QRgb *scanline = reinterpret_cast<const QRgb *>(img.constScanLine(y));
			for (int x = 0; x < w; ++x) {
				lum[y * w + x] = displayGrayFromPixel(scanline[x], invertFlag);
			}
		}
		const int levels = kCartoonLevels;
		const double step = 255.0 / double(levels - 1);
		QVector<int> poster(w * h, 255);
		for (int i = 0; i < w * h; ++i) {
			const int level = int(std::round(double(lum[i]) / 255.0 * double(levels - 1)));
			poster[i] = std::clamp(int(std::round(double(level) * step)), 0, 255);
		}
		const int edgeThreshold = kCartoonEdgeThreshold;
		for (int y = 0; y < h; ++y) {
			QRgb *row = reinterpret_cast<QRgb *>(img.scanLine(y));
			for (int x = 0; x < w; ++x) {
				const int a = qAlpha(row[x]);
				if (x == 0 || y == 0 || x == w - 1 || y == h - 1) {
					row[x] = qRgba(poster[y*w+x], poster[y*w+x], poster[y*w+x], a);
					continue;
				}
				const int p00 = lum[(y-1)*w+(x-1)], p10 = lum[(y-1)*w+x], p20 = lum[(y-1)*w+(x+1)];
				const int p01 = lum[y*w+(x-1)], p21 = lum[y*w+(x+1)];
				const int p02 = lum[(y+1)*w+(x-1)], p12 = lum[(y+1)*w+x], p22 = lum[(y+1)*w+(x+1)];
				const int gx = (p20 + 2*p21 + p22) - (p00 + 2*p01 + p02);
				const int gy = (p02 + 2*p12 + p22) - (p00 + 2*p10 + p20);
				const int mag = int(std::hypot(double(gx), double(gy)) / 4.0);
				const int out = (mag >= edgeThreshold) ? 0 : poster[y*w+x];
				row[x] = qRgba(out, out, out, a);
			}
		}
		return img;
	}

	// Error diffusion dithering modes
	struct DitherTap { int dx; int dy; double w; };
	auto runErrorDiffusion = [&](const QVector<DitherTap> &taps, double div) {
		int maxDy = 0;
		for (const auto &t : taps) maxDy = std::max(maxDy, t.dy);
		QVector<QVector<double>> err(maxDy + 1, QVector<double>(w, 0.0));
		auto addErr = [&](int dy, int x, double e, double wt) {
			if (dy < 0 || dy >= err.size()) return;
			if (x < 0 || x >= err[dy].size()) return;
			err[dy][x] += e * wt;
		};
		for (int y = 0; y < h; ++y) {
			const QRgb *scanlineIn = reinterpret_cast<const QRgb *>(img.constScanLine(y));
			QRgb *scanlineOut = reinterpret_cast<QRgb *>(img.scanLine(y));
			for (int x = 0; x < w; ++x) {
				const QRgb px = scanlineIn[x];
				const int a = qAlpha(px);
				if (a <= 0) continue;
				double lumVal = double(displayGrayFromPixel(px, invertFlag)) + err[0][x];
				lumVal = std::clamp(lumVal, 0.0, 255.0);
				const int outGray = (lumVal >= 128.0) ? 255 : 0;
				scanlineOut[x] = qRgba(outGray, outGray, outGray, a);
				const double e = lumVal - double(outGray);
				for (const auto &t : taps) {
					addErr(t.dy, x + t.dx, e, t.w / div);
				}
			}
			for (int i = 0; i < maxDy; ++i) {
				err[i] = err[i + 1];
			}
			err[maxDy].fill(0.0);
		}
	};

	if (mode == RasterMode::FloydSteinbergDither || mode == RasterMode::InvertDither) {
		runErrorDiffusion({{1,0,7},{-1,1,3},{0,1,5},{1,1,1}}, 16.0);
		return img;
	}
	if (mode == RasterMode::JarvisDither) {
		runErrorDiffusion({{1,0,7},{2,0,5},{-2,1,3},{-1,1,5},{0,1,7},{1,1,5},{2,1,3},{-2,2,1},{-1,2,3},{0,2,5},{1,2,3},{2,2,1}}, 48.0);
		return img;
	}
	if (mode == RasterMode::AtkinsonDither) {
		runErrorDiffusion({{1,0,1},{2,0,1},{-1,1,1},{0,1,1},{1,1,1},{0,2,1}}, 8.0);
		return img;
	}
	if (mode == RasterMode::SierraDither) {
		runErrorDiffusion({{1,0,5},{2,0,3},{-2,1,2},{-1,1,4},{0,1,5},{1,1,4},{2,1,2},{-1,2,2},{0,2,3},{1,2,2}}, 32.0);
		return img;
	}
	if (mode == RasterMode::StuckiDither) {
		runErrorDiffusion({{1,0,8},{2,0,4},{-2,1,2},{-1,1,4},{0,1,8},{1,1,4},{2,1,2},{-2,2,1},{-1,2,2},{0,2,4},{1,2,2},{2,2,1}}, 42.0);
		return img;
	}
	if (mode == RasterMode::BurkesDither) {
		runErrorDiffusion({{1,0,8},{2,0,4},{-2,1,2},{-1,1,4},{0,1,8},{1,1,4},{2,1,2}}, 32.0);
		return img;
	}

	// AdaptiveThreshold
	if (mode == RasterMode::AdaptiveThreshold) {
		QVector<int> lum(w * h, 255);
		for (int y = 0; y < h; ++y) {
			const QRgb *scanline = reinterpret_cast<const QRgb *>(img.constScanLine(y));
			for (int x = 0; x < w; ++x) {
				lum[y * w + x] = displayGrayFromPixel(scanline[x], invertFlag);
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
		const int radius = kAdaptiveThresholdRadius;
		const double bias = (double(std::clamp(params.thresholdValue, 0, 255)) - 128.0) / 2.0;
		for (int y = 0; y < h; ++y) {
			QRgb *row = reinterpret_cast<QRgb *>(img.scanLine(y));
			for (int x = 0; x < w; ++x) {
				const int x0 = std::max(0, x - radius);
				const int y0 = std::max(0, y - radius);
				const int x1 = std::min(w, x + radius + 1);
				const int y1 = std::min(h, y + radius + 1);
				const int count = (x1 - x0) * (y1 - y0);
				const qint64 sum = integral[y1 * (w + 1) + x1] - integral[y0 * (w + 1) + x1]
				                 - integral[y1 * (w + 1) + x0] + integral[y0 * (w + 1) + x0];
				const double mean = double(sum) / double(count);
				const int pix = lum[y * w + x];
				const int out = (double(pix) > mean + bias) ? 255 : 0;
				row[x] = qRgba(out, out, out, qAlpha(row[x]));
			}
		}
		return img;
	}

	// Fallback: just convert to grayscale
	for (int y = 0; y < h; ++y) {
		QRgb *row = reinterpret_cast<QRgb *>(img.scanLine(y));
		for (int x = 0; x < w; ++x) {
			const QRgb px = row[x];
			const int a = qAlpha(px);
			if (a <= 0) continue;
			const int out = displayGrayFromPixel(px, invertFlag);
			row[x] = qRgba(out, out, out, a);
		}
	}
	return img;
	} catch (...) {
		return img;
	}
}

} // namespace laserapp
