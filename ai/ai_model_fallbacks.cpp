// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "ai_model_runner.h"
#include "potrace_vectorizer.h"

namespace laserapp::ai {

QImage AiModelRunner::denoiseFallback(const QImage &input, const DenoiseParams &params) {
	// Simple bilateral filter approximation for denoising
	QImage img = input.convertToFormat(QImage::Format_ARGB32);
	if (img.isNull()) {
		return input.copy();
	}
	const int w = img.width();
	const int h = img.height();
	if (w < 3 || h < 3) return img;

	const int strength = std::clamp(params.strength, 0, 100);
	const int radius = 1 + (strength / 25); // 1-5 based on strength
	const double sigmaColor = 10.0 + strength * 0.5;
	const double sigmaSpace = double(radius);

	QImage result(w, h, QImage::Format_ARGB32);
	for (int y = 0; y < h; ++y) {
		QRgb *outRow = reinterpret_cast<QRgb *>(result.scanLine(y));
		const auto *imgRow = reinterpret_cast<const QRgb *>(img.constScanLine(y));
		for (int x = 0; x < w; ++x) {
			double sumR = 0, sumG = 0, sumB = 0, sumW = 0;
			const QRgb centerPx = imgRow[x];
			const int cR = qRed(centerPx), cG = qGreen(centerPx), cB = qBlue(centerPx);
			
			for (int dy = -radius; dy <= radius; ++dy) {
				int ny = std::clamp(y + dy, 0, h - 1);
				const auto *nRow = reinterpret_cast<const QRgb *>(img.constScanLine(ny));
				for (int dx = -radius; dx <= radius; ++dx) {
					int nx = std::clamp(x + dx, 0, w - 1);
					const QRgb px = nRow[nx];
					const int pR = qRed(px), pG = qGreen(px), pB = qBlue(px);
					
					// Spatial weight
					double spatialDist = std::sqrt(double(dx*dx + dy*dy));
					double spatialW = std::exp(-spatialDist * spatialDist / (2.0 * sigmaSpace * sigmaSpace));
					
					// Color weight
					double colorDist = std::sqrt(double((pR-cR)*(pR-cR) + (pG-cG)*(pG-cG) + (pB-cB)*(pB-cB)));
					double colorW = std::exp(-colorDist * colorDist / (2.0 * sigmaColor * sigmaColor));
					
					double w = spatialW * colorW;
					sumR += pR * w;
					sumG += pG * w;
					sumB += pB * w;
					sumW += w;
				}
			}
			
			if (sumW > 0) {
				outRow[x] = qRgba(
					std::clamp(int(sumR / sumW), 0, 255),
					std::clamp(int(sumG / sumW), 0, 255),
					std::clamp(int(sumB / sumW), 0, 255),
					qAlpha(centerPx)
				);
			} else {
				outRow[x] = centerPx;
			}
		}
	}
	return result;
}

QImage AiModelRunner::styleFallback(const QImage &input, const StyleTransferParams &params) {
	try {
		QImage img = input.convertToFormat(QImage::Format_ARGB32);
		if (img.isNull()) {
			return input.copy();
		}
		const int w = img.width();
		const int h = img.height();
		if (w < 3 || h < 3) return img;

		const double strength = std::clamp(params.strength, 0.0, 1.0);

		QImage result = img.copy(); // start from original to ensure all pixels are initialized
		if (result.isNull()) {
			return img;
		}

		switch (params.style) {
		case StyleTransferParams::Style::Sketch:
		case StyleTransferParams::Style::Pencil: {
			// Sobel edge detection for sketch effect
			const double multiplier = (params.style == StyleTransferParams::Style::Pencil) ? 1.5 : 1.0;
			for (int y = 1; y < h - 1; ++y) {
				QRgb *outRow = reinterpret_cast<QRgb *>(result.scanLine(y));
				const auto *rowPrev = reinterpret_cast<const QRgb *>(img.constScanLine(y - 1));
				const auto *rowCurr = reinterpret_cast<const QRgb *>(img.constScanLine(y));
				const auto *rowNext = reinterpret_cast<const QRgb *>(img.constScanLine(y + 1));
				for (int x = 1; x < w - 1; ++x) {
					// Get 3x3 neighborhood grayscale values
					int p[3][3];
					const QRgb *rows[3] = {rowPrev, rowCurr, rowNext};
					for (int dy = -1; dy <= 1; ++dy) {
						for (int dx = -1; dx <= 1; ++dx) {
							p[dy+1][dx+1] = qGray(rows[dy+1][x+dx]);
						}
					}
					// Sobel kernels
					int gx = -p[0][0] + p[0][2] - 2*p[1][0] + 2*p[1][2] - p[2][0] + p[2][2];
					int gy = -p[0][0] - 2*p[0][1] - p[0][2] + p[2][0] + 2*p[2][1] + p[2][2];
					int edge = std::min(255, int(std::sqrt(gx*gx + gy*gy)));
					int val = 255 - int(edge * strength * multiplier);
					val = std::clamp(val, 0, 255);
					outRow[x] = qRgba(val, val, val, qAlpha(rowCurr[x]));
				}
			}
			// Handle borders
			for (int y = 0; y < h; ++y) {
				const auto *imgRow = reinterpret_cast<const QRgb *>(img.constScanLine(y));
				if (y == 0 || y == h-1) {
					QRgb *row = reinterpret_cast<QRgb *>(result.scanLine(y));
					for (int x = 0; x < w; ++x) {
						int g = qGray(imgRow[x]);
						row[x] = qRgba(g, g, g, qAlpha(imgRow[x]));
					}
				} else {
					QRgb *row = reinterpret_cast<QRgb *>(result.scanLine(y));
					int g0 = qGray(imgRow[0]);
					row[0] = qRgba(g0, g0, g0, qAlpha(imgRow[0]));
					int g1 = qGray(imgRow[w-1]);
					row[w-1] = qRgba(g1, g1, g1, qAlpha(imgRow[w-1]));
				}
			}
			break;
		}
		case StyleTransferParams::Style::LineArt: {
			// Canny-like edge detection
			for (int y = 1; y < h - 1; ++y) {
				QRgb *outRow = reinterpret_cast<QRgb *>(result.scanLine(y));
				const auto *rowPrev = reinterpret_cast<const QRgb *>(img.constScanLine(y - 1));
				const auto *rowCurr = reinterpret_cast<const QRgb *>(img.constScanLine(y));
				const auto *rowNext = reinterpret_cast<const QRgb *>(img.constScanLine(y + 1));
				for (int x = 1; x < w - 1; ++x) {
					int gx = qGray(rowCurr[x+1]) - qGray(rowCurr[x-1]);
					int gy = qGray(rowNext[x]) - qGray(rowPrev[x]);
					int edge = std::min(255, int(std::sqrt(gx*gx + gy*gy) * 2));
					int threshold = int(128 * (1.0 - strength));
					int val = (edge > threshold) ? 0 : 255;
					outRow[x] = qRgba(val, val, val, qAlpha(rowCurr[x]));
				}
			}
			for (int y = 0; y < h; ++y) {
				QRgb *row = reinterpret_cast<QRgb *>(result.scanLine(y));
				const auto *imgRow = reinterpret_cast<const QRgb *>(img.constScanLine(y));
				if (y == 0 || y == h-1) {
					for (int x = 0; x < w; ++x) row[x] = qRgba(255, 255, 255, qAlpha(imgRow[x]));
				} else {
					row[0] = qRgba(255, 255, 255, qAlpha(imgRow[0]));
					row[w-1] = qRgba(255, 255, 255, qAlpha(imgRow[w-1]));
				}
			}
			break;
		}
		case StyleTransferParams::Style::Stipple: {
			// Stipple effect using dithering
			for (int y = 0; y < h; ++y) {
				QRgb *outRow = reinterpret_cast<QRgb *>(result.scanLine(y));
				const auto *imgRow = reinterpret_cast<const QRgb *>(img.constScanLine(y));
				for (int x = 0; x < w; ++x) {
					int g = qGray(imgRow[x]);
					// Bayer 4x4 dithering
					static const int bayer[4][4] = {
						{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}
					};
					double threshold = (bayer[y % 4][x % 4] + 0.5) / 16.0;
					double lum = g / 255.0;
					int val = (lum > threshold * (1.0 + (1.0 - strength))) ? 255 : 0;
					outRow[x] = qRgba(val, val, val, qAlpha(imgRow[x]));
				}
			}
			break;
		}
		case StyleTransferParams::Style::Woodcut: {
			// High contrast posterization with edge enhancement
			for (int y = 0; y < h; ++y) {
				QRgb *outRow = reinterpret_cast<QRgb *>(result.scanLine(y));
				const auto *imgRow = reinterpret_cast<const QRgb *>(img.constScanLine(y));
				for (int x = 0; x < w; ++x) {
					int g = qGray(imgRow[x]);
					int levels = 3 + int((1.0 - strength) * 4);
					int level = (g * levels) / 256;
					int val = (level * 255) / (levels - 1);
					outRow[x] = qRgba(val, val, val, qAlpha(imgRow[x]));
				}
			}
			break;
		}
		case StyleTransferParams::Style::Cartoon: {
			// Posterization with edge overlay
			// First pass: posterize
			for (int y = 0; y < h; ++y) {
				QRgb *outRow = reinterpret_cast<QRgb *>(result.scanLine(y));
				const auto *imgRow = reinterpret_cast<const QRgb *>(img.constScanLine(y));
				for (int x = 0; x < w; ++x) {
					QRgb px = imgRow[x];
					int levels = 6;
					int r = ((qRed(px) * levels) / 256) * 255 / (levels - 1);
					int g = ((qGreen(px) * levels) / 256) * 255 / (levels - 1);
					int b = ((qBlue(px) * levels) / 256) * 255 / (levels - 1);
					outRow[x] = qRgba(r, g, b, qAlpha(px));
				}
			}
			// Second pass: add edges
			QImage edged = result.copy();
			if (edged.isNull()) {
				return result;
			}
			for (int y = 1; y < h - 1; ++y) {
				QRgb *outRow = reinterpret_cast<QRgb *>(result.scanLine(y));
				const auto *edgePrev = reinterpret_cast<const QRgb *>(edged.constScanLine(y - 1));
				const auto *edgeCurr = reinterpret_cast<const QRgb *>(edged.constScanLine(y));
				const auto *edgeNext = reinterpret_cast<const QRgb *>(edged.constScanLine(y + 1));
				for (int x = 1; x < w - 1; ++x) {
					int gx = qGray(edgeCurr[x+1]) - qGray(edgeCurr[x-1]);
					int gy = qGray(edgeNext[x]) - qGray(edgePrev[x]);
					int edge = std::min(255, int(std::sqrt(gx*gx + gy*gy) * 2));
					if (edge > 30) {
						outRow[x] = qRgba(0, 0, 0, qAlpha(edgeCurr[x]));
					}
				}
			}
			break;
		}
		case StyleTransferParams::Style::Watercolor:
		case StyleTransferParams::Style::OilPaint: {
			// Simple kuwahara-like filter for paint effect
			const int maxRadius = std::min(w, h) / 4;
			const int radius = std::clamp(3 + int(strength * 10.0), 3, maxRadius);
			for (int y = radius; y < h - radius; ++y) {
				QRgb *outRow = reinterpret_cast<QRgb *>(result.scanLine(y));
				const auto *imgRow = reinterpret_cast<const QRgb *>(img.constScanLine(y));
				for (int x = radius; x < w - radius; ++x) {
					// Sample 4 quadrants and pick the one with lowest variance
					struct Region { double sumR, sumG, sumB, sumSqR, sumSqG, sumSqB; int count; };
					Region regions[4] = {};
					int offsets[4][2] = {{-1,-1}, {1,-1}, {-1,1}, {1,1}};
					for (int q = 0; q < 4; ++q) {
						for (int dy = 0; dy <= radius; ++dy) {
							int ny = std::clamp(y + offsets[q][1] * dy, 0, h - 1);
							const auto *nRow = reinterpret_cast<const QRgb *>(img.constScanLine(ny));
							for (int dx = 0; dx <= radius; ++dx) {
								int nx = std::clamp(x + offsets[q][0] * dx, 0, w - 1);
								QRgb px = nRow[nx];
								regions[q].sumR += qRed(px);
								regions[q].sumG += qGreen(px);
								regions[q].sumB += qBlue(px);
								regions[q].sumSqR += qRed(px) * qRed(px);
								regions[q].sumSqG += qGreen(px) * qGreen(px);
								regions[q].sumSqB += qBlue(px) * qBlue(px);
								regions[q].count++;
							}
						}
					}
					// Average all regions for smoothing effect
					double totalR = 0, totalG = 0, totalB = 0;
					int totalCount = 0;
					for (int q = 0; q < 4; ++q) {
						totalR += regions[q].sumR;
						totalG += regions[q].sumG;
						totalB += regions[q].sumB;
						totalCount += regions[q].count;
					}
					int r = std::clamp(int(totalR / totalCount), 0, 255);
					int g = std::clamp(int(totalG / totalCount), 0, 255);
					int b = std::clamp(int(totalB / totalCount), 0, 255);
					outRow[x] = qRgba(r, g, b, qAlpha(imgRow[x]));
				}
			}
			// Fill borders
			for (int y = 0; y < radius; ++y) {
				auto *dstRow = reinterpret_cast<QRgb *>(result.scanLine(y));
				const auto *srcRow = reinterpret_cast<const QRgb *>(img.constScanLine(y));
				std::memcpy(dstRow, srcRow, w * sizeof(QRgb));
			}
			for (int y = h - radius; y < h; ++y) {
				auto *dstRow = reinterpret_cast<QRgb *>(result.scanLine(y));
				const auto *srcRow = reinterpret_cast<const QRgb *>(img.constScanLine(y));
				std::memcpy(dstRow, srcRow, w * sizeof(QRgb));
			}
			for (int y = radius; y < h - radius; ++y) {
				auto *dstRow = reinterpret_cast<QRgb *>(result.scanLine(y));
				const auto *srcRow = reinterpret_cast<const QRgb *>(img.constScanLine(y));
				for (int x = 0; x < radius; ++x)
					dstRow[x] = srcRow[x];
				for (int x = w - radius; x < w; ++x)
					dstRow[x] = srcRow[x];
			}
			break;
		}
		default:
			break;
		}

		// Blend with original if preserveColors
		if (params.preserveColors && params.style != StyleTransferParams::Style::Cartoon) {
			for (int y = 0; y < h; ++y) {
				QRgb *row = reinterpret_cast<QRgb *>(result.scanLine(y));
				const auto *imgRow = reinterpret_cast<const QRgb *>(img.constScanLine(y));
				for (int x = 0; x < w; ++x) {
					QRgb orig = imgRow[x];
					int gray = qGray(row[x]);
					// Use original color with style luminance
					double factor = gray / 255.0;
					int r = std::clamp(int(qRed(orig) * factor), 0, 255);
					int g = std::clamp(int(qGreen(orig) * factor), 0, 255);
					int b = std::clamp(int(qBlue(orig) * factor), 0, 255);
					row[x] = qRgba(r, g, b, qAlpha(orig));
				}
			}
		}

		return result;
	} catch (...) {
		return input.convertToFormat(QImage::Format_ARGB32);
	}
}

QImage AiModelRunner::depthFallback(const QImage &input, const DepthEstimationParams &params) {
	try {
		if (input.isNull()) {
			return QImage(1, 1, QImage::Format_Grayscale8);
		}

		QImage rgb = input.convertToFormat(QImage::Format_RGB32);
		if (rgb.isNull()) {
			return QImage();
		}

		const int w = rgb.width();
		const int h = rgb.height();

		QImage depth;

		switch (params.mode) {
		case DepthEstimationParams::Mode::Luminance: {
			// Smooth luminance-based height map
			depth = QImage(w, h, QImage::Format_Grayscale8);
			for (int y = 0; y < h; ++y) {
				uchar *drow = depth.scanLine(y);
				const QRgb *srow = reinterpret_cast<const QRgb*>(rgb.constScanLine(y));
				for (int x = 0; x < w; ++x) {
					drow[x] = static_cast<uchar>(qGray(srow[x]));
				}
			}
			// Optional gentle blur (3x3 box) to smooth banding
			QImage blurred = depth.copy();
			if (blurred.isNull()) return QImage();
			for (int y = 1; y < h - 1; ++y) {
				uchar *brow = blurred.scanLine(y);
				for (int x = 1; x < w - 1; ++x) {
					int sum = 0;
					for (int ky = -1; ky <= 1; ++ky) {
						const uchar *src = depth.constScanLine(y + ky);
						sum += src[x - 1] + src[x] + src[x + 1];
					}
					brow[x] = static_cast<uchar>(sum / 9);
				}
			}
			depth = blurred;
			break;
		}
		case DepthEstimationParams::Mode::Edges: {
			// Sobel edge-based relief
			depth = QImage(w, h, QImage::Format_Grayscale8);
			depth.fill(0);
			for (int y = 1; y < h - 1; ++y) {
				uchar *drow = depth.scanLine(y);
				const auto *rowPrev = reinterpret_cast<const QRgb *>(rgb.constScanLine(y - 1));
				const auto *rowCurr = reinterpret_cast<const QRgb *>(rgb.constScanLine(y));
				const auto *rowNext = reinterpret_cast<const QRgb *>(rgb.constScanLine(y + 1));
				for (int x = 1; x < w - 1; ++x) {
					int gx = 0, gy = 0;
					gx += -1 * qGray(rowPrev[x-1]);
					gx += -2 * qGray(rowCurr[x-1]);
					gx += -1 * qGray(rowNext[x-1]);
					gx +=  1 * qGray(rowPrev[x+1]);
					gx +=  2 * qGray(rowCurr[x+1]);
					gx +=  1 * qGray(rowNext[x+1]);
					gy += -1 * qGray(rowPrev[x-1]);
					gy += -2 * qGray(rowPrev[x]);
					gy += -1 * qGray(rowPrev[x+1]);
					gy +=  1 * qGray(rowNext[x-1]);
					gy +=  2 * qGray(rowNext[x]);
					gy +=  1 * qGray(rowNext[x+1]);
					double mag = std::sqrt(gx*gx + gy*gy);
					int val = static_cast<int>(std::min(255.0, mag / 2.0));
					drow[x] = static_cast<uchar>(val);
				}
			}
			break;
		}
		case DepthEstimationParams::Mode::Monocular: {
			// Heuristic monocular: smoothed luminance + edge shaping
			QImage luma(w, h, QImage::Format_Grayscale8);
			for (int y = 0; y < h; ++y) {
				uchar *lrow = luma.scanLine(y);
				const QRgb *srow = reinterpret_cast<const QRgb*>(rgb.constScanLine(y));
				for (int x = 0; x < w; ++x) {
					lrow[x] = static_cast<uchar>(qGray(srow[x]));
				}
			}
			// Blur luminance
			QImage blurred = luma.copy();
			if (blurred.isNull()) return QImage();
			for (int y = 1; y < h - 1; ++y) {
				uchar *brow = blurred.scanLine(y);
				for (int x = 1; x < w - 1; ++x) {
					int sum = 0;
					for (int ky = -1; ky <= 1; ++ky) {
						const uchar *src = luma.constScanLine(y + ky);
						sum += src[x - 1] + src[x] + src[x + 1];
					}
					brow[x] = static_cast<uchar>(sum / 9);
				}
			}
			// Edges from luma
			QImage edge(w, h, QImage::Format_Grayscale8);
			edge.fill(0);
			for (int y = 1; y < h - 1; ++y) {
				uchar *erow = edge.scanLine(y);
				for (int x = 1; x < w - 1; ++x) {
					int gx = 0, gy = 0;
					const uchar *r0 = luma.constScanLine(y - 1);
					const uchar *r1 = luma.constScanLine(y);
					const uchar *r2 = luma.constScanLine(y + 1);
					gx += -1 * r0[x-1] + -2 * r1[x-1] + -1 * r2[x-1];
					gx +=  1 * r0[x+1] +  2 * r1[x+1] +  1 * r2[x+1];
					gy += -1 * r0[x-1] + -2 * r0[x] + -1 * r0[x+1];
					gy +=  1 * r2[x-1] +  2 * r2[x] +  1 * r2[x+1];
					double mag = std::sqrt(gx*gx + gy*gy);
					int val = static_cast<int>(std::min(255.0, mag / 2.0));
					erow[x] = static_cast<uchar>(val);
				}
			}
			// Combine blurred luminance with edge shaping
			depth = QImage(w, h, QImage::Format_Grayscale8);
			for (int y = 0; y < h; ++y) {
				const uchar *brow = blurred.constScanLine(y);
				const uchar *erow = edge.constScanLine(y);
				uchar *drow = depth.scanLine(y);
				for (int x = 0; x < w; ++x) {
					int base = brow[x];
					int e = erow[x];
					int v = base - static_cast<int>(e * 0.25);
					drow[x] = static_cast<uchar>(std::max(0, std::min(255, v)));
				}
			}
			break;
		}
		case DepthEstimationParams::Mode::Relief3D: {
			// Sculpted relief: heavy smoothing + edge carving and gentle gamma shaping
			QImage gray(w, h, QImage::Format_Grayscale8);
			for (int y = 0; y < h; ++y) {
				uchar *grow = gray.scanLine(y);
				const QRgb *srow = reinterpret_cast<const QRgb*>(rgb.constScanLine(y));
				for (int x = 0; x < w; ++x) {
					grow[x] = static_cast<uchar>(qGray(srow[x]));
				}
			}

			auto blur3x3 = [&](const QImage &src) {
				QImage dst(src.size(), src.format());
				dst.fill(0);
				const int sw = src.width();
				const int sh = src.height();
				for (int y = 1; y < sh - 1; ++y) {
					uchar *drow = dst.scanLine(y);
					const uchar *r0 = src.constScanLine(y - 1);
					const uchar *r1 = src.constScanLine(y);
					const uchar *r2 = src.constScanLine(y + 1);
					for (int x = 1; x < sw - 1; ++x) {
						int sum = r0[x-1] + r0[x] + r0[x+1]
							+ r1[x-1] + r1[x] + r1[x+1]
							+ r2[x-1] + r2[x] + r2[x+1];
						drow[x] = static_cast<uchar>(sum / 9);
					}
				}
				// Preserve borders
				for (int x = 0; x < sw; ++x) {
					dst.scanLine(0)[x] = src.constScanLine(0)[x];
					dst.scanLine(sh - 1)[x] = src.constScanLine(sh - 1)[x];
				}
				for (int y = 0; y < sh; ++y) {
					dst.scanLine(y)[0] = src.constScanLine(y)[0];
					dst.scanLine(y)[sw - 1] = src.constScanLine(y)[sw - 1];
				}
				return dst;
			};

			QImage smoothSmall = blur3x3(gray);
			if (smoothSmall.isNull()) return QImage();
			smoothSmall = blur3x3(smoothSmall);
			if (smoothSmall.isNull()) return QImage();
			QImage smoothLarge = smoothSmall;
			smoothLarge = blur3x3(smoothLarge);
			if (smoothLarge.isNull()) return QImage();
			smoothLarge = blur3x3(smoothLarge);
			if (smoothLarge.isNull()) return QImage();

			QImage edge = QImage(w, h, QImage::Format_Grayscale8);
			edge.fill(0);
			for (int y = 1; y < h - 1; ++y) {
				uchar *erow = edge.scanLine(y);
				const uchar *r0 = smoothSmall.constScanLine(y - 1);
				const uchar *r1 = smoothSmall.constScanLine(y);
				const uchar *r2 = smoothSmall.constScanLine(y + 1);
				for (int x = 1; x < w - 1; ++x) {
					int gx = -r0[x-1] - 2 * r1[x-1] - r2[x-1] + r0[x+1] + 2 * r1[x+1] + r2[x+1];
					int gy = -r0[x-1] - 2 * r0[x] - r0[x+1] + r2[x-1] + 2 * r2[x] + r2[x+1];
					double mag = std::sqrt(gx * gx + gy * gy);
					int val = static_cast<int>(std::min(255.0, mag * 0.6));
					erow[x] = static_cast<uchar>(val);
				}
			}

			depth = QImage(w, h, QImage::Format_Grayscale8);
			for (int y = 0; y < h; ++y) {
				const uchar *srow = smoothSmall.constScanLine(y);
				const uchar *lrow = smoothLarge.constScanLine(y);
				const uchar *erow = edge.constScanLine(y);
				uchar *drow = depth.scanLine(y);
				for (int x = 0; x < w; ++x) {
					int base = (2 * static_cast<int>(srow[x]) + static_cast<int>(lrow[x])) / 3;
					int carved = base - static_cast<int>(erow[x] * 0.35) + 8; // carve with edges, slight lift
					carved = std::clamp(carved, 0, 255);
					double t = carved / 255.0;
					double gamma = 0.9;
					int shaped = static_cast<int>(std::pow(t, gamma) * 255.0 + 0.5);
					drow[x] = static_cast<uchar>(std::clamp(shaped, 0, 255));
				}
			}
			break;
		}
		}

		// Invert if requested
		if (params.invert) {
			for (int y = 0; y < h; ++y) {
				uchar *drow = depth.scanLine(y);
				for (int x = 0; x < w; ++x) {
					drow[x] = 255 - drow[x];
				}
			}
		}

		// Normalize if requested
		if (params.normalize) {
			uchar minVal = 255, maxVal = 0;
			for (int y = 0; y < h; ++y) {
				const uchar *drow = depth.constScanLine(y);
				for (int x = 0; x < w; ++x) {
					minVal = std::min(minVal, drow[x]);
					maxVal = std::max(maxVal, drow[x]);
				}
			}
			if (maxVal > minVal) {
				for (int y = 0; y < h; ++y) {
					uchar *drow = depth.scanLine(y);
					for (int x = 0; x < w; ++x) {
						int normalized = static_cast<int>(255.0 * (drow[x] - minVal) / (maxVal - minVal));
						drow[x] = static_cast<uchar>(std::max(0, std::min(255, normalized)));
					}
				}
			}
		}

		// Contrast adjustment
		if (params.contrast != 1.0f && params.contrast > 0.01f) {
			for (int y = 0; y < h; ++y) {
				uchar *drow = depth.scanLine(y);
				for (int x = 0; x < w; ++x) {
					int val = drow[x];
					int centered = val - 128;
					int adjusted = static_cast<int>(centered * params.contrast) + 128;
					drow[x] = static_cast<uchar>(std::max(0, std::min(255, adjusted)));
				}
			}
		}

		// Colorize if requested
		QImage result = depth.copy();
		if (params.colorize) {
			result = QImage(w, h, QImage::Format_RGB32);
			for (int y = 0; y < h; ++y) {
				const uchar *drow = depth.constScanLine(y);
				QRgb *rrow = reinterpret_cast<QRgb*>(result.scanLine(y));
				for (int x = 0; x < w; ++x) {
					uchar val = drow[x];
					double t = val / 255.0;
					int r = static_cast<int>(255 * std::max(0.0, (t - 0.33) * 1.5));
					int g = static_cast<int>(255 * (1.0 - std::abs(t - 0.5) * 2.0));
					int b = static_cast<int>(255 * (1.0 - t));
					rrow[x] = qRgb(r, g, b);
				}
			}
		}

		return result;
	} catch (...) {
		return input.copy();
	}
}

QImage AiModelRunner::colorizeFallback(const QImage &input, const ColorizeParams &params) {
	// Luminance-preserving colorization with auto white balance support
	QImage img = input.convertToFormat(QImage::Format_ARGB32);
	if (img.isNull()) {
		return input.copy();
	}
	const int w = img.width();
	const int h = img.height();
	
	if (w > 4096 || h > 4096) {
		return input.copy();
	}
	
	// Check if the image is grayscale (all channels equal within tolerance)
	bool isGray = true;
	for (int y = 0; y < std::min(h, 20) && isGray; ++y) {
		const auto *row = reinterpret_cast<const QRgb *>(img.constScanLine(y));
		for (int x = 0; x < std::min(w, 20) && isGray; ++x) {
			const QRgb px = row[x];
			if (std::abs(qRed(px) - qGreen(px)) > 5 || std::abs(qGreen(px) - qBlue(px)) > 5) {
				isGray = false;
			}
		}
	}
	
	if (!isGray) {
		// Already color — adjust saturation while preserving luminance
		for (int y = 0; y < h; ++y) {
			QRgb *row = reinterpret_cast<QRgb *>(img.scanLine(y));
			for (int x = 0; x < w; ++x) {
				const QRgb px = row[x];
				const int r = qRed(px), g = qGreen(px), b = qBlue(px);
				const int lum = (r * 299 + g * 587 + b * 114) / 1000;
				const int nr = std::clamp(int(lum + (r - lum) * params.saturation), 0, 255);
				const int ng = std::clamp(int(lum + (g - lum) * params.saturation), 0, 255);
				const int nb = std::clamp(int(lum + (b - lum) * params.saturation), 0, 255);
				row[x] = qRgba(nr, ng, nb, qAlpha(px));
			}
		}
		return img;
	}
	
	// Grayscale → color: luminance-based zone colorization
	// Assign warm tones to highlights, neutral mid-tones, cooler shadows
	// This produces a natural-looking warm/cool palette rather than flat sepia
	
	// Optional auto white balance: compute luminance histogram and stretch
	int lumMin = 255, lumMax = 0;
	if (params.autoWhiteBalance) {
		std::array<int, 256> hist{};
		for (int y = 0; y < h; ++y) {
			const auto *row = reinterpret_cast<const QRgb *>(img.constScanLine(y));
			for (int x = 0; x < w; ++x) {
				hist[qGray(row[x])]++;
			}
		}
		const int totalPx = w * h;
		const int clipLow = totalPx / 200;   // 0.5% clip
		const int clipHigh = totalPx / 200;
		int cumLow = 0;
		for (int i = 0; i < 256; ++i) {
			cumLow += hist[i];
			if (cumLow >= clipLow) { lumMin = i; break; }
		}
		int cumHigh = 0;
		for (int i = 255; i >= 0; --i) {
			cumHigh += hist[i];
			if (cumHigh >= clipHigh) { lumMax = i; break; }
		}
		if (lumMax <= lumMin) { lumMin = 0; lumMax = 255; }
	}
	
	for (int y = 0; y < h; ++y) {
		QRgb *row = reinterpret_cast<QRgb *>(img.scanLine(y));
		for (int x = 0; x < w; ++x) {
			int lum = qGray(row[x]);
			
			// White balance stretch
			if (params.autoWhiteBalance && lumMax > lumMin) {
				lum = std::clamp((lum - lumMin) * 255 / (lumMax - lumMin), 0, 255);
			}
			
			// Zone-based colorization:
			// Shadows (0-85):    cool blue-gray tint
			// Midtones (85-170): warm neutral (slight skin warmth)
			// Highlights (170+): warm golden
			const double t = lum / 255.0;
			double r, g, b;
			if (t < 0.333) {
				// Shadows: blue-gray
				const double s = t / 0.333;
				r = lum * (0.85 + 0.05 * s);
				g = lum * (0.88 + 0.04 * s);
				b = lum * (0.95 + 0.02 * s);
			} else if (t < 0.667) {
				// Midtones: warm neutral
				const double s = (t - 0.333) / 0.334;
				r = lum * (0.90 + 0.15 * s);
				g = lum * (0.92 + 0.03 * s);
				b = lum * (0.97 - 0.12 * s);
			} else {
				// Highlights: golden warm
				r = lum * 1.05;
				g = lum * 0.95;
				b = lum * 0.85;
			}
			
			// Apply saturation control
			const double sat = params.saturation;
			const int fr = std::clamp(int(lum + (r - lum) * sat), 0, 255);
			const int fg = std::clamp(int(lum + (g - lum) * sat), 0, 255);
			const int fb = std::clamp(int(lum + (b - lum) * sat), 0, 255);
			
			row[x] = qRgba(fr, fg, fb, qAlpha(row[x]));
		}
	}
	
	return img;
}

QImage AiModelRunner::inpaintFallback(const QImage &input, const QImage &mask, const InpaintParams &params) {
	// Gradient-guided diffusion inpainting with boundary-weighted propagation
	QImage img = input.convertToFormat(QImage::Format_ARGB32);
	if (img.isNull()) {
		return input.copy();
	}
	const int w = img.width();
	const int h = img.height();
	if (w < 3 || h < 3) return img;
	
	// Build mask image
	QImage maskImg;
	if (mask.isNull() || mask.width() == 0 || mask.height() == 0) {
		// Use alpha channel as mask (transparent = inpaint)
		maskImg = QImage(w, h, QImage::Format_Grayscale8);
		for (int y = 0; y < h; ++y) {
			const QRgb *srcRow = reinterpret_cast<const QRgb *>(img.constScanLine(y));
			uchar *mrow = maskImg.scanLine(y);
			for (int x = 0; x < w; ++x) {
				mrow[x] = (qAlpha(srcRow[x]) < 128) ? 255 : 0;
			}
		}
		bool hasMask = false;
		for (int y = 0; y < h && !hasMask; ++y) {
			const uchar *mrow = maskImg.constScanLine(y);
			for (int x = 0; x < w && !hasMask; ++x) {
				if (mrow[x] > 0) hasMask = true;
			}
		}
		if (!hasMask) return img;
	} else {
		maskImg = mask.convertToFormat(QImage::Format_Grayscale8);
		if (maskImg.size() != img.size()) {
			maskImg = maskImg.scaled(w, h, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
		}
	}
	
	// Dilate mask if requested
	if (params.dilateRadius > 0.5) {
		QImage dilated(w, h, QImage::Format_Grayscale8);
		const int radius = int(params.dilateRadius);
		for (int y = 0; y < h; ++y) {
			uchar *outRow = dilated.scanLine(y);
			for (int x = 0; x < w; ++x) {
				uchar maxVal = 0;
				for (int dy = -radius; dy <= radius; ++dy) {
					for (int dx = -radius; dx <= radius; ++dx) {
						const int nx = std::clamp(x + dx, 0, w - 1);
						const int ny = std::clamp(y + dy, 0, h - 1);
						maxVal = std::max(maxVal, maskImg.constScanLine(ny)[nx]);
					}
				}
				outRow[x] = maxVal;
			}
		}
		maskImg = dilated;
	}
	
	// Compute distance from each masked pixel to nearest non-masked pixel
	// This allows boundary-weighted propagation (closer pixels get filled first)
	std::vector<int> dist(w * h, std::numeric_limits<int>::max());
	std::vector<std::pair<int,int>> frontier;
	for (int y = 0; y < h; ++y) {
		const uchar *mrow = maskImg.constScanLine(y);
		for (int x = 0; x < w; ++x) {
			if (mrow[x] < 128) {
				dist[y * w + x] = 0;
			} else {
				// Check if adjacent to a non-masked pixel
				bool onBoundary = false;
				const int dx4[] = {-1, 1, 0, 0};
				const int dy4[] = {0, 0, -1, 1};
				for (int d = 0; d < 4; ++d) {
					const int nx = x + dx4[d], ny = y + dy4[d];
					if (nx >= 0 && nx < w && ny >= 0 && ny < h
					    && maskImg.constScanLine(ny)[nx] < 128) {
						onBoundary = true;
						break;
					}
				}
				if (onBoundary) {
					dist[y * w + x] = 1;
					frontier.push_back({x, y});
				}
			}
		}
	}
	
	// BFS to compute distances
	size_t fi = 0;
	while (fi < frontier.size()) {
		auto [fx, fy] = frontier[fi++];
		const int cd = dist[fy * w + fx];
		const int dx4[] = {-1, 1, 0, 0};
		const int dy4[] = {0, 0, -1, 1};
		for (int d = 0; d < 4; ++d) {
			const int nx = fx + dx4[d], ny = fy + dy4[d];
			if (nx >= 0 && nx < w && ny >= 0 && ny < h
			    && dist[ny * w + nx] > cd + 1) {
				dist[ny * w + nx] = cd + 1;
				frontier.push_back({nx, ny});
			}
		}
	}
	
	// Find max distance for iteration scaling
	int maxDist = 1;
	for (int i = 0; i < w * h; ++i) {
		if (dist[i] < std::numeric_limits<int>::max())
			maxDist = std::max(maxDist, dist[i]);
	}
	
	// Gradient-guided iterative diffusion
	// More iterations = better quality, scale with mask size
	QImage result = img.copy();
	if (result.isNull()) return QImage();
	const int iterations = std::min(100, maxDist * 3 + 20);
	
	for (int iter = 0; iter < iterations; ++iter) {
		QImage next = result.copy();
		if (next.isNull()) return QImage();
		
		for (int y = 1; y < h - 1; ++y) {
			QRgb *outRow = reinterpret_cast<QRgb *>(next.scanLine(y));
			const QRgb *prevRow = reinterpret_cast<const QRgb *>(result.constScanLine(y - 1));
			const QRgb *curRow = reinterpret_cast<const QRgb *>(result.constScanLine(y));
			const QRgb *nextRow = reinterpret_cast<const QRgb *>(result.constScanLine(y + 1));
			const uchar *mrow = maskImg.constScanLine(y);
			for (int x = 1; x < w - 1; ++x) {
				if (mrow[x] < 128) continue;
				
				// Weight neighbors by inverse distance-to-boundary
				// Neighbors closer to known pixels contribute more
				const int dx4[] = {-1, 1, 0, 0};
				const int dy4[] = {0, 0, -1, 1};
				const QRgb neighbors[4] = {curRow[x-1], curRow[x+1], prevRow[x], nextRow[x]};
				
				double sumR = 0, sumG = 0, sumB = 0, sumW = 0;
				for (int d = 0; d < 4; ++d) {
					const int nx = x + dx4[d], ny = y + dy4[d];
					const int nd = dist[ny * w + nx];
					const double weight = 1.0 / (1.0 + nd * 0.5);
					sumR += qRed(neighbors[d]) * weight;
					sumG += qGreen(neighbors[d]) * weight;
					sumB += qBlue(neighbors[d]) * weight;
					sumW += weight;
				}
				
				if (sumW > 0) {
					outRow[x] = qRgba(
						std::clamp(int(sumR / sumW), 0, 255),
						std::clamp(int(sumG / sumW), 0, 255),
						std::clamp(int(sumB / sumW), 0, 255),
						255);
				}
			}
		}
		result = next;
	}
	
	return result;
}

QImage AiModelRunner::edgesFallback(const QImage &input) {
	// HED-like holistically-nested edge detection (simplified to Sobel + multi-scale)
	QImage gray = input.convertToFormat(QImage::Format_Grayscale8);
	if (gray.isNull()) {
		return input.copy();
	}
	const int w = gray.width();
	const int h = gray.height();
	if (w < 3 || h < 3) return gray;

	QImage edges(w, h, QImage::Format_Grayscale8);
	edges.fill(0);
	
	// Multi-scale edge detection
	for (int scale = 1; scale <= 3; ++scale) {
		for (int y = scale; y < h - scale; ++y) {
			uchar *outRow = edges.scanLine(y);
			for (int x = scale; x < w - scale; ++x) {
				int gx = gray.constScanLine(y)[x + scale] - gray.constScanLine(y)[x - scale];
				int gy = gray.constScanLine(y + scale)[x] - gray.constScanLine(y - scale)[x];
				int mag = std::min(255, int(std::sqrt(gx*gx + gy*gy)));
				outRow[x] = std::max(outRow[x], static_cast<uchar>(mag));
			}
		}
	}
	
	return edges;
}

QPainterPath AiModelRunner::vectorizeFallback(const QImage &input, const VectorizeParams &params) {
#ifdef QT_DEBUG
	qDebug() << "VectorizeFallback: Starting with image size" << input.size() << "params simplify:" << params.simplifyLevel;
#endif
	QImage edges = edgesFallback(input);
	if (edges.isNull()) return QPainterPath();

	PotraceOptions opts;
	opts.simplifyLevel = params.simplifyLevel;
	opts.detectCorners = params.detectCorners;
	opts.smoothness = params.smoothness;
	opts.closedPaths = params.outputClosedPaths;
	opts.threshold = 25; // Low threshold suited for Sobel edge magnitudes
	opts.invert = params.invert;
	opts.cornerAngle = params.cornerAngle;
	opts.minArea = params.minArea;
	opts.thinEdges = params.thinEdges;

	QPainterPath path = PotraceVectorizer::vectorize(edges, opts);
#ifdef QT_DEBUG
	qDebug() << "VectorizeFallback: Returning path with" << path.elementCount() << "elements";
#endif
	return path;
}

VectorizeResult AiModelRunner::vectorizeFallbackFull(const QImage &input, const VectorizeParams &params) {
#ifdef QT_DEBUG
	qDebug() << "VectorizeFallbackFull: Starting with image size" << input.size();
#endif
	QImage edges = edgesFallback(input);
	if (edges.isNull()) return {};

	PotraceOptions opts;
	opts.simplifyLevel = params.simplifyLevel;
	opts.detectCorners = params.detectCorners;
	opts.smoothness = params.smoothness;
	opts.closedPaths = params.outputClosedPaths;
	opts.threshold = 25;
	opts.invert = params.invert;
	opts.cornerAngle = params.cornerAngle;
	opts.minArea = params.minArea;
	opts.thinEdges = params.thinEdges;

	VectorizeResult result = PotraceVectorizer::vectorizeFull(edges, opts);
	result.usedFallback = true;
	return result;
}

// ===== Public API Implementations =====


} // namespace laserapp::ai
