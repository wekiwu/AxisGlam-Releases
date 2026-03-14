// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "raster_toolchain.h"

#include <QtGui/QColor>
#include <QtGui/QPainter>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <unordered_map>
#include <vector>

namespace laserapp {
namespace {

static inline int clamp255(int v) {
	return std::clamp(v, 0, 255);
}

static inline bool isMostlyTransparent(QRgb px) {
	return qAlpha(px) <= 8;
}

static inline uint64_t keyForPoint(int x, int y) {
	return (uint64_t(uint32_t(x)) << 32) | uint64_t(uint32_t(y));
}

static inline QPoint pointForKey(uint64_t k) {
	return QPoint(int(k >> 32), int(k & 0xFFFFFFFFu));
}

} // namespace

int otsuThreshold255(const QImage &imgIn) {
	if (imgIn.isNull() || imgIn.width() <= 0 || imgIn.height() <= 0) {
		return 128;
	}
	QImage img = imgIn;
	if (img.format() != QImage::Format_ARGB32 && img.format() != QImage::Format_RGB32) {
		img = img.convertToFormat(QImage::Format_ARGB32);
	}
	int hist[256];
	std::fill(std::begin(hist), std::end(hist), 0);
	int total = 0;
	for (int y = 0; y < img.height(); ++y) {
		const QRgb *row = reinterpret_cast<const QRgb *>(img.constScanLine(y));
		for (int x = 0; x < img.width(); ++x) {
			const QRgb px = row[x];
			if (isMostlyTransparent(px)) {
				continue;
			}
			const int g = qGray(px);
			hist[g] += 1;
			total += 1;
		}
	}
	if (total <= 0) {
		return 128;
	}

	double sum = 0.0;
	for (int i = 0; i < 256; ++i) {
		sum += double(i) * double(hist[i]);
	}

	double sumB = 0.0;
	int wB = 0;
	int wF = 0;
	double varMax = -1.0;
	int threshold = 128;
	for (int t = 0; t < 256; ++t) {
		wB += hist[t];
		if (wB == 0) {
			continue;
		}
		wF = total - wB;
		if (wF == 0) {
			break;
		}
		sumB += double(t) * double(hist[t]);
		const double mB = sumB / double(wB);
		const double mF = (sum - sumB) / double(wF);
		const double varBetween = double(wB) * double(wF) * (mB - mF) * (mB - mF);
		if (varBetween > varMax) {
			varMax = varBetween;
			threshold = t;
		}
	}
	return clamp255(threshold);
}

QImage applyBinaryThreshold(QImage img, const RasterThresholdSettings &s, bool invertForDecision, int *outThresholdUsed) {
	if (!s.enabled) {
		if (outThresholdUsed) *outThresholdUsed = -1;
		return img;
	}
	if (img.isNull() || img.width() <= 0 || img.height() <= 0) {
		if (outThresholdUsed) *outThresholdUsed = -1;
		return img;
	}
	if (img.format() != QImage::Format_ARGB32 && img.format() != QImage::Format_RGB32) {
		img = img.convertToFormat(QImage::Format_ARGB32);
	}

	const int t = s.autoThreshold ? otsuThreshold255(img) : clamp255(s.threshold);
	if (outThresholdUsed) *outThresholdUsed = t;

	for (int y = 0; y < img.height(); ++y) {
		QRgb *row = reinterpret_cast<QRgb *>(img.scanLine(y));
		for (int x = 0; x < img.width(); ++x) {
			const QRgb px = row[x];
			const int a = qAlpha(px);
			if (a <= 0) {
				continue;
			}
			const int g = qGray(px);
			const bool on = invertForDecision ? (g >= t) : (g <= t);
			// Match rasterInvert semantics used by the export pipeline:
			// - invertForDecision==false: "on" pixels are darker (0)
			// - invertForDecision==true:  "on" pixels are lighter (255)
			// This ensures the downstream burn mapping (invert ? g : 255-g) remains consistent.
			const int out = on ? (invertForDecision ? 255 : 0) : (invertForDecision ? 0 : 255);
			row[x] = qRgba(out, out, out, a);
		}
	}
	return img;
}

QImage applyRasterPreprocess(QImage img, bool autoLevel, int contrastMinus100To100, int despeckleIters0To8) {
	RasterToneSettings tone;
	tone.enabled = false;
	return applyRasterPreprocess(std::move(img), autoLevel, contrastMinus100To100, despeckleIters0To8, tone);
}

QImage applyRasterPreprocess(QImage img, bool autoLevel, int contrastMinus100To100, int despeckleIters0To8, const RasterToneSettings &tone) {
	try {
		if (img.isNull() || img.width() <= 0 || img.height() <= 0) {
			return img;
		}
		if (img.format() != QImage::Format_ARGB32 && img.format() != QImage::Format_RGB32) {
			img = img.convertToFormat(QImage::Format_ARGB32);
			if (img.isNull()) return img;
		}
		auto clamp255 = [](int v) { return std::clamp(v, 0, 255); };

	if (autoLevel) {
		int minG = 255;
		int maxG = 0;
		for (int y = 0; y < img.height(); ++y) {
			const QRgb *row = reinterpret_cast<const QRgb *>(img.constScanLine(y));
			for (int x = 0; x < img.width(); ++x) {
				const QRgb px = row[x];
				if (isMostlyTransparent(px)) continue;
				const int g = qGray(px);
				minG = std::min(minG, g);
				maxG = std::max(maxG, g);
			}
		}
		if (maxG > minG) {
			const double invRange = 255.0 / double(maxG - minG);
			for (int y = 0; y < img.height(); ++y) {
				QRgb *row = reinterpret_cast<QRgb *>(img.scanLine(y));
				for (int x = 0; x < img.width(); ++x) {
					const QRgb px = row[x];
					const int a = qAlpha(px);
					if (a <= 8) continue;
					const int g = qGray(px);
					const int ng = clamp255(int(std::lround((double(g) - double(minG)) * invRange)));
					row[x] = qRgba(ng, ng, ng, a);
				}
			}
		}
	}

	const int c = std::clamp(contrastMinus100To100, -100, 100);
	if (c != 0) {
		const double cf = (259.0 * (double(c) + 255.0)) / (255.0 * (259.0 - double(c)));
		for (int y = 0; y < img.height(); ++y) {
			QRgb *row = reinterpret_cast<QRgb *>(img.scanLine(y));
			for (int x = 0; x < img.width(); ++x) {
				const QRgb px = row[x];
				const int a = qAlpha(px);
				if (a <= 8) continue;
				const int g = qGray(px);
				const int ng = clamp255(int(std::lround(cf * (double(g) - 128.0) + 128.0)));
				row[x] = qRgba(ng, ng, ng, a);
			}
		}
	}

	if (tone.enabled) {
		const int b = clamp255(tone.black);
		const int w = clamp255(tone.white);
		const int g100 = std::clamp(tone.gamma100, 10, 500);
		const double gamma = double(g100) / 100.0;
		if (w > b) {
			int lut[256];
			for (int i = 0; i < 256; ++i) {
				double t = (double(i) - double(b)) / double(w - b);
				t = std::clamp(t, 0.0, 1.0);
				// Gamma: use 1/gamma so gamma>1 brightens midtones.
				const double out = std::pow(t, 1.0 / std::max(1e-9, gamma));
				lut[i] = clamp255(int(std::lround(out * 255.0)));
			}
			for (int y = 0; y < img.height(); ++y) {
				QRgb *row = reinterpret_cast<QRgb *>(img.scanLine(y));
				for (int x = 0; x < img.width(); ++x) {
					const QRgb px = row[x];
					const int a = qAlpha(px);
					if (a <= 8) continue;
					const int gg = qGray(px);
					const int ng = lut[gg];
					row[x] = qRgba(ng, ng, ng, a);
				}
			}
		}
	}

	const int despeckleIters = std::clamp(despeckleIters0To8, 0, 8);
	if (despeckleIters > 0 && img.width() >= 3 && img.height() >= 3) {
		QImage tmp(img.size(), QImage::Format_ARGB32);
		for (int iter = 0; iter < despeckleIters; ++iter) {
			for (int y = 0; y < img.height(); ++y) {
				const QRgb *rowPrev = (y > 0) ? reinterpret_cast<const QRgb *>(img.constScanLine(y - 1)) : nullptr;
				const QRgb *rowCur  = reinterpret_cast<const QRgb *>(img.constScanLine(y));
				const QRgb *rowNext = (y < img.height() - 1) ? reinterpret_cast<const QRgb *>(img.constScanLine(y + 1)) : nullptr;
				QRgb *outRow = reinterpret_cast<QRgb *>(tmp.scanLine(y));
				for (int x = 0; x < img.width(); ++x) {
					const QRgb px0 = rowCur[x];
					const int a0 = qAlpha(px0);
					if (a0 <= 8 || x == 0 || y == 0 || x == img.width() - 1 || y == img.height() - 1) {
						outRow[x] = px0;
						continue;
					}
					const QRgb *rows[3] = { rowPrev, rowCur, rowNext };
					int vals[9];
					int k = 0;
					for (int dy = -1; dy <= 1; ++dy) {
						for (int dx = -1; dx <= 1; ++dx) {
							vals[k++] = qGray(rows[dy + 1][x + dx]);
						}
					}
					std::nth_element(vals, vals + 4, vals + 9);
					const int med = vals[4];
					outRow[x] = qRgba(med, med, med, a0);
				}
			}
			img = tmp;
		}
	}

	return img;
	} catch (...) {
		return img;
	}
}

QImage applyRasterPreprocess(QImage img, bool autoLevel, int brightnessMinus100To100, int contrastMinus100To100,
                             int sharpen0To100, int despeckleIters0To8, const RasterToneSettings &tone) {
	if (img.isNull() || img.width() <= 0 || img.height() <= 0) {
		return img;
	}
	if (img.format() != QImage::Format_ARGB32 && img.format() != QImage::Format_RGB32) {
		img = img.convertToFormat(QImage::Format_ARGB32);
	}
	auto clamp255 = [](int v) { return std::clamp(v, 0, 255); };

	// Brightness adjustment (before other processing)
	const int brightness = std::clamp(brightnessMinus100To100, -100, 100);
	if (brightness != 0) {
		const int delta = int(std::lround(brightness * 2.55)); // -255 to 255
		for (int y = 0; y < img.height(); ++y) {
			QRgb *row = reinterpret_cast<QRgb *>(img.scanLine(y));
			for (int x = 0; x < img.width(); ++x) {
				const QRgb px = row[x];
				const int a = qAlpha(px);
				if (a <= 8) continue;
				const int g = qGray(px);
				const int ng = clamp255(g + delta);
				row[x] = qRgba(ng, ng, ng, a);
			}
		}
	}

	// Sharpening (unsharp mask algorithm)
	const int sharpen = std::clamp(sharpen0To100, 0, 100);
	if (sharpen > 0 && img.width() >= 3 && img.height() >= 3) {
		const double amount = double(sharpen) / 50.0; // 0..2 range
		// Simple 3x3 blur kernel for unsharp mask
		QImage blurred(img.size(), QImage::Format_ARGB32);
		for (int y = 0; y < img.height(); ++y) {
			const QRgb *rowPrev = (y > 0) ? reinterpret_cast<const QRgb *>(img.constScanLine(y - 1)) : nullptr;
			const QRgb *rowCur  = reinterpret_cast<const QRgb *>(img.constScanLine(y));
			const QRgb *rowNext = (y < img.height() - 1) ? reinterpret_cast<const QRgb *>(img.constScanLine(y + 1)) : nullptr;
			QRgb *outRow = reinterpret_cast<QRgb *>(blurred.scanLine(y));
			for (int x = 0; x < img.width(); ++x) {
				const QRgb px0 = rowCur[x];
				if (qAlpha(px0) <= 8 || x == 0 || y == 0 || x == img.width() - 1 || y == img.height() - 1) {
					outRow[x] = px0;
					continue;
				}
				const QRgb *rows[3] = { rowPrev, rowCur, rowNext };
				int sum = 0;
				for (int dy = -1; dy <= 1; ++dy) {
					for (int dx = -1; dx <= 1; ++dx) {
						sum += qGray(rows[dy + 1][x + dx]);
					}
				}
				const int avg = sum / 9;
				outRow[x] = qRgba(avg, avg, avg, qAlpha(px0));
			}
		}
		// Apply unsharp mask: original + amount * (original - blurred)
		for (int y = 0; y < img.height(); ++y) {
			QRgb *row = reinterpret_cast<QRgb *>(img.scanLine(y));
			const QRgb *blurRow = reinterpret_cast<const QRgb *>(blurred.constScanLine(y));
			for (int x = 0; x < img.width(); ++x) {
				const QRgb px = row[x];
				const int a = qAlpha(px);
				if (a <= 8) continue;
				const int g = qGray(px);
				const int bg = qGray(blurRow[x]);
				const int diff = g - bg;
				const int ng = clamp255(g + int(std::lround(amount * double(diff))));
				row[x] = qRgba(ng, ng, ng, a);
			}
		}
	}

	// Delegate to existing function for autolevel/contrast/despeckle/tone
	return applyRasterPreprocess(std::move(img), autoLevel, contrastMinus100To100, despeckleIters0To8, tone);
}

QPainterPath traceBinaryMaskToPath(const QImage &binaryMaskIn, const QRectF &targetRect) {
	QPainterPath out;
	if (binaryMaskIn.isNull() || binaryMaskIn.width() <= 0 || binaryMaskIn.height() <= 0) {
		return out;
	}
	if (targetRect.width() <= 0.0 || targetRect.height() <= 0.0) {
		return out;
	}

	QImage img = binaryMaskIn;
	if (img.format() != QImage::Format_ARGB32 && img.format() != QImage::Format_RGB32) {
		img = img.convertToFormat(QImage::Format_ARGB32);
	}

	const int w = img.width();
	const int h = img.height();
	// Pre-build boolean mask for fast repeated access
	QVector<bool> onMask(w * h, false);
	for (int y = 0; y < h; ++y) {
		const QRgb *scanline = reinterpret_cast<const QRgb *>(img.constScanLine(y));
		for (int x = 0; x < w; ++x) {
			const QRgb px = scanline[x];
			if (!isMostlyTransparent(px) && qGray(px) <= 127)
				onMask[y * w + x] = true;
		}
	}
	auto isOn = [&](int x, int y) -> bool {
		if (x < 0 || x >= w || y < 0 || y >= h) return false;
		return onMask[y * w + x];
	};

	std::unordered_map<uint64_t, std::vector<uint64_t>> next;
	next.reserve(size_t(w) * size_t(h) / 4);
	auto addEdge = [&](int x0, int y0, int x1, int y1) {
		next[keyForPoint(x0, y0)].push_back(keyForPoint(x1, y1));
	};

	for (int y = 0; y < h; ++y) {
		for (int x = 0; x < w; ++x) {
			if (!isOn(x, y)) continue;
			// Top edge
			if (!isOn(x, y - 1)) addEdge(x, y, x + 1, y);
			// Right edge
			if (!isOn(x + 1, y)) addEdge(x + 1, y, x + 1, y + 1);
			// Bottom edge
			if (!isOn(x, y + 1)) addEdge(x + 1, y + 1, x, y + 1);
			// Left edge
			if (!isOn(x - 1, y)) addEdge(x, y + 1, x, y);
		}
	}

	const double sx = targetRect.width() / double(w);
	const double sy = targetRect.height() / double(h);
	auto toPoint = [&](const QPoint &p) -> QPointF {
		return QPointF(targetRect.left() + double(p.x()) * sx, targetRect.top() + double(p.y()) * sy);
	};

	auto popNext = [&](uint64_t from, uint64_t &to) -> bool {
		auto it = next.find(from);
		if (it == next.end() || it->second.empty()) {
			return false;
		}
		to = it->second.back();
		it->second.pop_back();
		if (it->second.empty()) {
			next.erase(it);
		}
		return true;
	};

	// Build closed loops from the directed edge set.
	while (!next.empty()) {
		const uint64_t start = next.begin()->first;
		uint64_t cur = start;
		uint64_t nxt = 0;
		if (!popNext(cur, nxt)) {
			next.erase(next.begin());
			continue;
		}

		std::vector<QPoint> pts;
		pts.reserve(256);
		pts.push_back(pointForKey(cur));
		cur = nxt;
		int guard = 0;
		while (cur != start && guard++ < (w + h) * 16) {
			pts.push_back(pointForKey(cur));
			uint64_t nn = 0;
			if (!popNext(cur, nn)) {
				break;
			}
			cur = nn;
		}
		if (cur == start) {
			// Close.
			pts.push_back(pointForKey(start));
		}
		if (pts.size() < 4) {
			continue;
		}

		// Simplify by removing collinear points.
		std::vector<QPoint> simp;
		simp.reserve(pts.size());
		for (size_t i = 0; i < pts.size(); ++i) {
			const QPoint p = pts[i];
			while (simp.size() >= 2) {
				const QPoint p0 = simp[simp.size() - 2];
				const QPoint p1 = simp[simp.size() - 1];
				const QPoint v0 = p1 - p0;
				const QPoint v1 = p - p1;
				// Collinear if cross == 0.
				const int cross = v0.x() * v1.y() - v0.y() * v1.x();
				if (cross == 0) {
					simp.pop_back();
				} else {
					break;
				}
			}
			simp.push_back(p);
		}
		if (simp.size() < 4) {
			continue;
		}

		out.moveTo(toPoint(simp[0]));
		for (size_t i = 1; i < simp.size(); ++i) {
			out.lineTo(toPoint(simp[i]));
		}
		out.closeSubpath();
	}

	return out;
}

QPainterPath traceAlphaOutlinePath(const QImage &imgIn, const QRectF &targetRect, int alphaThreshold) {
	QPainterPath out;
	if (imgIn.isNull() || imgIn.width() <= 0 || imgIn.height() <= 0) return out;
	if (targetRect.width() <= 0.0 || targetRect.height() <= 0.0) return out;

	QImage img = imgIn;
	if (img.format() != QImage::Format_ARGB32 && img.format() != QImage::Format_RGB32)
		img = img.convertToFormat(QImage::Format_ARGB32);

	const int w = img.width();
	const int h = img.height();
	// Pre-build alpha mask for fast repeated access
	QVector<bool> alphaMask(w * h, false);
	for (int y = 0; y < h; ++y) {
		const QRgb *scanline = reinterpret_cast<const QRgb *>(img.constScanLine(y));
		for (int x = 0; x < w; ++x) {
			if (qAlpha(scanline[x]) > alphaThreshold)
				alphaMask[y * w + x] = true;
		}
	}
	auto isOn = [&](int x, int y) -> bool {
		if (x < 0 || x >= w || y < 0 || y >= h) return false;
		return alphaMask[y * w + x];
	};

	std::unordered_map<uint64_t, std::vector<uint64_t>> next;
	next.reserve(size_t(w) * size_t(h) / 4);
	auto addEdge = [&](int x0, int y0, int x1, int y1) {
		next[keyForPoint(x0, y0)].push_back(keyForPoint(x1, y1));
	};

	for (int y = 0; y < h; ++y) {
		for (int x = 0; x < w; ++x) {
			if (!isOn(x, y)) continue;
			if (!isOn(x, y - 1)) addEdge(x, y, x + 1, y);
			if (!isOn(x + 1, y)) addEdge(x + 1, y, x + 1, y + 1);
			if (!isOn(x, y + 1)) addEdge(x + 1, y + 1, x, y + 1);
			if (!isOn(x - 1, y)) addEdge(x, y + 1, x, y);
		}
	}

	const double sx = targetRect.width() / double(w);
	const double sy = targetRect.height() / double(h);
	auto toPoint = [&](const QPoint &p) -> QPointF {
		return QPointF(targetRect.left() + double(p.x()) * sx, targetRect.top() + double(p.y()) * sy);
	};

	auto popNext = [&](uint64_t from, uint64_t &to) -> bool {
		auto it = next.find(from);
		if (it == next.end() || it->second.empty()) return false;
		to = it->second.back();
		it->second.pop_back();
		if (it->second.empty()) next.erase(it);
		return true;
	};

	while (!next.empty()) {
		const uint64_t start = next.begin()->first;
		uint64_t cur = start;
		uint64_t nxt = 0;
		if (!popNext(cur, nxt)) {
			next.erase(next.begin());
			continue;
		}

		std::vector<QPoint> pts;
		pts.reserve(256);
		pts.push_back(pointForKey(cur));
		cur = nxt;
		int guard = 0;
		while (cur != start && guard++ < (w + h) * 16) {
			pts.push_back(pointForKey(cur));
			uint64_t nn = 0;
			if (!popNext(cur, nn)) break;
			cur = nn;
		}
		if (cur == start) pts.push_back(pointForKey(start));
		if (pts.size() < 4) continue;

		// Simplify collinear points
		std::vector<QPoint> simp;
		simp.reserve(pts.size());
		for (size_t i = 0; i < pts.size(); ++i) {
			const QPoint p = pts[i];
			while (simp.size() >= 2) {
				const QPoint p0 = simp[simp.size() - 2];
				const QPoint p1 = simp[simp.size() - 1];
				const QPoint v0 = p1 - p0;
				const QPoint v1 = p - p1;
				if (v0.x() * v1.y() - v0.y() * v1.x() == 0)
					simp.pop_back();
				else
					break;
			}
			simp.push_back(p);
		}
		if (simp.size() < 4) continue;

		out.moveTo(toPoint(simp[0]));
		for (size_t i = 1; i < simp.size(); ++i)
			out.lineTo(toPoint(simp[i]));
		out.closeSubpath();
	}

	return out;
}

QImage applyClipPathMask(QImage img, const QPainterPath &clipPath, const QRectF &targetRect) {
	if (img.isNull() || img.width() <= 0 || img.height() <= 0) {
		return img;
	}
	if (!targetRect.isValid() || targetRect.width() <= 0.0 || targetRect.height() <= 0.0) {
		return img;
	}
	if (clipPath.isEmpty()) {
		return img;
	}
	if (img.format() != QImage::Format_ARGB32 && img.format() != QImage::Format_RGB32) {
		img = img.convertToFormat(QImage::Format_ARGB32);
	}

	QImage mask(img.size(), QImage::Format_ARGB32);
	mask.fill(Qt::transparent);
	{
		QPainter p(&mask);
		p.setRenderHint(QPainter::Antialiasing, true);
		QTransform m;
		m.translate(-targetRect.left(), -targetRect.top());
		m.scale(double(img.width()) / targetRect.width(), double(img.height()) / targetRect.height());
		p.setTransform(m);
		p.setPen(Qt::NoPen);
		p.setBrush(QColor(255, 255, 255, 255));
		p.drawPath(clipPath);
	}

	for (int y = 0; y < img.height(); ++y) {
		QRgb *row = reinterpret_cast<QRgb *>(img.scanLine(y));
		const QRgb *mrow = reinterpret_cast<const QRgb *>(mask.constScanLine(y));
		for (int x = 0; x < img.width(); ++x) {
			const QRgb px = row[x];
			const int a = qAlpha(px);
			if (a <= 0) {
				continue;
			}
			const int ma = qAlpha(mrow[x]);
			if (ma >= 255) {
				continue;
			}
			const int na = (a * ma + 127) / 255;
			row[x] = qRgba(qRed(px), qGreen(px), qBlue(px), na);
		}
	}
	return img;
}

} // namespace laserapp
