// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include <QtCore/QRectF>
#include <QtGui/QImage>
#include <QtGui/QPainterPath>

namespace laserapp {

struct RasterToneSettings {
	bool enabled = false;
	int black = 0;      // 0..255
	int white = 255;    // 0..255 (must be > black to have an effect)
	int gamma100 = 100; // 10..500 (gamma = gamma100/100)
};

struct RasterThresholdSettings {
	bool enabled = false;
	bool autoThreshold = true;
	int threshold = 128; // 0..255
};

// Applies autolevel/contrast/despeckle preprocessing similar to the raster export pipeline.
// The image is converted to ARGB32 if needed.
QImage applyRasterPreprocess(QImage img, bool autoLevel, int contrastMinus100To100, int despeckleIters0To8);

// Same as applyRasterPreprocess, but optionally applies a tone/levels adjustment (black/white points + gamma).
QImage applyRasterPreprocess(QImage img, bool autoLevel, int contrastMinus100To100, int despeckleIters0To8, const RasterToneSettings &tone);

// Full preprocessing with brightness (-100..100) and sharpening (0..100) support.
QImage applyRasterPreprocess(QImage img, bool autoLevel, int brightnessMinus100To100, int contrastMinus100To100, 
                             int sharpen0To100, int despeckleIters0To8, const RasterToneSettings &tone);

// Computes an Otsu threshold on the image's luminance, ignoring mostly-transparent pixels.
// Returns a value in [0..255].
int otsuThreshold255(const QImage &img);

// Applies a binary threshold (0/255) to the image luminance while preserving alpha.
// The image is converted to ARGB32 if needed.
QImage applyBinaryThreshold(QImage img, const RasterThresholdSettings &s, bool invertForDecision, int *outThresholdUsed = nullptr);

// Traces a binary mask image into a vector outline path.
// The binary image is expected to be ARGB32; a pixel is considered "on" if:
//   - alpha > 8 and (invertForDecision ? gray >= 128 : gray <= 127)
// The resulting path is in the coordinate space of targetRect.
QPainterPath traceBinaryMaskToPath(const QImage &binaryMask, const QRectF &targetRect);

// Traces the alpha channel outline of an image into a vector path.
// A pixel is considered "on" if alpha > alphaThreshold, regardless of color/brightness.
// Useful for getting the silhouette of images with transparent backgrounds.
QPainterPath traceAlphaOutlinePath(const QImage &img, const QRectF &targetRect, int alphaThreshold = 8);

// Applies a vector clip path by rasterizing it to an alpha mask and multiplying the image alpha.
// clipPath and targetRect must be in the same coordinate space.
QImage applyClipPathMask(QImage img, const QPainterPath &clipPath, const QRectF &targetRect);

// Forward declaration for RasterMode (defined in gcode_export.h)
enum class RasterMode;

// Shape raster settings needed for mode application
struct RasterModeParams {
	int mode = 0;                    // RasterMode cast to int
	bool invert = false;
	int thresholdValue = 128;
	int heightMapSteps = 8;
	int powerLevels = 4;
};

// Applies a raster mode effect (dithering, halftone, edge detect, line art, etc.) to an image.
// This is a preview-oriented version that converts the image to grayscale with the mode effect applied.
// The image should already have preprocessing (brightness/contrast/sharpen) applied before calling this.
QImage applyRasterModeEffect(QImage img, const RasterModeParams &params);

// Result of image auto-splitting: per-component mask (cropped to bbox), bounding box in image coords,
// a thumbnail for UI preview, a traced vector path (if useful) and a suggested operation.
struct SplitComponent {
	QImage mask; // ARGB32 mask cropped to bbox, opaque foreground pixels (alpha 255) and transparent elsewhere
	QRect bbox;  // bounding rectangle in original image coordinates
	QImage thumb; // small thumbnail (RGBA) for preview
	QPainterPath path; // traced outline path in bbox-local coordinates
	enum class SuggestedOp { Cut, Engrave } suggested = SuggestedOp::Cut;
};

// Perform a conservative auto-splitting of an image into foreground components.
// - Detects dominant border/background color and produces a foreground mask
// - Extracts connected components, filters small ones and returns per-component masks
// - Computes a small thumbnail and traces a path for each component
// Parameters:
// - img: source image (will be converted to ARGB32)
// - minComponentArea: ignore components smaller than this (in pixels)
// - colorTolerance: RGB distance used to identify background pixels
QVector<SplitComponent> autoSplitImage(const QImage &img, int minComponentArea = 64, int colorTolerance = 24);

} // namespace laserapp
