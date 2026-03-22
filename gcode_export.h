// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include <QtCore/QString>

#include "svg_structured.h"
#include "gcode_dialect.h"

namespace laserapp {

class HeightMap; // forward declaration for height-map compensation

enum class MachineType {
	// GRBL-based machines
	GrblLaser,
	GrblSpindle,
	GrblBlade,

	// CO2 laser controllers
	RuidaDsp,
	Moshiboard,
	NewlyDraw,

	// Diode/fiber lasers
	K40,
	GalvoEzcad,
	GweikeFiber,

	// CNC-style
	Smoothie,
	Industrial,

	// CNC Mill types
	CncMill,             // Generic 3-axis CNC mill
	CncMillFourAxis,     // 4-axis CNC with rotary

	// 3D Printer types
	FdmPrinter,          // FDM / FFF (Marlin, Klipper)
	ResinPrinter,        // SLA / DLP (mSLA)

	// Robot types
	Robot6Axis,          // Industrial 6-axis arm
	RobotScara,          // SCARA configuration
	RobotDelta,          // Delta parallel robot

	// Hybrid / specialty
	LaserCnc,            // Combined laser + spindle
	KlipperPrinter,      // Klipper-specific (HTTP/WS)
};

enum class KerfMode {
	OnPath,
	Inside,
	Outside,
};

enum class RasterMode {
	GrayscalePower, // variable power based on pixel intensity
	JarvisDither,   // 1-bit dithering using Jarvis-Judice-Ninke
	FloydSteinbergDither, // 1-bit dithering using Floyd-Steinberg
	Bayer4x4Halftone,     // ordered dither (halftone) using a 4x4 Bayer matrix
	HeightMapRelief,      // 3D relief engraving from grayscale depth (multi-pass)
	AtkinsonDither,       // 1-bit dithering using Atkinson
	SierraDither,         // 1-bit dithering using Sierra
	StuckiDither,         // 1-bit dithering using Stucki
	BurkesDither,         // 1-bit dithering using Burkes
	Bayer8x8Halftone,     // ordered dither using an 8x8 Bayer matrix
	DotScreenHalftone,    // clustered-dot halftone (dot screen)
	AdaptiveThreshold,    // local adaptive threshold
	EdgeDetect,           // edge detection (binary)
	GrayscaleFixedPower,  // single-threshold grayscale (fixed power)
	InvertDither,         // Floyd-Steinberg dither with inverted decision
	NewsprintHalftone,    // circular dot pattern (newspaper style)
	CrossHatch,           // diagonal line hatching pattern
	Posterize,            // reduce to N discrete levels
	Sketch,               // pencil sketch / line drawing effect
	LineArt,              // pure black outlines on white (coloring book style)
	Cartoon,              // bold outlines with flat posterized fills
};

enum class PathOptimizeMode {
	Off = 0,
	Greedy = 1,
	GreedyTwoOpt = 2,
	MultiStartTwoOpt = 3,
	ExactTsp = 4, // Held-Karp exact (small N only)
	GreedyLookahead = 5, // nearest-neighbor with k-step look-ahead + local refinement
};

// Raster scan strategy: controls how the raster emitter traverses the image.
enum class RasterScanStrategy {
	Standard = 0,     // G1 S0 across blank gaps (current behavior)
	SkipBlanks = 1,   // G0 rapid over blank gaps > threshold within scanlines
	Islands = 2,      // Connected-component per-island scanning + gap skipping
};

// Job origin: which point of the job bounds is used as the reference.
// Like LightBurn's 9-point grid.
enum class JobOrigin {
	TopLeft = 0,
	Top = 1,
	TopRight = 2,
	Left = 3,
	Center = 4,
	Right = 5,
	BottomLeft = 6,
	Bottom = 7,
	BottomRight = 8,
};

// Start from: how the job origin relates to machine coordinates.
enum class StartFrom {
	AbsoluteCoords = 0,   // G90, job placed at absolute canvas position
	CurrentPosition = 1,  // G91, job origin aligns to current laser head position
	UserOrigin = 2,       // G90, job origin aligns to saved user origin point
};

struct GcodeSettings {
	MachineType machineType = MachineType::GrblLaser;
	GcodeDialect gcodeDialect = GcodeDialect::Grbl;

	// Workspace / machine details.
	double canvasWidthMm = 400.0;
	double canvasHeightMm = 400.0;
	double beamWidthMm = 0.10;
	// Kerf compensation (applied to cut layers only). 0 disables.
	double kerfWidthMm = 0.0;
	KerfMode kerfMode = KerfMode::OnPath;

