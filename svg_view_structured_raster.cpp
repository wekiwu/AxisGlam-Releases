// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

// Raster preview helpers extracted from svg_view_structured.cpp.
// Pure functions - no SvgView state access.

#include "pch.h"
#include "svg_view_internal.h"
#include "svg_structured.h"
#include "gcode_export.h"
#include "raster_toolchain.h"
#include <QColor>
#include <QImage>
#include <QPixmap>
#include <QVector>
#include <cmath>

static bool hueInRange(int h, int start, int end) {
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

QPixmap applyHueBandFilter(const QPixmap &pm, const laserapp::SvgShape &shape) {
		if (pm.isNull() || shape.type != laserapp::SvgShapeType::Image || !shape.hueBandEnabled) {
			return pm;
		}
		QImage img = pm.toImage().convertToFormat(QImage::Format_ARGB32);
		const int w = img.width();
		const int h = img.height();
		if (w <= 0 || h <= 0) {
			return pm;
		}
		const int start = std::clamp(shape.hueStartDeg, 0, 359);
		const int end = std::clamp(shape.hueEndDeg, 0, 359);
		const int overlap = std::clamp(shape.hueOverlapDeg, 0, 180);
		const double neutralW = std::clamp(shape.hueNeutralAlpha, 0, 255) / 255.0;

		for (int y = 0; y < h; ++y) {
			QRgb *line = reinterpret_cast<QRgb *>(img.scanLine(y));
			for (int x = 0; x < w; ++x) {
				const QRgb px = line[x];
				const int a = qAlpha(px);
				if (a == 0) continue;
				QColor c = QColor::fromRgba(px);
				int hh = -1, ss = 0, vv = 0, aa = 0;
				c.getHsv(&hh, &ss, &vv, &aa);
				double wgt = 0.0;
				// Treat very low saturation as "neutral" (no defined hue).
				if (hh < 0 || ss < 16) {
					wgt = neutralW;
				} else if (hueInRange(hh, start, end)) {
					wgt = 1.0;
				} else if (overlap > 0) {
					const int d = std::min(circularDistanceDeg(hh, start), circularDistanceDeg(hh, end));
					if (d <= overlap) {
						wgt = 1.0 - (double(d) / double(overlap));
					}
				}
				const int na = int(std::round(a * std::clamp(wgt, 0.0, 1.0)));
				line[x] = qRgba(qRed(px), qGreen(px), qBlue(px), na);
			}
		}
		return QPixmap::fromImage(img);
	}

QImage applyRasterOverridesLivePreview(QImage img, const laserapp::SvgShape &shape) {
			if (img.isNull() || img.width() <= 0 || img.height() <= 0) {
				return img;
			}
			if (shape.type != laserapp::SvgShapeType::Image) {
				return img;
			}
			// Always apply raster mode if one is set (no longer require rasterOverridesEnabled flag)
			if (shape.rasterModeOverride < 0) {
				return img; // Mode negative means "None" - no processing
			}
			if (img.format() != QImage::Format_ARGB32 && img.format() != QImage::Format_ARGB32_Premultiplied && img.format() != QImage::Format_RGB32) {
				img = img.convertToFormat(QImage::Format_ARGB32);
			}

			// Preprocess (brightness/sharpen/tone/levels + autolevel/contrast/despeckle), then optional threshold.
			laserapp::RasterToneSettings tone;
			tone.enabled = shape.rasterToneEnabled;
			tone.black = std::clamp(shape.rasterToneBlack, 0, 255);
			tone.white = std::clamp(shape.rasterToneWhite, 0, 255);
			tone.gamma100 = std::clamp(shape.rasterToneGamma100, 10, 500);
			img = laserapp::applyRasterPreprocess(std::move(img),
											shape.rasterAutoLevelOverride,
											shape.rasterBrightnessOverride,
											shape.rasterContrastOverride,
											shape.rasterSharpenOverride,
											shape.rasterDespeckleOverride,
											tone);
			if (shape.rasterThresholdEnabled) {
				laserapp::RasterThresholdSettings ts;
				ts.enabled = true;
				ts.autoThreshold = shape.rasterThresholdAuto;
				ts.threshold = std::clamp(shape.rasterThresholdValue, 0, 255);
				img = laserapp::applyBinaryThreshold(std::move(img), ts, /*invertForDecision=*/shape.rasterInvertOverride, nullptr);
			}

			const laserapp::RasterMode mode = laserapp::RasterMode(shape.rasterModeOverride);
			const bool invertFlag = (mode == laserapp::RasterMode::InvertDither) ? !shape.rasterInvertOverride : shape.rasterInvertOverride;
			// Map into a display grayscale where darker means "more burn".
			auto displayGrayFromPixel = [&](QRgb px, bool invert) -> int {
				const int g = qGray(px);
				const int burn = invert ? g : (255 - g);
				return std::clamp(255 - burn, 0, 255);
			};

			if (mode == laserapp::RasterMode::GrayscalePower) {
				for (int y = 0; y < img.height(); ++y) {
					QRgb *row = reinterpret_cast<QRgb *>(img.scanLine(y));
					for (int x = 0; x < img.width(); ++x) {
						const QRgb px = row[x];
						const int a = qAlpha(px);
						if (a <= 0) continue;
						const int out = displayGrayFromPixel(px, invertFlag);
						row[x] = qRgba(out, out, out, a);
					}
				}
				return img;
			}

			if (mode == laserapp::RasterMode::GrayscaleFixedPower) {
				const int thr = shape.rasterThresholdEnabled ? std::clamp(shape.rasterThresholdValue, 0, 255) : 128;
				for (int y = 0; y < img.height(); ++y) {
					QRgb *row = reinterpret_cast<QRgb *>(img.scanLine(y));
					for (int x = 0; x < img.width(); ++x) {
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

			if (mode == laserapp::RasterMode::Bayer4x4Halftone || mode == laserapp::RasterMode::Bayer8x8Halftone || mode == laserapp::RasterMode::DotScreenHalftone) {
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
					QRgb *row = reinterpret_cast<QRgb *>(img.scanLine(y));
					for (int x = 0; x < img.width(); ++x) {
						const QRgb px = row[x];
						const int a = qAlpha(px);
						if (a <= 0) continue;
						const double lum = double(displayGrayFromPixel(px, invertFlag)) / 255.0;
						double t = 0.0;
						if (mode == laserapp::RasterMode::Bayer8x8Halftone) {
							t = (double(bayer8[y & 7][x & 7]) + 0.5) / 64.0;
						} else if (mode == laserapp::RasterMode::DotScreenHalftone) {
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

			if (mode == laserapp::RasterMode::HeightMapRelief) {
				// True bas-relief effect: simulate directional lighting on a height map
				// Grayscale values represent height, we compute surface normals and apply lighting
				const int w = img.width();
				const int h = img.height();
				if (w < 2 || h < 2) return img;
				
				// Build height map from grayscale
				QVector<double> heightMap(w * h);
				for (int y = 0; y < h; ++y) {
					const auto *row = reinterpret_cast<const QRgb *>(img.constScanLine(y));
					for (int x = 0; x < w; ++x) {
						const QRgb px = row[x];
						const double g = double(qGray(px)) / 255.0;
						// Treat lighter pixels as higher (raised) in the relief
						heightMap[y * w + x] = shape.rasterInvertOverride ? (1.0 - g) : g;
					}
				}
				
				// Light direction (normalized) - from upper-left at 45 degrees
				const double lightX = -0.707; // light coming from left
				const double lightY = -0.707; // light coming from top
				const double lightZ = 0.5;    // light angle above surface
				const double lightLen = std::sqrt(lightX*lightX + lightY*lightY + lightZ*lightZ);
				const double lx = lightX / lightLen;
				const double ly = lightY / lightLen;
				const double lz = lightZ / lightLen;
				
				// Relief strength (how much the height differences affect lighting)
				const double reliefStrength = 2.0;
				
				// Apply emboss effect using Sobel-like gradient computation
				for (int y = 0; y < h; ++y) {
					QRgb *row = reinterpret_cast<QRgb *>(img.scanLine(y));
					for (int x = 0; x < w; ++x) {
						const QRgb px = row[x];
						const int a = qAlpha(px);
						if (a <= 0) continue;
						
						// Compute gradient using Sobel operators
						double gx = 0.0, gy = 0.0;
						
						// Get neighboring heights with boundary handling
						auto getHeight = [&](int px, int py) -> double {
							px = std::clamp(px, 0, w - 1);
							py = std::clamp(py, 0, h - 1);
							return heightMap[py * w + px];
						};
						
						// Sobel X gradient (horizontal edges)
						gx = -getHeight(x-1, y-1) - 2.0*getHeight(x-1, y) - getHeight(x-1, y+1)
						   + getHeight(x+1, y-1) + 2.0*getHeight(x+1, y) + getHeight(x+1, y+1);
						
						// Sobel Y gradient (vertical edges)  
						gy = -getHeight(x-1, y-1) - 2.0*getHeight(x, y-1) - getHeight(x+1, y-1)
						   + getHeight(x-1, y+1) + 2.0*getHeight(x, y+1) + getHeight(x+1, y+1);
						
						// Scale gradients for relief effect
						gx *= reliefStrength;
						gy *= reliefStrength;
						
						// Compute surface normal (unnormalized is fine for dot product direction)
						// Normal = (-dz/dx, -dz/dy, 1) for a height field
						const double nx = -gx;
						const double ny = -gy;
						const double nz = 1.0;
						const double nLen = std::sqrt(nx*nx + ny*ny + nz*nz);
						
						// Compute lighting (dot product of normal and light direction)
						double lighting = (nx*lx + ny*ly + nz*lz) / nLen;
						
						// Add ambient light and clamp
						const double ambient = 0.3;
						lighting = ambient + (1.0 - ambient) * std::max(0.0, lighting);
						lighting = std::clamp(lighting, 0.0, 1.0);
						
						// Apply lighting to create embossed appearance
						const int out = int(std::lround(lighting * 255.0));
						row[x] = qRgba(out, out, out, a);
					}
				}
				return img;
			}

			if (mode == laserapp::RasterMode::AdaptiveThreshold) {
				const int w = img.width();
				const int h = img.height();
				QVector<int> lum(w * h, 255);
				for (int y = 0; y < h; ++y) {
					const auto *row = reinterpret_cast<const QRgb *>(img.constScanLine(y));
					for (int x = 0; x < w; ++x) {
						lum[y * w + x] = displayGrayFromPixel(row[x], invertFlag);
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
				const double bias = (double(std::clamp(shape.rasterThresholdValue, 0, 255)) - 128.0) / 2.0;
				for (int y = 0; y < h; ++y) {
					QRgb *row = reinterpret_cast<QRgb *>(img.scanLine(y));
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
						const int out = (double(lum[y * w + x]) >= thr) ? 255 : 0;
						const int a = qAlpha(row[x]);
						row[x] = qRgba(out, out, out, a);
					}
				}
				return img;
			}

			if (mode == laserapp::RasterMode::EdgeDetect) {
				const int w = img.width();
				const int h = img.height();
				QVector<int> lum(w * h, 255);
				for (int y = 0; y < h; ++y) {
					const auto *row = reinterpret_cast<const QRgb *>(img.constScanLine(y));
					for (int x = 0; x < w; ++x) {
						lum[y * w + x] = displayGrayFromPixel(row[x], invertFlag);
					}
				}
				const int thr = std::clamp(shape.rasterThresholdValue, 0, 255);
				for (int y = 0; y < h; ++y) {
					QRgb *row = reinterpret_cast<QRgb *>(img.scanLine(y));
					for (int x = 0; x < w; ++x) {
						if (x == 0 || y == 0 || x == w - 1 || y == h - 1) {
							row[x] = qRgba(255, 255, 255, qAlpha(row[x]));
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
						const int out = (mag >= thr) ? 0 : 255;
						row[x] = qRgba(out, out, out, qAlpha(row[x]));
					}
				}
				return img;
			}

			// Error diffusion dithering (1-bit)
			struct DitherTap { int dx; int dy; double w; };
			auto runErrorDiffusion = [&](const QVector<DitherTap> &taps, double div) {
				int maxDy = 0;
				for (const auto &t : taps) maxDy = std::max(maxDy, t.dy);
				QVector<QVector<double>> err(maxDy + 1, QVector<double>(img.width(), 0.0));
				auto addErr = [&](int dy, int x, double e, double w) {
					if (dy < 0 || dy >= err.size()) return;
					if (x < 0 || x >= err[dy].size()) return;
					err[dy][x] += e * w;
				};
				for (int y = 0; y < img.height(); ++y) {
					auto *rowOut = reinterpret_cast<QRgb *>(img.scanLine(y));
					for (int x = 0; x < img.width(); ++x) {
						const QRgb px = rowOut[x];
						const int a = qAlpha(px);
						if (a <= 0) continue;
						double lum = double(displayGrayFromPixel(px, invertFlag)) + err[0][x];
						lum = std::clamp(lum, 0.0, 255.0);
						const int outGray = (lum >= 128.0) ? 255 : 0;
						rowOut[x] = qRgba(outGray, outGray, outGray, a);
						const double e = lum - double(outGray);
						for (const auto &t : taps) {
							addErr(t.dy, x + t.dx, e, t.w / div);
						}
					}
					if (!err.isEmpty()) {
						err[0].fill(0.0);
						for (int i = 0; i + 1 < err.size(); ++i) {
							err[i].swap(err[i + 1]);
						}
						if (!err.isEmpty()) err.last().fill(0.0);
					}
				}
			};

			if (mode == laserapp::RasterMode::JarvisDither) {
				const QVector<DitherTap> taps = {
					{1, 0, 7}, {2, 0, 5},
					{-2, 1, 3}, {-1, 1, 5}, {0, 1, 7}, {1, 1, 5}, {2, 1, 3},
					{-2, 2, 1}, {-1, 2, 3}, {0, 2, 5}, {1, 2, 3}, {2, 2, 1},
				};
				runErrorDiffusion(taps, 48.0);
				return img;
			}
			if (mode == laserapp::RasterMode::FloydSteinbergDither || mode == laserapp::RasterMode::InvertDither) {
				const QVector<DitherTap> taps = {
					{1, 0, 7},
					{-1, 1, 3}, {0, 1, 5}, {1, 1, 1},
				};
				runErrorDiffusion(taps, 16.0);
				return img;
			}
			if (mode == laserapp::RasterMode::AtkinsonDither) {
				const QVector<DitherTap> taps = {
					{1, 0, 1}, {2, 0, 1},
					{-1, 1, 1}, {0, 1, 1}, {1, 1, 1},
					{0, 2, 1},
				};
				runErrorDiffusion(taps, 8.0);
				return img;
			}
			if (mode == laserapp::RasterMode::SierraDither) {
				const QVector<DitherTap> taps = {
					{1, 0, 5}, {2, 0, 3},
					{-2, 1, 2}, {-1, 1, 4}, {0, 1, 5}, {1, 1, 4}, {2, 1, 2},
					{-1, 2, 2}, {0, 2, 3}, {1, 2, 2},
				};
				runErrorDiffusion(taps, 32.0);
				return img;
			}
			if (mode == laserapp::RasterMode::StuckiDither) {
				const QVector<DitherTap> taps = {
					{1, 0, 8}, {2, 0, 4},
					{-2, 1, 2}, {-1, 1, 4}, {0, 1, 8}, {1, 1, 4}, {2, 1, 2},
					{-2, 2, 1}, {-1, 2, 2}, {0, 2, 4}, {1, 2, 2}, {2, 2, 1},
				};
				runErrorDiffusion(taps, 42.0);
				return img;
			}
			if (mode == laserapp::RasterMode::BurkesDither) {
				const QVector<DitherTap> taps = {
					{1, 0, 8}, {2, 0, 4},
					{-2, 1, 2}, {-1, 1, 4}, {0, 1, 8}, {1, 1, 4}, {2, 1, 2},
				};
				runErrorDiffusion(taps, 32.0);
				return img;
			}

			// Newsprint halftone - circular dot pattern
			if (mode == laserapp::RasterMode::NewsprintHalftone) {
				const int cellSize = 6; // dot cell size
				for (int y = 0; y < img.height(); ++y) {
					QRgb *row = reinterpret_cast<QRgb *>(img.scanLine(y));
					for (int x = 0; x < img.width(); ++x) {
						const QRgb px = row[x];
						const int a = qAlpha(px);
						if (a <= 0) continue;
						const double lum = double(displayGrayFromPixel(px, invertFlag)) / 255.0;
						// Calculate position within cell
						const int cx = x % cellSize;
						const int cy = y % cellSize;
						const double dx = double(cx) - double(cellSize - 1) / 2.0;
						const double dy = double(cy) - double(cellSize - 1) / 2.0;
						const double dist = std::sqrt(dx * dx + dy * dy);
						const double maxDist = double(cellSize) / 2.0 * std::sqrt(2.0);
						// Dot radius based on intensity
						const double dotRadius = (1.0 - lum) * maxDist;
						const int out = (dist <= dotRadius) ? 0 : 255;
						row[x] = qRgba(out, out, out, a);
					}
				}
				return img;
			}

			// Cross-hatch pattern
			if (mode == laserapp::RasterMode::CrossHatch) {
				const int w = img.width();
				const int h = img.height();
				QVector<int> lum(w * h, 255);
				for (int y = 0; y < h; ++y) {
					const auto *row = reinterpret_cast<const QRgb *>(img.constScanLine(y));
					for (int x = 0; x < w; ++x) {
						lum[y * w + x] = displayGrayFromPixel(row[x], invertFlag);
					}
				}
				for (int y = 0; y < h; ++y) {
					QRgb *row = reinterpret_cast<QRgb *>(img.scanLine(y));
					for (int x = 0; x < w; ++x) {
						const int gray = lum[y * w + x];
						const int a = qAlpha(row[x]);
						// Multiple hatch densities based on darkness
						bool hatch = false;
						// Primary diagonal (darkest areas)
						if (gray < 64 && ((x + y) % 3 == 0)) hatch = true;
						// Secondary diagonal
						if (gray < 128 && ((x - y + 1000) % 4 == 0)) hatch = true;
						// Horizontal lines for mid-tones
						if (gray < 192 && (y % 5 == 0)) hatch = true;
						// Vertical lines for lighter areas
						if (gray < 224 && (x % 6 == 0)) hatch = true;
						row[x] = qRgba(hatch ? 0 : 255, hatch ? 0 : 255, hatch ? 0 : 255, a);
					}
				}
				return img;
			}

			// Posterize - reduce to N discrete levels
			if (mode == laserapp::RasterMode::Posterize) {
				const int levels = std::clamp(shape.rasterPowerLevelsOverride, 2, 16);
				const double step = 255.0 / double(levels - 1);
				for (int y = 0; y < img.height(); ++y) {
					QRgb *row = reinterpret_cast<QRgb *>(img.scanLine(y));
					for (int x = 0; x < img.width(); ++x) {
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
			if (mode == laserapp::RasterMode::Sketch) {
				const int w = img.width();
				const int h = img.height();
				if (w < 3 || h < 3) return img;
				
				// Step 1: Convert to grayscale
				QVector<int> gray(w * h);
				for (int y = 0; y < h; ++y) {
					const auto *row = reinterpret_cast<const QRgb *>(img.constScanLine(y));
					for (int x = 0; x < w; ++x) {
						gray[y * w + x] = qGray(row[x]);
					}
				}
				
				// Step 2: Create inverted copy
				QVector<int> inverted(w * h);
				for (int i = 0; i < w * h; ++i) {
					inverted[i] = 255 - gray[i];
				}
				
				// Step 3: Apply strong Gaussian blur to inverted image
				QVector<int> blurred = inverted;
				const int blurRadius = std::max(3, std::min(w, h) / 40);
				for (int pass = 0; pass < 2; ++pass) {
					QVector<int> temp(w * h, 0);
					// Horizontal pass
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
					// Vertical pass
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
				
				// Step 4: Color Dodge blend: result = base * 255 / (255 - blend)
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
						
						// Increase contrast for more pencil-like strokes
						result = std::clamp((result - 128) * 2 + 128, 0, 255);
						
						// Invert if needed for proper laser engraving (dark = burn)
						if (invertFlag) {
							result = 255 - result;
						}
						
						row[x] = qRgba(result, result, result, a);
					}
				}
				return img;
			}

			// Line Art - pure black outlines on white (coloring book style)
			if (mode == laserapp::RasterMode::LineArt) {
				const int w = img.width();
				const int h = img.height();
				if (w < 3 || h < 3) return img;
				QVector<int> lum(w * h, 255);
				for (int y = 0; y < h; ++y) {
					const auto *row = reinterpret_cast<const QRgb *>(img.constScanLine(y));
					for (int x = 0; x < w; ++x) {
						lum[y * w + x] = displayGrayFromPixel(row[x], invertFlag);
					}
				}
				// Use Canny-like edge detection with hysteresis
				const int lowThreshold = 20;
				const int highThreshold = 50;
				for (int y = 0; y < h; ++y) {
					QRgb *row = reinterpret_cast<QRgb *>(img.scanLine(y));
					for (int x = 0; x < w; ++x) {
						const int a = qAlpha(row[x]);
						if (x == 0 || y == 0 || x == w - 1 || y == h - 1) {
							row[x] = qRgba(255, 255, 255, a);
							continue;
						}
						// Sobel edge detection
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
						// Strong edges are black, everything else is white
						const int out = (mag >= highThreshold) ? 0 : 
						               ((mag >= lowThreshold) ? 128 : 255);
						// Final binary decision
						const int finalGray = (out < 192) ? 0 : 255;
						row[x] = qRgba(finalGray, finalGray, finalGray, a);
					}
				}
				return img;
			}

			// Cartoon - bold outlines with flat posterized fills
			if (mode == laserapp::RasterMode::Cartoon) {
				const int w = img.width();
				const int h = img.height();
				if (w < 3 || h < 3) return img;
				QVector<int> lum(w * h, 255);
				for (int y = 0; y < h; ++y) {
					const auto *row = reinterpret_cast<const QRgb *>(img.constScanLine(y));
					for (int x = 0; x < w; ++x) {
						lum[y * w + x] = displayGrayFromPixel(row[x], invertFlag);
					}
				}
				// Posterize to 4 levels for flat cartoon fills
				const int levels = 4;
				const double step = 255.0 / double(levels - 1);
				QVector<int> poster(w * h, 255);
				for (int i = 0; i < w * h; ++i) {
					const int level = int(std::round(double(lum[i]) / 255.0 * double(levels - 1)));
					poster[i] = std::clamp(int(std::round(double(level) * step)), 0, 255);
				}
				// Edge detection for bold outlines
				const int edgeThreshold = 30;
				for (int y = 0; y < h; ++y) {
					QRgb *row = reinterpret_cast<QRgb *>(img.scanLine(y));
					for (int x = 0; x < w; ++x) {
						const int a = qAlpha(row[x]);
						if (x == 0 || y == 0 || x == w - 1 || y == h - 1) {
							row[x] = qRgba(poster[y * w + x], poster[y * w + x], poster[y * w + x], a);
							continue;
						}
						// Sobel for edge detection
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
						// Bold black outline where edges are strong
						const int out = (mag >= edgeThreshold) ? 0 : poster[y * w + x];
						row[x] = qRgba(out, out, out, a);
					}
				}
				return img;
			}

			return img;
		}
