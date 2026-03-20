// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "ai/ai_nesting.h"

#include <algorithm>
#include <cmath>
#include <random>
#include <numeric>

namespace laserapp::ai {

// ─── Helpers ────────────────────────────────────────────────────────────────

struct PartCandidate {
	int index;
	QRectF bbox;          // Bounding box at this rotation
	QPainterPath rotated; // Path rotated
	double rotationDeg;
	bool mirrored;
	double area;
};

static QPainterPath rotatePath(const QPainterPath &path, double degrees)
{
	if (std::abs(degrees) < 0.01)
		return path;
	const QRectF b = path.boundingRect();
	const QPointF center = b.center();
	QTransform t;
	t.translate(center.x(), center.y());
	t.rotate(degrees);
	t.translate(-center.x(), -center.y());
	QPainterPath result = t.map(path);
	// Shift so top-left is at origin
	const QRectF nb = result.boundingRect();
	result.translate(-nb.x(), -nb.y());
	return result;
}

static QPainterPath mirrorPath(const QPainterPath &path)
{
	const QRectF b = path.boundingRect();
	QTransform t;
	t.translate(b.center().x(), 0);
	t.scale(-1.0, 1.0);
	t.translate(-b.center().x(), 0);
	QPainterPath result = t.map(path);
	const QRectF nb = result.boundingRect();
	result.translate(-nb.x(), -nb.y());
	return result;
}

/// Generate all rotation variants for a part.
static QVector<PartCandidate> generateCandidates(
	const QPainterPath &path, int index,
	int rotationSteps, bool allowMirror)
{
	QVector<PartCandidate> candidates;
	const double step = 360.0 / rotationSteps;

	for (int r = 0; r < rotationSteps; ++r) {
		const double deg = r * step;
		QPainterPath rp = rotatePath(path, deg);
		QRectF bb = rp.boundingRect();
		double area = 0.0;
		// Approximate area via bounding box (fast) — fine for packing heuristic
		area = bb.width() * bb.height();
		candidates.push_back({index, bb, rp, deg, false, area});

		if (allowMirror) {
			QPainterPath mp = mirrorPath(rp);
			QRectF mb = mp.boundingRect();
			candidates.push_back({index, mb, mp, deg, true, mb.width() * mb.height()});
		}
	}
	return candidates;
}

// ─── Skyline Bottom-Left Fill ───────────────────────────────────────────────

/// Skyline: tracks the top contour of already-placed parts.
/// Each segment is (x, y, width) meaning the region [x, x+width) has height y.
struct SkylineSegment {
	double x, y, w;
};

/// Find the best position to place a rectangle of (rw, rh) onto the skyline,
/// minimizing waste. Returns the top-left corner; (-1,-1) if no fit.
static QPointF skylineFit(const QVector<SkylineSegment> &skyline,
                          double rw, double rh,
                          double sheetW, double sheetH)
{
	QPointF best(-1, -1);
	double bestY = sheetH + 1;

	for (int i = 0; i < skyline.size(); ++i) {
		double x = skyline[i].x;
		if (x + rw > sheetW + 0.01)
			continue;

		// Find the maximum Y across all skyline segments this rect would span
		double maxY = 0;
		double remaining = rw;
		bool fits = true;
		for (int j = i; j < skyline.size() && remaining > 0.01; ++j) {
			maxY = std::max(maxY, skyline[j].y);
			remaining -= skyline[j].w;
			if (j == i) {
				remaining += (x - skyline[j].x); // Partial first segment
			}
		}
		if (remaining > 0.01)
			fits = false;
		if (maxY + rh > sheetH + 0.01)
			fits = false;

		if (fits && maxY < bestY) {
			bestY = maxY;
			best = QPointF(x, maxY);
		}
	}
	return best;
}

/// Place a rectangle at (px, py) with size (rw, rh), updating the skyline.
static void skylinePlace(QVector<SkylineSegment> &skyline,
                         double px, double py, double rw, double rh)
{
	const double newY = py + rh;
	const double px2 = px + rw;

	// Build a new skyline incorporating this placement
	QVector<SkylineSegment> updated;
	bool inserted = false;

	for (int i = 0; i < skyline.size(); ++i) {
		const double sx = skyline[i].x;
		const double sx2 = sx + skyline[i].w;

		if (sx2 <= px + 0.001 || sx >= px2 - 0.001) {
			// Segment fully outside the new rect's X range
			updated.push_back(skyline[i]);
		} else {
			// This segment overlaps with the placed rect
			if (sx < px - 0.001) {
				// Left portion before the rect
				updated.push_back({sx, skyline[i].y, px - sx});
			}
			if (!inserted) {
				updated.push_back({px, newY, rw});
				inserted = true;
			}
			if (sx2 > px2 + 0.001) {
				// Right portion after the rect
				updated.push_back({px2, skyline[i].y, sx2 - px2});
			}
		}
	}

	// Merge adjacent segments with the same Y
	QVector<SkylineSegment> merged;
	for (const auto &s : updated) {
		if (!merged.isEmpty() && std::abs(merged.last().y - s.y) < 0.001
		    && std::abs((merged.last().x + merged.last().w) - s.x) < 0.01) {
			merged.last().w += s.w;
		} else {
			merged.push_back(s);
		}
	}
	skyline = merged;
}

// ─── Main Nesting Algorithm ─────────────────────────────────────────────────

NestResult nestParts(const QVector<QPainterPath> &parts,
                     const NestParams &params)
{
	NestResult result;
	result.sheetsUsed = 1;

	if (parts.isEmpty()) {
		result.sheetUtilization = 0.0;
		result.wastePercent = 100.0;
		return result;
	}

	const double sheetW = params.sheetSize.width();
	const double sheetH = params.sheetSize.height();
	const double spacing = params.spacingMm;

	// Generate all rotation candidates for each part
	QVector<QVector<PartCandidate>> allCandidates;
	allCandidates.reserve(parts.size());
	for (int i = 0; i < parts.size(); ++i) {
		allCandidates.push_back(
			generateCandidates(parts[i], i, params.rotationSteps, params.allowMirror));
	}

	// Sort parts by bounding-box area (largest first) — greedy heuristic
	QVector<int> order(parts.size());
	std::iota(order.begin(), order.end(), 0);
	std::sort(order.begin(), order.end(), [&](int a, int b) {
		const QRectF ba = parts[a].boundingRect();
		const QRectF bb = parts[b].boundingRect();
		return (ba.width() * ba.height()) > (bb.width() * bb.height());
	});

	// Initialize skyline
	QVector<SkylineSegment> skyline;
	skyline.push_back({0.0, 0.0, sheetW});

	double totalPartArea = 0.0;
	result.placements.resize(parts.size());

	for (int idx : order) {
		const auto &candidates = allCandidates[idx];
		QPointF bestPos(-1, -1);
		int bestCandidate = -1;
		double bestHeightReached = sheetH + 1;

		// Try each rotation variant and pick the one with lowest skyline fit
		for (int c = 0; c < candidates.size(); ++c) {
			const auto &cand = candidates[c];
			// Add spacing to effective size
			const double rw = cand.bbox.width() + spacing;
			const double rh = cand.bbox.height() + spacing;

			QPointF pos = skylineFit(skyline, rw, rh, sheetW, sheetH);
			if (pos.x() >= 0 && (pos.y() + rh) < bestHeightReached) {
				bestPos = pos;
				bestCandidate = c;
				bestHeightReached = pos.y() + rh;
			}
		}

		if (bestCandidate >= 0) {
			const auto &cand = candidates[bestCandidate];
			const double rw = cand.bbox.width() + spacing;
			const double rh = cand.bbox.height() + spacing;

			// Place on skyline (add half-spacing offset so the part is centered)
			skylinePlace(skyline, bestPos.x(), bestPos.y(), rw, rh);

			result.placements[idx] = {
				idx,
				QPointF(bestPos.x() + spacing / 2.0, bestPos.y() + spacing / 2.0),
				cand.rotationDeg,
				cand.mirrored
			};
			totalPartArea += cand.bbox.width() * cand.bbox.height();
		} else {
			// Doesn't fit on current sheet — place at origin as overflow indicator
			result.placements[idx] = {idx, QPointF(0, 0), 0.0, false};
			result.sheetsUsed = std::max(result.sheetsUsed, 2);
		}
	}

	const double sheetArea = sheetW * sheetH;
	result.sheetUtilization = (sheetArea > 0.0) ? (totalPartArea / sheetArea) : 0.0;
	result.wastePercent = 100.0 * (1.0 - result.sheetUtilization);
	return result;
}

} // namespace laserapp::ai