	// Conversion from SVG user units to mm.
	double mmPerSvgUnit = 1.0;

	// GRBL-friendly laser/spindle settings.
	double feedRateMmPerMin = 800.0;
	double rapidRateMmPerMin = 3000.0;
	int powerS = 1000; // laser power (S) or spindle speed (S)
	bool useM4DynamicPower = false;

	// Coordinate handling.
	bool invertY = false; // SVG y goes down; set true if machine y goes up (CNC convention)
	bool useAbsolute = true; // G90 vs G91 (legacy, prefer startFrom)

	// Job origin and start position (LightBurn-style).
	JobOrigin jobOrigin = JobOrigin::TopLeft; // which point of job bounds is the reference
	StartFrom startFrom = StartFrom::CurrentPosition; // how job origin relates to machine coords
	double userOriginX = 0.0; // saved user origin X (mm)
	double userOriginY = 0.0; // saved user origin Y (mm)
	
	// Runtime offset (computed from jobOrigin/startFrom, applied to all coordinates)
	double coordOffsetX = 0.0;
	double coordOffsetY = 0.0;

	// Rotary axis support.
	bool rotaryEnabled = false;         // true if in rotary mode
	double rotaryObjectDiameterMm = 50.0; // diameter of the cylindrical object
	double rotaryRollerDiameterMm = 17.0; // diameter of the drive roller (roller mode)
	bool rotaryIsChuck = false;         // true = chuck, false = roller
	bool rotaryMirrorOutput = false;    // mirror Y-axis output
	int rotaryAxis = 1;                 // 0=A, 1=Y, 2=B

	// Geometry.
	int circleSegments = 72;
	double simplifyEpsilon = 0.0; // 0 disables; mm in machine space
	// G1 → G2/G3 arc optimization: merge collinear-arc polyline runs into native arc commands.
	bool enableArcOptimize = false;
	double arcOptimizeTolerance = 0.02; // max point-to-circle deviation (mm)

	// Export optimization.
	PathOptimizeMode pathOptimizeMode = PathOptimizeMode::GreedyTwoOpt;
	// Multi-start params (used when mode == MultiStartTwoOpt).
	int pathOptimizeMultiStarts = 8;
	// Exact TSP params (used when mode == ExactTsp).
	int pathOptimizeExactMaxShapes = 12;
	// Look-ahead depth for GreedyLookahead mode (1-3; 0 = use default 2).
	int pathOptimizeLookahead = 0;
	// If true, the optimizer may reverse open paths to reduce travel.
	bool optimizeAllowReverse = true;
	// If true, cuts inner holes before outer boundaries (prevents parts from moving).
	bool optimizeInnerBeforeOuter = true;
	// If true, completes all passes for a shape before moving to the next shape.
	bool passesPerShape = false;
	// If > 0, inserts brief laser-off resets to limit continuous firing time.
	// Applies to laser mode only; 0 disables.
	double maxContinuousLaserOnSec = 0.0;

	// Custom G-code macros (optional).
	QString startGcode;
	QString endGcode;

	// Raster image engraving (used by SvgShapeType::Image).
	// The image is interpreted in mm via its SVG rect; DPI is primarily used when importing raster files
	// and for user-friendly display.
	int rasterDpi = 254; // default: 0.10 mm/px
	int rasterPowerLevels = 16; // quantize S to reduce command count (2..256 typical)
	bool rasterInvert = false; // when true, white burns and black is off
	// Preprocess (applies before mode conversion).
	bool rasterThresholdEnabled = false; // when true, luminance is binarized (0/255)
	bool rasterThresholdAuto = true; // when true, uses Otsu; otherwise rasterThresholdValue
	int rasterThresholdValue = 128; // 0..255
	// Optional manual tone/levels adjustment (applies before threshold / raster mode conversion).
	bool rasterToneEnabled = false;
	int rasterToneBlack = 0;      // 0..255
	int rasterToneWhite = 255;    // 0..255
	int rasterToneGamma100 = 100; // gamma = gamma100/100
	bool rasterAutoLevel = true; // stretch luminance range based on image content
	int rasterBrightness = 0; // -100..100
	int rasterContrast = 0; // -100..100
	int rasterSharpen = 0; // 0..100 (unsharp mask strength)
	int rasterDespeckle = 0; // 0 disables; higher values apply stronger median filtering
	// Grayscale power mapping.
	int rasterMinPowerS = 0; // minimum S used for non-white pixels (0..layer power)
	// If true, scanlines alternate direction (faster). If false, always scan forward.
	bool rasterBidirectional = true;
	// Raster overscan distance (mm) for edge quality; 0 disables.
	double rasterOverScanMm = 0.0;
	RasterMode rasterMode = RasterMode::GrayscalePower;
	// Raster scan strategy: how the emitter traverses the image.
	RasterScanStrategy rasterScanStrategy = RasterScanStrategy::SkipBlanks;
	// Minimum blank gap distance (mm) to trigger a G0 rapid instead of G1 S0.
	// Used by SkipBlanks and Islands strategies.
	double rasterSkipBlankGapMm = 5.0;
	// If true, blank pixel runs within scanline segments use G0 rapid instead
	// of G1 S0 at feed speed. Faster but may cause vibration on some machines.
	bool rasterFastBlankTravel = true;

