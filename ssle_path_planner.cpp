// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "ssle_path_planner.h"

#include <QtMath>
#include <algorithm>
#include <random>
#include <numeric>
#include <unordered_map>

namespace laserapp {

// ─── Hilbert curve 2D ──────────────────────────────────────────────────────
// Maps (x,y) grid coordinates to a Hilbert curve index for spatial locality.

static int xyToHilbert(int n, int x, int y)
{
    int rx, ry, s, d = 0;
    for (s = n / 2; s > 0; s /= 2) {
        rx = (x & s) > 0 ? 1 : 0;
        ry = (y & s) > 0 ? 1 : 0;
        d += s * s * ((3 * rx) ^ ry);
        // Rotate
        if (ry == 0) {
            if (rx == 1) {
                x = s - 1 - x;
                y = s - 1 - y;
            }
            std::swap(x, y);
        }
    }
    return d;
}

// ─── Z-slice grouping ──────────────────────────────────────────────────────

struct ZSlice {
    double zMin;
    double zMax;
    double zCenter;
    int    sliceIndex;
    QVector<int> pointIndices;  // indices into original cloud
};

static QVector<ZSlice> groupIntoSlices(const SslePointCloud &cloud,
                                       const SslePathSettings &settings)
{
    if (cloud.isEmpty()) return {};

    const double zMin = cloud.boundingBox[2];
    const double zMax = cloud.boundingBox[5];
    const double thickness = qMax(settings.zSliceThicknessMm, 0.01);
    const int numSlices = qMax(1, static_cast<int>(qCeil((zMax - zMin) / thickness)));

    QVector<ZSlice> slices(numSlices);
    for (int i = 0; i < numSlices; ++i) {
        slices[i].zMin = zMin + i * thickness;
        slices[i].zMax = zMin + (i + 1) * thickness;
        slices[i].zCenter = (slices[i].zMin + slices[i].zMax) * 0.5;
        slices[i].sliceIndex = i;
    }

    // Assign points to slices
    for (int pi = 0; pi < cloud.points.size(); ++pi) {
        const double z = cloud.points[pi].z();
        int si = qBound(0, static_cast<int>((z - zMin) / thickness), numSlices - 1);
        slices[si].pointIndices.append(pi);
    }

    // Order slices: bottom-to-top (deepest first) for SSLE
    if (settings.bottomToTop) {
        // Already in ascending Z order (deepest = highest Z in glass = bottom of glass)
        // Actually for SSLE: deepest INTO glass means lowest Z (focus deepest first)
        // so we want ascending Z order: process deep points first so upper points
        // don't scatter the beam.
        // This is already the default ascending order.
    } else {
        std::reverse(slices.begin(), slices.end());
    }

    return slices;
}

// ─── Per-slice ordering strategies ──────────────────────────────────────────

/// Simple sequential (no optimization within slice).
static void orderBottomUp(const SslePointCloud &cloud,
                          QVector<int> &indices)
{
    // No reordering — keep as-is within the slice
    Q_UNUSED(cloud);
    Q_UNUSED(indices);
}

/// Hilbert curve ordering within a 2D slice.
static void orderHilbert(const SslePointCloud &cloud,
                         QVector<int> &indices,
                         int hilbertOrder)
{
    if (indices.size() <= 1) return;

    const int N = 1 << hilbertOrder; // Grid resolution

    // Find XY bounds of this slice
    double minX = 1e18, maxX = -1e18, minY = 1e18, maxY = -1e18;
    for (int idx : indices) {
        const auto &p = cloud.points[idx];
        minX = qMin(minX, static_cast<double>(p.x()));
        maxX = qMax(maxX, static_cast<double>(p.x()));
        minY = qMin(minY, static_cast<double>(p.y()));
        maxY = qMax(maxY, static_cast<double>(p.y()));
    }

    const double rangeX = qMax(maxX - minX, 0.001);
    const double rangeY = qMax(maxY - minY, 0.001);

    // Compute Hilbert index for each point
    QVector<std::pair<int, int>> hilbertPairs(indices.size());
    for (int i = 0; i < indices.size(); ++i) {
        const auto &p = cloud.points[indices[i]];
        int gx = qBound(0, static_cast<int>((p.x() - minX) / rangeX * (N - 1)), N - 1);
        int gy = qBound(0, static_cast<int>((p.y() - minY) / rangeY * (N - 1)), N - 1);
        hilbertPairs[i] = { xyToHilbert(N, gx, gy), indices[i] };
    }

    // Sort by Hilbert index
    std::sort(hilbertPairs.begin(), hilbertPairs.end(),
              [](const std::pair<int,int> &a, const std::pair<int,int> &b) {
                  return a.first < b.first;
              });

    // Write back sorted indices
    for (int i = 0; i < indices.size(); ++i) {
        indices[i] = hilbertPairs[i].second;
    }
}

/// Randomized ordering ensuring minimum neighbor distance.
static void orderRandomizedLocal(const SslePointCloud &cloud,
                                 QVector<int> &indices,
                                 double minDistMm)
{
    if (indices.size() <= 1) return;

    const double minDistSq = minDistMm * minDistMm;
    std::mt19937 rng(42);

    QVector<int> ordered;
    ordered.reserve(indices.size());

    QVector<bool> used(indices.size(), false);

    // Start from a random point
    std::uniform_int_distribution<int> startDist(0, indices.size() - 1);
    int current = startDist(rng);
    used[current] = true;
    ordered.append(indices[current]);

    // Greedy: pick the next unused point that is at least minDist away
    // If none available, pick the farthest unused point
    for (int iter = 1; iter < indices.size(); ++iter) {
        const auto &curPt = cloud.points[ordered.last()];
        int bestIdx = -1;
        double bestDist = -1;

        // Collect candidates that are far enough
        QVector<int> candidates;
        for (int i = 0; i < indices.size(); ++i) {
            if (used[i]) continue;
            const auto &p = cloud.points[indices[i]];
            const double dx = p.x() - curPt.x();
            const double dy = p.y() - curPt.y();
            const double distSq = dx * dx + dy * dy;

            if (distSq >= minDistSq) {
                candidates.append(i);
            }
            if (distSq > bestDist) {
                bestDist = distSq;
                bestIdx = i;
            }
        }

        int chosen;
        if (!candidates.isEmpty()) {
            // Pick a random candidate among those far enough
            std::uniform_int_distribution<int> candDist(0, candidates.size() - 1);
            chosen = candidates[candDist(rng)];
        } else {
            // No point is far enough — pick the farthest one
            chosen = bestIdx;
        }

        used[chosen] = true;
        ordered.append(indices[chosen]);
    }

    indices = ordered;
}

// ─── Thermal budget tracker ────────────────────────────────────────────────

struct ThermalRegion {
    double accumulatedEnergy = 0;   // Joules
    double lastPulseTimeS    = 0;   // When this region was last pulsed
};

/// Hash for 3D grid cell coordinates
struct CellHash {
    size_t operator()(const std::tuple<int,int,int> &t) const {
        auto h1 = std::hash<int>{}(std::get<0>(t));
        auto h2 = std::hash<int>{}(std::get<1>(t));
        auto h3 = std::hash<int>{}(std::get<2>(t));
        return h1 ^ (h2 << 11) ^ (h3 << 22);
    }
};

using ThermalGrid = std::unordered_map<std::tuple<int,int,int>, ThermalRegion, CellHash>;

static std::tuple<int,int,int> pointToCell(const QVector3D &p, double cellSize)
{
    return {
        static_cast<int>(std::floor(p.x() / cellSize)),
        static_cast<int>(std::floor(p.y() / cellSize)),
        static_cast<int>(std::floor(p.z() / cellSize))
    };
}

/// Apply thermal decay (exponential cooling model).
static void decayEnergy(ThermalRegion &region, double currentTimeS,
                        double diffusivity, double cellSize)
{
    const double dt = currentTimeS - region.lastPulseTimeS;
    if (dt <= 0) return;

    // Simplified: exponential decay with time constant based on diffusivity
    // τ = cellSize² / (π² × α)  where α is thermal diffusivity
    const double tau = (cellSize * cellSize) / (M_PI * M_PI * diffusivity);
    region.accumulatedEnergy *= std::exp(-dt / tau);
}

// ─── Main path planning function ───────────────────────────────────────────

SslePathResult planSslePath(const SslePointCloud &cloud,
                            const SslePathSettings &settings)
{
    SslePathResult result;

    if (cloud.isEmpty()) {
        result.error = QStringLiteral("Empty point cloud.");
        return result;
    }

    // 1. Group into Z-slices
    QVector<ZSlice> slices = groupIntoSlices(cloud, settings);
    result.totalSlices = slices.size();

    // 2. Order points within each slice
    for (auto &slice : slices) {
        if (slice.pointIndices.isEmpty()) continue;

        switch (settings.strategy) {
        case SslePathStrategy::BottomUp:
            orderBottomUp(cloud, slice.pointIndices);
            break;
        case SslePathStrategy::HilbertBottomUp:
            orderHilbert(cloud, slice.pointIndices, settings.hilbertOrder);
            break;
        case SslePathStrategy::RandomizedLocal:
            orderRandomizedLocal(cloud, slice.pointIndices, settings.minNeighborDistMm);
            break;
        case SslePathStrategy::ThermalBudget:
            // Use Hilbert as base ordering, then thermal budget adds pauses
            orderHilbert(cloud, slice.pointIndices, settings.hilbertOrder);
            break;
        }
    }

    // 3. Build the ordered path
    result.points.reserve(cloud.pointCount());

    ThermalGrid thermalGrid;
    double currentTimeS = 0;
    const double cellSize = settings.regionSizeMm;
    const double pulseEnergy = settings.pulseEnergyMJ * 1e-3; // mJ -> J
    const bool useThermal = (settings.strategy == SslePathStrategy::ThermalBudget);
    QVector3D lastPos;
    bool hasLastPos = false;

    for (const auto &slice : slices) {
        for (int idx : slice.pointIndices) {
            const QVector3D &pos = cloud.points[idx];

            SslePathPoint pp;
            pp.position = pos;
            pp.dwellUs = settings.pointDwellUs;
            pp.sliceIndex = slice.sliceIndex;

            // Travel distance
            if (hasLastPos) {
                result.totalTravelMm += (pos - lastPos).length();
            }
            lastPos = pos;
            hasLastPos = true;

            // Thermal budget tracking
            if (useThermal) {
                auto cell = pointToCell(pos, cellSize);
                auto &region = thermalGrid[cell];

                // Decay existing heat
                decayEnergy(region, currentTimeS, settings.thermalDiffusivityMm2s, cellSize);

                // Check if adding this pulse exceeds the budget
                if (region.accumulatedEnergy + pulseEnergy > settings.maxHeatPerRegionJ) {
                    // Insert a cool-down pause
                    pp.pauseAfterMs = settings.cooldownPauseMs;
                    result.pausesInserted++;

                    // Advance time by the pause
                    currentTimeS += settings.cooldownPauseMs * 1e-3;

                    // Decay again after pause
                    decayEnergy(region, currentTimeS, settings.thermalDiffusivityMm2s, cellSize);
                }

                // Add pulse energy
                region.accumulatedEnergy += pulseEnergy;
                region.lastPulseTimeS = currentTimeS;
            }

            result.points.append(pp);

            // Advance time by point dwell + jump time estimate
            const double jumpTimeS = hasLastPos ? (pos - lastPos).length() / 5000.0 : 0; // ~5000 mm/s galvo speed
            currentTimeS += settings.pointDwellUs * 1e-6 + jumpTimeS;
        }
    }

    result.estimatedTimeS = currentTimeS;

    if (result.points.isEmpty()) {
        result.error = QStringLiteral("Path planning produced no points.");
    }

    return result;
}

// ─── Time estimation ────────────────────────────────────────────────────────

double estimateSsleTime(int pointCount, const SslePathSettings &settings)
{
    // Rough estimate: dwell + average jump + pause overhead
    const double dwellPerPoint = settings.pointDwellUs * 1e-6;          // seconds
    const double jumpPerPoint  = 0.0002;                                 // ~0.2ms avg jump
    const double pauseOverhead = settings.cooldownPauseMs * 1e-3 * 0.1; // assume 10% of points get pauses

    return pointCount * (dwellPerPoint + jumpPerPoint + pauseOverhead);
}

} // namespace laserapp
