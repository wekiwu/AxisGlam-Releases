// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include <QtCore/QByteArray>
#include <QtCore/QPointF>
#include <QtCore/QRectF>
#include <QtCore/QString>
#include <QtCore/QVector>
#include <QtCore/Qt>
#include <QtGui/QColor>
#include <QtGui/QPainterPath>
#include <QtGui/QTransform>

#include <optional>

namespace laserapp {

enum class LayerOperationType {
	Cut,
	Engrave,
	Tool,   // CNC/spindle tooling - non-laser operations
	Label,  // Reference/documentation only - not processed
};

enum class EngraveMode {
	Fill,
	Line,
};

struct SvgStyle {
	QColor stroke = Qt::black;
	double strokeWidth = 1.0;
	Qt::PenStyle strokeStyle = Qt::SolidLine;
	QColor fill = Qt::transparent;
	bool fillNone = true;
	Qt::FillRule fillRule = Qt::WindingFill; // SVG default is nonzero (winding)
};

enum class SvgShapeType {
	Rect,
	Circle,
	Ellipse,
	Line,
	Polyline,
	Polygon,
	Path,
	Text,
	Image,
};

enum class TextAlign {
	Left = 0,
	Center = 1,
	Right = 2,
};

struct SvgLayer {
	QString name;
	QColor color = Qt::black;
	LayerOperationType opType = LayerOperationType::Cut;
	EngraveMode engraveMode = EngraveMode::Fill;
	// Hatch spacing (mm in machine space). 0 => use machine beam width.
	double engraveFillIntervalMm = 0.0;
	// Optional lead-in/lead-out (mm) for cut/line paths.
	double leadInMm = 0.0;
	double leadOutMm = 0.0;
	// Optional perforation (dash) settings (mm). 0 disables.
	double dashOnMm = 0.0;
	double dashOffMm = 0.0;
	// Optional per-pass offset (mm) for multi-pass cutting.
	double passOffsetMm = 0.0;
	// Optional per-layer Z offset (mm).
	double zOffsetMm = 0.0;
	// Optional min/max power clamp (S units). -1 disables.
	int minPowerS = -1;
	int maxPowerS = -1;
	// Optional gradient fill for engrave fill (S units).
	bool gradientFillEnabled = false;
	int gradientStartPowerS = 0;
	int gradientEndPowerS = 1000;
	// Optional corner ramp settings.
	double cornerRampMm = 0.0;
	int cornerPowerS = -1; // -1 = use layer power
	double cornerFeedScale = 1.0; // 0..1
	double feedRateMmPerMin = 6000.0; // 100 mm/s — safe default for beginners
	int powerS = 200;                 // 20% — safe default; encourages material-preset use
	int passes = 1;
	bool visible = true;
	bool locked = false;

	// Wobble effect (modulates cut path for wider kerf / texture).
	bool wobbleEnabled = false;
	int wobblePattern = 0;     // int(laserapp::WobblePattern)
	double wobbleRadius = 0.5; // mm
	double wobbleSpeed = 1.0;  // relative speed multiplier

	// Fill strategy override (engrave fill layers only).
	// -1 = default (scanline); 0=Scanline, 1=CrossHatch, 2=Eulerian, 3=Spiral
	int fillStrategy = -1;
	double fillCrossAngle2 = 90.0; // second angle for cross-hatch (degrees)

	// Penbox name (references PenboxLibrary). Empty = no penbox.
	QString penboxName;

	// Machine assignment (references ProfilesManager machine name). Empty = active machine.
	QString machineAssignment;
};

struct SvgShape {
	SvgShapeType type = SvgShapeType::Path;
	QString id;
	SvgStyle style;
	QPointF translate{0, 0};
	QTransform transform; // affine transform applied before translate (usually identity)
	double rotationDeg = 0.0; // cumulative rotation angle in degrees (preserved across bake)
	int layerIndex = 0;
	int groupId = 0; // 0 => ungrouped; otherwise all shapes with same id form a group
	bool outputEnabled = true; // if false, excluded from G-code/export output

	// Optional crop for images (only meaningful for SvgShapeType::Image).
	// cropRect01 is normalized to the source image dimensions (0..1) with (0,0) at top-left.
	// When cropEnabled is false, the full image is used.
	bool cropEnabled = false;
	int cropPreset = 0; // 0=none; 1=square; 2=4:3; 3=3:2; 4=16:9; 99=custom
	QRectF cropRect01 = QRectF(0.0, 0.0, 1.0, 1.0);