	// If true, attempt to auto-split raster images into connected components
	// and only emit scanlines inside those components to avoid travel over
	// empty areas.
	bool rasterAutoSplit = true;
	// Height-map (3D relief) engraving settings (used when rasterMode == HeightMapRelief).
	int rasterHeightMapSteps = 8; // number of depth layers (2..64)
	double rasterHeightMapDepthMm = 1.0; // max depth in mm (laser: cumulative passes; CNC: Z depth)
	bool rasterHeightMapUseZ = false; // if true, emit Z moves per depth layer
	double rasterHeightMapZSafeMm = 5.0; // safe Z height for rapid moves
	// If true, hatch fill alternates direction. If false, always scans forward.
	bool fillBidirectional = true;
	// Hatch/scanline angle for fill engraving (degrees). 0 = horizontal; 90 = vertical.
	double fillScanAngleDeg = 0.0;

	// Cylinder correction for rotary engraving (pre-warps coordinates).
	bool cylinderCorrectionEnabled = false;
	double cylinderDiameterMm = 50.0;  // diameter of cylindrical surface
	bool cylinderCorrectionXAxis = true; // true = horizontal cylinder
	bool cylinderCorrectionMirror = false;

	// Height-map surface compensation (auto-focus / bed leveling).
	// When enabled, Z moves are inserted to follow the measured surface profile.
	bool heightMapCompensation = false;
	double heightMapReferenceZ = 0.0;      // Z datum subtracted from map values
	double heightMapMaxSegmentMm = 5.0;     // Max XY distance between Z updates
	double heightMapMaxCorrectionMm = 5.0;  // Clamp Z correction to +/- this value
	const HeightMap *heightMapData = nullptr; // pointer to active height map (nullptr disables)

	// CNC tool management (Phase 4).
	int activeToolNumber = 1;          // Currently selected tool (T-number)
	int toolChangePolicy = 0;         // 0=Ignore, 1=PauseManual, 2=AutoATC, 3=Macro

	// Work coordinate system (Phase 5).
	int activeWorkOffset = 1;         // 1=G54, 2=G55, ..., 6=G59
};

struct PathOptimizationStats {
	bool wasOptimized = false;
	QString method;
	int shapeCount = 0;
	double travelDistanceBeforeMm = 0.0;
	double travelDistanceAfterMm = 0.0;
	double timeSavedSeconds = 0.0;
	int nestingLevels = 0;
};

struct GcodeResult {
	QString gcode;
	QString warnings;
	PathOptimizationStats optimizationStats;
};

struct ViewBox {
	bool valid = false;
	double minX = 0.0;
	double minY = 0.0;
	double width = 0.0;
	double height = 0.0;
};

GcodeResult generateGrblLaserGcode(const SvgDocument &doc, const GcodeSettings &settings);

// Helper functions used by raster and vector export modules
QString fmt(double v);
QPointF svgToMachine(const QPointF &pSvg, const ViewBox &vb, const GcodeSettings &s);
void appendMove(QStringList &lines, QPointF &curMm, const QPointF &targetMm, double rapid, bool absolute);
void appendCutLine(QStringList &lines, QPointF &curMm, const QPointF &targetMm, double feed, bool absolute);
void appendCutLineWithS(QStringList &lines, QPointF &curMm, const QPointF &targetMm, double feed, int s, bool absolute);
void appendMoveZ(QStringList &lines, double &curZ, double targetZ, double rapid, bool absolute);
void appendCutZ(QStringList &lines, double &curZ, double targetZ, double feed, bool absolute);
double segmentTimeSec(const QPointF &a, const QPointF &b, double feedMmPerMin);
void enforceMaxLaserOnIfNeeded(QStringList &lines, bool useM4, double &onAccumSec, double maxOnSec);
QList<QPolygonF> pathPolygonsPreferFill(const QPainterPath &p);

} // namespace laserapp
