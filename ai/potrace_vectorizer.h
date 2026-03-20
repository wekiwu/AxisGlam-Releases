// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include <QImage>
#include <QPainterPath>
#include <QPointF>
#include <vector>

namespace laserapp::ai {

/// Parameters for bitmap-to-vector conversion.
struct PotraceOptions {
	int simplifyLevel = 2;       ///< 0=none, 1=light, 2=medium, 3=heavy
	bool detectCorners = true;   ///< Preserve sharp corners during simplification
	double smoothness = 0.5;     ///< Bezier curve smoothness (0.0-1.0)
	bool closedPaths = true;     ///< Close open path endpoints
	int threshold = 128;         ///< Binarization threshold (0-255)
	bool invert = false;         ///< Invert foreground/background
	double cornerAngle = 55.0;   ///< Sharp corner detection angle in degrees (30-120)
	int minArea = 4;             ///< Minimum contour area in pixels (speckle filter)
	bool thinEdges = false;      ///< Morphological thinning for edge images
};

/// Result from vectorization including statistics.
struct VectorizeResult {
	QPainterPath combinedPath;                        ///< All contours in one path
	std::vector<QPainterPath> contours;               ///< Individual contour paths
	int contourCount = 0;                             ///< Number of contours
	int totalNodes = 0;                               ///< Total nodes after simplification
	int rawPointCount = 0;                            ///< Points before simplification
	bool usedFallback = false;                        ///< True if CPU fallback was used
};

/// Converts binary images / masks to clean vector paths.
///
/// Pipeline:
///   1. optional morphological thinning (for edge images)
///   2. grayscale-aware marching squares with sub-pixel interpolation
///   3. contour linking via adjacency graph
///   4. speckle removal (min area filter)
///   5. Douglas-Peucker simplification with corner preservation
///   6. cubic Bezier curve fitting with Catmull-Rom tangents
class PotraceVectorizer {
public:
	/// Vectorize a grayscale QImage. Returns combined path.
	static QPainterPath vectorize(const QImage &image, const PotraceOptions &opts);

	/// Vectorize with full result (individual contours + stats).
	static VectorizeResult vectorizeFull(const QImage &image, const PotraceOptions &opts);

	/// Vectorize a pre-extracted binary mask (row-major, maskW x maskH).
	/// Output coordinates are scaled to [0, outputW] x [0, outputH].
	static QPainterPath vectorizeMask(const std::vector<bool> &mask, int maskW, int maskH,
	                                  int outputW, int outputH, const PotraceOptions &opts);

	/// Vectorize mask with full result.
	static VectorizeResult vectorizeMaskFull(const std::vector<bool> &mask, int maskW, int maskH,
	                                         int outputW, int outputH, const PotraceOptions &opts);

	/// Apply morphological thinning to a grayscale edge image (Zhang-Suen).
	static QImage thinEdges(const QImage &edges, int threshold);

private:
	struct Contour {
		std::vector<QPointF> points;
		double area = 0.0; ///< Signed area (positive = CCW, negative = CW)
	};

	/// Sub-pixel marching squares using grayscale values for interpolation.
	static std::vector<Contour> extractContoursSubpixel(
		const std::vector<uchar> &gray, int w, int h, int threshold, bool invert);

	/// Binary marching squares (for pre-binarized masks).
	static std::vector<Contour> extractContoursBinary(
		const std::vector<bool> &mask, int w, int h);

	static double contourArea(const std::vector<QPointF> &pts);

	static std::vector<QPointF> simplifyContour(const std::vector<QPointF> &pts, double epsilon,
	                                             bool detectCorners, double cornerAngle);
	static void appendCurves(QPainterPath &path, const std::vector<QPointF> &pts,
	                          double smoothness, bool closed);
	static bool isSharpCorner(const QPointF &prev, const QPointF &cur, const QPointF &next,
	                           double thresholdDeg);
	static void dpRecurse(const std::vector<QPointF> &pts, int start, int end,
	                       double epsilon, std::vector<bool> &keep);

	static VectorizeResult buildResult(std::vector<Contour> &contours,
	                                    const PotraceOptions &opts, int rawPts);
};

} // namespace laserapp::ai
