// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once
// cam_operation.h — CAM toolpath operation types and generation.
//
// Takes QPainterPath contours + operation parameters and generates
// machine-agnostic ToolpathOp sequences for profile, pocket, drill, etc.

#include "gcode_post_processor.h"
#include "tool_library.h"

#include <QPainterPath>
#include <QVector>
#include <QRectF>

namespace laserapp {

// ---------------------------------------------------------------------------
// CAM operation types
// ---------------------------------------------------------------------------
enum class CamOpType {
	ProfileOutside,  // Contour following, tool outside path
	ProfileInside,   // Contour following, tool inside path
	ProfileOnLine,   // Contour following, tool center on path
	Pocket,          // Area clearing (contour-offset or parallel lines)
	Drill,           // Peck drilling at point locations
	Engrave,         // V-carve / surface engraving
	FaceMill,        // Full surface facing (rectangular clearing)
};

// ---------------------------------------------------------------------------
// Pocket clearing strategy
// ---------------------------------------------------------------------------
enum class PocketStrategy {
	ContourOffset,   // Offset contour inward by stepover
	ParallelLines,   // Horizontal/vertical raster lines within contour
};

// ---------------------------------------------------------------------------
// CAM operation definition — describes what to do
// ---------------------------------------------------------------------------
struct CamOperationDef {
	CamOpType type = CamOpType::ProfileOutside;

	// Tool selection
	int toolNumber = 1;

	// Cutting parameters
	double feedRate = 800.0;       // mm/min
	double plungeRate = 200.0;     // mm/min
	double spindleRpm = 12000.0;

	// Depth parameters
	double totalDepth = 3.0;       // total depth to cut (mm, positive)
	double depthPerPass = 1.0;     // step-down per pass (mm)
	double safeZ = 5.0;            // safe retract height (mm)
	double topOfStock = 0.0;       // Z coordinate of stock surface

	// Profile / pocket parameters
	double stepOver = 0.4;         // fraction of tool diameter (0.1..1.0)
	PocketStrategy pocketStrategy = PocketStrategy::ContourOffset;

	// Tab (holding tab) parameters for profile cuts
	bool tabsEnabled = false;
	int tabCount = 4;              // number of tabs around perimeter
	double tabWidth = 5.0;         // tab width (mm)
	double tabHeight = 1.0;        // tab height from bottom (mm)

	// Lead-in / Lead-out (arc entry/exit)
	double leadInRadius = 0.0;     // lead-in arc radius (mm), 0 = disabled
	double leadOutRadius = 0.0;    // lead-out arc radius (mm), 0 = disabled

	// Ramp entry (gradual plunge instead of vertical)
	bool rampEntry = false;
	double rampAngleDeg = 3.0;     // ramp angle in degrees

	// Drill-specific
	double peckDepth = 2.0;        // depth per peck (mm)
	double dwellSeconds = 0.5;     // dwell at bottom (seconds)
	bool   spotDrill = false;      // if true, only drill to spotDepth
	double spotDepth = 0.5;        // spot drill depth (mm)

	// Name / comment
	QString name;
};

// ---------------------------------------------------------------------------
// CAM operation — generates toolpath from contour + definition
// ---------------------------------------------------------------------------
class CamOperation {
public:
	/// Generate toolpath ops from a QPainterPath contour and operation def.
	static QVector<ToolpathOp> generate(const QPainterPath &contour,
	                                    const CamOperationDef &def,
	                                    const ToolDefinition &tool);

private:
	/// Profile cut (outside / inside / on-line)
	static QVector<ToolpathOp> generateProfile(const QPainterPath &contour,
	                                           const CamOperationDef &def,
	                                           const ToolDefinition &tool);

	/// Pocket clearing
	static QVector<ToolpathOp> generatePocket(const QPainterPath &contour,
	                                          const CamOperationDef &def,
	                                          const ToolDefinition &tool);

	/// Peck drilling at centroid points
	static QVector<ToolpathOp> generateDrill(const QPainterPath &contour,
	                                         const CamOperationDef &def);

	/// Surface facing across bounding box
	static QVector<ToolpathOp> generateFaceMill(const QPainterPath &contour,
	                                            const CamOperationDef &def,
	                                            const ToolDefinition &tool);

	/// Engrave along path (surface only, no depth stepping)
	static QVector<ToolpathOp> generateEngrave(const QPainterPath &contour,
	                                           const CamOperationDef &def);

	/// Helper: multi-pass Z stepping with safe retract
	static QVector<ToolpathOp> multiPassContour(const QPolygonF &poly,
	                                            const CamOperationDef &def,
	                                            bool closedPath);

	/// Helper: create a ToolpathOp for a rapid move
	static ToolpathOp makeRapid(double x, double y, double z);

	/// Helper: create a ToolpathOp for a linear cut move
	static ToolpathOp makeLinear(double x, double y, double z, double feed);

	/// Helper: flatten a QPainterPath into equidistant points
	static QPolygonF flattenPath(const QPainterPath &path, double tolerance = 0.05);

	/// Helper: offset a polygon by a distance (positive = outward)
	static QVector<QPolygonF> offsetPolygon(const QPolygonF &poly, double offset);
};

// ---------------------------------------------------------------------------
// String helpers
// ---------------------------------------------------------------------------
QString camOpTypeToString(CamOpType t);
CamOpType camOpTypeFromString(const QString &s);
QString camOpTypeDisplayName(CamOpType t);
QVector<QPair<CamOpType, QString>> allCamOpTypes();

} // namespace laserapp
