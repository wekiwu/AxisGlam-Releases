// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include <QImage>
#include <QPainterPath>
#include <QRectF>
#include <QVector>
#include <QString>

namespace laserapp::ai {

// ─── Auto-Nest ──────────────────────────────────────────────────────────────

struct NestParams {
	QSizeF sheetSize{300.0, 200.0};  // Sheet dimensions in mm
	double spacingMm = 2.0;           // Minimum gap between parts in mm
	int rotationSteps = 4;            // 1=no rotation, 4=90° steps, 8=45° steps
	bool allowMirror = false;          // Allow horizontal mirroring
	int populationSize = 50;           // Genetic algorithm population
	int maxGenerations = 200;          // Maximum GA iterations
};

struct NestResult {
	struct Placement {
		int shapeIndex;        // Index into input shapes
		QPointF position;      // Top-left placement in mm
		double rotationDeg;    // Applied rotation
		bool mirrored;         // Whether horizontally flipped
	};
	QVector<Placement> placements;
	double sheetUtilization;   // 0.0–1.0 (area filled / sheet area)
	double wastePercent;       // 100 * (1 - utilization)
	int sheetsUsed;            // Number of sheets needed
};

// ─── Engrave-Ready Depth Map ────────────────────────────────────────────────

struct EngraveDepthParams {
	enum class WoodType { Light, Medium, Dark };
	WoodType woodType = WoodType::Medium;
	double gamma = 1.4;              // Gamma curve (1.0=linear, >1=lighter mids)
	double contrast = 1.2;           // Contrast boost (1.0=none)
	int reliefSteps = 0;             // Quantize to N levels (0=continuous)
	bool invertForEngrave = true;    // Invert so dark=deep (standard for laser)
	bool enhanceDetails = true;      // Unsharp-mask fine detail
};

struct EngraveDepthResult {
	QImage depthMap;          // 8-bit grayscale optimized for engraving
	QImage preview;           // Simulated wood engrave preview (brown palette)
	double minDepthMm;
	double maxDepthMm;
};

// ─── Auto-Layer Separation ──────────────────────────────────────────────────

struct AutoLayerParams {
	double edgeThreshold = 30.0;     // Canny lower threshold
	double fillAreaMinPx = 100.0;    // Minimum fill area to classify as Engrave
	bool detectScore = true;         // Detect thin detail lines (Score)
	double scoreWidthMaxPx = 3.0;    // Max line width to classify as Score
};

struct AutoLayerResult {
	QImage cutLayer;         // Binary mask of outlines (cut paths)
	QImage engraveLayer;     // Grayscale fill regions (engrave)
	QImage scoreLayer;       // Binary mask of thin detail lines
	QPainterPath cutPaths;   // Vectorized cut outlines
	QPainterPath scorePaths; // Vectorized score lines
	int cutRegions;
	int engraveRegions;
	int scoreRegions;
};

// ─── Portrait Engrave Optimizer ─────────────────────────────────────────────

struct PortraitEngraveParams {
	enum class DitherMode { FloydSteinberg, Jarvis, Stucki, Ordered4x4, None };
	DitherMode dither = DitherMode::FloydSteinberg;
	double brightness = 0.0;         // -1.0 to +1.0 adjustment
	double contrast = 1.3;           // 1.0=none, higher=more contrast
	double sharpness = 1.5;          // Unsharp mask amount
	int targetDpi = 254;             // Output resolution (common: 254, 318, 508)
	bool enhanceFaceRegion = true;   // Extra detail in face area
	bool removeBackground = true;    // Remove background before engraving
	double faceBoost = 1.5;          // Extra contrast on detected faces (1.0–3.0)
	int woodType = 0;                // 0=Light Birch, 1=Medium Maple, 2=Dark Walnut
};

struct PortraitEngraveResult {
	QImage engraveReady;     // Final dithered/processed image for laser
	QImage preview;          // Preview of expected burn result
	QRectF faceRegion;       // Detected face area
	bool faceDetected;
};

// ─── Intelligent Kerf Compensation ──────────────────────────────────────────

struct KerfParams {
	double kerfWidthMm = 0.2;       // Total kerf width (material removed by beam)
	bool autoDetect = false;         // Use material+settings to estimate kerf
	bool compensateInner = true;     // Shrink inner paths (holes)
	bool compensateOuter = true;     // Expand outer paths (perimeter)
	// For auto-detect: material info
	QString materialName;
	int powerPercent = 80;
	int speedMmPerMin = 3000;
};

struct KerfResult {
	QPainterPath compensatedPaths;   // Offset paths
	double appliedKerfMm;            // Kerf value used
	int pathsModified;
	double totalLengthBeforeMm;
	double totalLengthAfterMm;
};

// ─── Photo → Lithophane ────────────────────────────────────────────────────

struct LithophaneParams {
	double widthMm = 100.0;         // Output physical width
	double minThicknessMm = 0.8;    // Thinnest point (brightest)
	double maxThicknessMm = 3.0;    // Thickest point (darkest)
	int resolutionSteps = 256;      // Grayscale levels
	bool invertForBacklit = true;   // Thin=bright for backlit panels
	bool borderEnabled = true;      // Add solid border frame
	double borderWidthMm = 2.0;    // Frame width
	bool positiveImage = false;     // false=negative (standard lithophane)
};

struct LithophaneResult {
	QImage depthImage;       // Grayscale heightmap (0=min thickness, 255=max)
	QImage backlitPreview;   // Simulated backlit appearance
	double actualWidthMm;
	double actualHeightMm;
	int pixelCountX;
	int pixelCountY;
};

// ─── Algorithm Implementations ──────────────────────────────────────────────

EngraveDepthResult generateEngraveDepthMap(const QImage &input,
                                           const EngraveDepthParams &params);

AutoLayerResult separateLayers(const QImage &input,
                               const AutoLayerParams &params);

PortraitEngraveResult optimizePortraitEngrave(const QImage &input,
                                              const PortraitEngraveParams &params);

KerfResult compensateKerf(const QPainterPath &paths,
                          const KerfParams &params);

LithophaneResult generateLithophane(const QImage &input,
                                    const LithophaneParams &params);

} // namespace laserapp::ai
