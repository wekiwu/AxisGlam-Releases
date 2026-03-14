// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "gcode_raster_modes.h"
#include <algorithm>
#include <cmath>

namespace laserapp {

// --- Named constants for raster mode parameters ---
namespace {
constexpr int kAdaptiveThresholdRadius = 7;          // Window radius for adaptive threshold
constexpr int kNewsprintCellSize = 6;                 // Cell size for newsprint halftone
constexpr int kCrossHatchDarkest = 64;                // Gray threshold for densest hatch
constexpr int kCrossHatchDark = 128;                  // Gray threshold for cross-hatch
constexpr int kCrossHatchMedium = 192;                // Gray threshold for horizontal lines
constexpr int kCrossHatchLight = 224;                 // Gray threshold for vertical lines
constexpr int kLineArtLowThreshold = 20;              // Sobel magnitude for weak edges
constexpr int kLineArtHighThreshold = 50;             // Sobel magnitude for strong edges
constexpr int kCartoonLevels = 4;                     // Posterization levels for cartoon
constexpr int kCartoonEdgeThreshold = 30;             // Edge detection threshold for cartoon
constexpr int kSketchBlurPasses = 2;                  // Gaussian blur passes for sketch
constexpr int kSketchMinBlurRadius = 3;               // Minimum blur radius for sketch
constexpr int kSketchBlurRadiusDivisor = 40;          // Image dimension divisor for blur radius
} // anonymous namespace

void computeRasterModePowerGrid(
	QVector<QVector<int>> &power,
	const QImage &img,
	RasterMode mode,
	const GcodeSettings &gs,
	int maxPowerS,
	bool bidirectional)
{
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
			auto addErr = [&](int dy, int x, double e, double wt) {
				if (dy < 0 || dy >= err.size()) return;
				if (x < 0 || x >= err[dy].size()) return;
				err[dy][x] += e * wt;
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
		const int radius = kAdaptiveThresholdRadius;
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
		const int cellSize = kNewsprintCellSize;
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
				if (gray < kCrossHatchDarkest && ((x + y) % 3 == 0)) hatch = true;
				if (gray < kCrossHatchDark && ((x - y + 1000) % 4 == 0)) hatch = true;
				if (gray < kCrossHatchMedium && (y % 5 == 0)) hatch = true;
				if (gray < kCrossHatchLight && (x % 6 == 0)) hatch = true;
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
		// Sketch / pencil effect â€” Gaussian blur + Color Dodge blend
		// (matches preview in raster_toolchain.cpp for WYSIWYG)
		const int w = img.width();
		const int h = img.height();
		if (w < 3 || h < 3) {
			for (int y = 0; y < h; ++y)
				for (int x = 0; x < w; ++x)
					power[y][x] = 0;
		} else {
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
			// Step 3: Apply strong Gaussian blur to inverted image (box blur x2)
			QVector<int> blurred = inverted;
			const int blurRadius = std::max(kSketchMinBlurRadius, std::min(w, h) / kSketchBlurRadiusDivisor);
			for (int pass = 0; pass < kSketchBlurPasses; ++pass) {
				QVector<int> temp(w * h, 0);
				for (int y = 0; y < h; ++y) {
					for (int x = 0; x < w; ++x) {
						int sum = 0, count = 0;
						for (int bx = -blurRadius; bx <= blurRadius; ++bx) {
							const int nx = std::clamp(x + bx, 0, w - 1);
							sum += blurred[y * w + nx];
							++count;
						}
						temp[y * w + x] = sum / count;
					}
				}
				for (int y = 0; y < h; ++y) {
					for (int x = 0; x < w; ++x) {
						int sum = 0, count = 0;
						for (int by = -blurRadius; by <= blurRadius; ++by) {
							const int ny = std::clamp(y + by, 0, h - 1);
							sum += temp[ny * w + x];
							++count;
						}
						blurred[y * w + x] = sum / count;
					}
				}
			}
			// Step 4: Color Dodge blend + contrast boost
			for (int y = 0; y < h; ++y) {
				for (int x = 0; x < w; ++x) {
					const int a = qAlpha(reinterpret_cast<const QRgb *>(img.constScanLine(y))[x]);
					if (a <= 8) {
						power[y][x] = 0;
						continue;
					}
					const int g = gray[y * w + x];
					const int b = blurred[y * w + x];
					int result;
					if (b >= 255) {
						result = 255;
					} else {
						result = std::clamp((g * 255) / (255 - b + 1), 0, 255);
					}
					result = std::clamp((result - 128) * 2 + 128, 0, 255);
					if (gs.rasterInvert) {
						result = 255 - result;
					}
					power[y][x] = quantizePower(result);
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
			const int lowThreshold = kLineArtLowThreshold;
			const int highThreshold = kLineArtHighThreshold;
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
					const int finalGray = (out < 192) ? 0 : 255;
					power[y][x] = quantizePower(finalGray);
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
			const int levels = kCartoonLevels;
			const double step = 255.0 / double(levels - 1);
			QVector<int> poster(w * h, 255);
			for (int i = 0; i < w * h; ++i) {
				const int level = int(std::round(double(lum[i]) / 255.0 * double(levels - 1)));
				poster[i] = std::clamp(int(std::round(double(level) * step)), 0, 255);
			}
			const int edgeThreshold = kCartoonEdgeThreshold;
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
}

} // namespace laserapp