	// Per-image raster engraving overrides (only meaningful for SvgShapeType::Image).
	bool rasterOverridesEnabled = false;
	int rasterModeOverride = -1; // int(laserapp::RasterMode), -1 = None (use layer/default)
	int rasterDpiOverride = 254;
	int rasterPowerLevelsOverride = 16;
	bool rasterInvertOverride = false;
	// Optional binary thresholding (applies before raster mode conversion).
	bool rasterThresholdEnabled = false;
	bool rasterThresholdAuto = true;
	int rasterThresholdValue = 128; // 0..255
	// Optional manual tone/levels adjustment (applies before threshold / raster mode conversion).
	bool rasterToneEnabled = false;
	int rasterToneBlack = 0;      // 0..255
	int rasterToneWhite = 255;    // 0..255
	int rasterToneGamma100 = 100; // gamma = gamma100/100
	bool rasterAutoLevelOverride = true;
	int rasterContrastOverride = 0; // -100..100
	int rasterBrightnessOverride = 0; // -100..100
	int rasterSharpenOverride = 0; // 0..100
	int rasterDespeckleOverride = 0; // 0..8
	int rasterMinPowerSOverride = 0;
	bool rasterBidirectionalOverride = true;
	// Height-map (3D relief) overrides (only meaningful when rasterModeOverride == HeightMapRelief).
	int rasterHeightMapStepsOverride = 8; // 2..64
	double rasterHeightMapDepthMmOverride = 1.0;
	bool rasterHeightMapUseZOverride = false;
	double rasterHeightMapZSafeMmOverride = 5.0;
	// Scan strategy override (-1 = use global, 0..2 = RasterScanStrategy enum values).
	int rasterScanStrategyOverride = -1;
	double rasterSkipBlankGapMmOverride = 5.0;

	// Optional clip-path applied when rendering (display-only; may be dropped on re-export).
	bool hasClipPath = false;
	QPainterPath clipPath;

	// Optional hue-band separation for images.
	// When enabled, pixels are filtered by HSV hue in [hueStartDeg..hueEndDeg] (wrapping allowed).
	// hueOverlapDeg provides a soft edge (overlap) region in degrees.
	// hueNeutralAlpha (0..255) controls how much to include pixels with undefined hue (low saturation).
	bool hueBandEnabled = false;
	int hueStartDeg = 0;      // 0..359
	int hueEndDeg = 0;        // 0..359 (wraps; start==end means full circle is NOT implied)
	int hueOverlapDeg = 0;    // 0..180
	int hueNeutralAlpha = 0;  // 0..255

	// Geometry payload; only relevant fields are used per type.
	QRectF rect;              // rect: x/y/w/h. ellipse: rx/ry stored in width/height. circle: r stored in width.
	QPointF p1;               // circle/ellipse center OR line p1
	QPointF p2;               // line p2
	QVector<QPointF> points;  // polyline/polygon
	QPainterPath path;        // path
	QString text;             // text content (for SvgShapeType::Text)
	// Optional variable text template (for SvgShapeType::Text).
	// When enabled, text shown/exported can be derived from varTextTemplate with placeholders.
	bool varTextEnabled = false;
	QString varTextTemplate;
	bool varTextSerialEnabled = false;
	int varTextSerialStart = 1;
	int varTextSerialStep = 1;
	int varTextSerialDigits = 1;
	double fontSize = 24.0;   // SVG font-size in document units (px/mm depending on SVG)
	QString fontFamily;       // optional font-family
	bool fontBold = false;
	bool fontItalic = false;
	TextAlign textAlign = TextAlign::Left;
	double letterSpacing = 0.0; // SVG letter-spacing (document units)
	double lineHeight = 0.0;    // SVG line-height (0 = auto from font metrics)
	bool textVertical = false;
	bool textWeldEnabled = false;
	double textArcRadius = 0.0; // if non-zero, draw text along a circular arc; radius in local document units
	bool hasTextArcCenter = false;
	QPointF textArcCenter{0, 0}; // only meaningful when hasTextArcCenter == true
	QString href;             // image href (SVG2 'href' or legacy xlink:href)
};

struct SvgDocument {
	QString width;
	QString height;
	QString viewBox;
	QVector<SvgLayer> layers;
	QVector<SvgShape> shapes;
};

struct ParseResult {
	std::optional<SvgDocument> doc;
	QString reason;
	// Debug overlays produced by the parser (e.g., shapes we suppressed as probable
	// background blocks). Clients can use these to render diagnostics.
	QVector<QRectF> suppressedRects;
	QVector<QString> suppressedMessages;
};

// Allow callers to disable heuristics for testing/round-tripping. Default is true.
enum class StructuredSvgMode {
	// Default: if the SVG uses features we don't render correctly in structured mode (mask/filter),
	// return no doc and let the caller fall back to preview-only rendering.
	StrictPreviewOnly,
	// Best-effort: attempt to import editable geometry even if advanced rendering features exist.
	// Some visual effects (masks/filters/clip-path) may be ignored.
	BestEffortEditable,
};

ParseResult tryParseStructuredSvg(const QByteArray &svgUtf8, StructuredSvgMode mode = StructuredSvgMode::StrictPreviewOnly, bool allowHeuristics = true);
QString documentToSvg(const SvgDocument &doc);

/// Return a copy of \a svgUtf8 with every top-level element that does NOT
/// contain an \c &lt;image&gt; tag removed.  \c &lt;defs&gt; / \c &lt;metadata&gt; are
/// always kept.  Used to rasterise only the image portion of complex SVGs
/// (masks/filters) while text/path elements stay as editable vector shapes.
QByteArray buildImageOnlySvg(const QByteArray &svgUtf8);

} // namespace laserapp
