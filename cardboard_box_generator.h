// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include <QtCore/QRectF>
#include <QtCore/QString>
#include <QtCore/QVector>

#include "svg_structured.h"

namespace cardboard {

// A parametric corrugated-cardboard box generator.
//
// Primary target:
// - FEFCO 0201 / RSC (Regular Slotted Container)
//   * 4 side panels + glue flap
//   * top/bottom flaps
//   * CUT geometry: outer outline + flap separation slits
//   * SCORE geometry: fold lines (between panels, and body↔flaps)
//
// Units:
// - All dimensions are in millimeters.

enum class DimensionMode {
	Internal, // inputs describe the intended assembled INTERNAL dimensions
	External, // inputs describe the intended assembled EXTERNAL dimensions
};

enum class FluteDirection {
	AlongHeight,  // flute runs parallel to box height (typical for stacking strength)
	AroundBox,    // flute runs around the perimeter
};

// Supported corrugated box net styles.
//
// Notes:
// - FEFCO naming is used loosely as a mental model for common shop patterns.
// - The important thing for LaserApp is: CUT vs SCORE paths are separated.
enum class BoxStyle {
	Rsc0201 = 0,          // Regular Slotted Container (shipping box)
	HalfSlotted0200 = 1,  // Like RSC but flaps only on one end (typically top)
	FullOverlap0203 = 2,  // Full overlap flaps (stronger closure)
	MailerTuckTop = 3,    // Simple mailer: base + walls + hinged lid + tuck flap
	Tray = 4,             // Simple tray (base + 4 walls), corners relieved
	TwoPieceLidAndBase = 5, // Two-piece set (lid tray + base tray)
	PizzaFolder = 6,      // One-piece folder (pizza-style) using tuck-top mechanics
	CustomSlotted02xx = 7, // Parametric 02xx-style slotted box builder
	CustomFolder04xx = 8,  // Parametric 04xx-style folder/mailer builder
};

struct FlapParams {
	bool autoSize = true;
	// For RSC:
	// - "major" flaps: attached to the LONG panels (Length panels). Typical size: Width/2.
	// - "minor" flaps: attached to the SHORT panels (Width panels). Typical size: Length/2.
	double majorLenMm = 0.0;
	double minorLenMm = 0.0;

	// Gap between opposing flaps when the box is closed.
	// Implemented as shortening each flap by gap/2.
	double gapMm = 3.0;
};

// Parameters for a simple corrugated mailer box (tuck-top).
struct MailerParams {
	// Extra clearance added to the lid panel (to help close over material thickness).
	// 0 = auto (materialThicknessMm).
	double lidClearanceMm = 0.0;
	// Length of the tuck flap beyond the lid panel.
	// 0 = auto (~0.6 * height).
	double tuckFlapMm = 0.0;
	// Dust flap depth (side small flaps) used for closing stability.
	// 0 = auto (~0.6 * height).
	double dustFlapMm = 0.0;
	// Add small thumb notches on the front lip (cut), purely ergonomic.
	bool includeThumbNotches = true;
	// Notch radius.
	double thumbNotchRadiusMm = 6.0;

	// Advanced folder controls (let this represent a wide range of 04xx-ish patterns).
	// Heights are flap/wall depths extending from the base panel.
	bool includeSideWalls = true;
	bool includeFrontWall = true;
	bool includeLid = true;
	// 0 = auto (= heightMm after dim-mode adjustment)
	double sideWallMm = 0.0;
	double frontWallMm = 0.0;
	double backWallMm = 0.0;
};

struct TrayParams {
	// Extra corner relief to prevent tearing/buckling at corners.
	// 0 = auto (materialThicknessMm).
	double cornerReliefMm = 0.0;
};

struct TwoPieceParams {
	// Added to lid internal dims on each side (to fit over the base).
	// 0 = auto (materialThicknessMm).
	double lidClearanceMm = 0.0;
	// Separation gap between the two nets in the layout.
	double layoutGapMm = 10.0;
};

struct Params {
	// Requested assembled dimensions.
	double lengthMm = 200.0;
	double widthMm = 150.0;
	double heightMm = 120.0;

	BoxStyle style = BoxStyle::Rsc0201;

	DimensionMode dimMode = DimensionMode::Internal;

	// Corrugated caliper / thickness.
	double materialThicknessMm = 3.0;

	// Fold/bend allowance, used to map requested internal/external dims into score-to-score dims.
	// If you're picky about fit, you can tune this to match your cardboard + scoring method.
	// Default: materialThicknessMm.
	double foldAllowanceMm = 0.0; // 0 => auto = materialThicknessMm

	// Glue flap width.
	double glueFlapMm = 25.0;

	// Optional kerf (cut compensation). NOTE: we do not offset geometry; this is kept for UI/storage
	// consistency and for future geometric offsetting.
	double kerfMm = 0.0;

	// Visual/laser score line width (stroke width only; does not change geometry).
	double scoreStrokeWidthMm = 0.2;

	// Cut line stroke width (stroke width only; does not change geometry).
	double cutStrokeWidthMm = 0.2;

	// Add text labels for panels.
	bool includeLabels = true;

	// Add a flute-direction arrow annotation.
	bool includeFluteArrow = true;
	FluteDirection fluteDirection = FluteDirection::AlongHeight;

	// RSC flap parameters.
	FlapParams flaps;

	// If enabled, use separate flap sizing for top vs bottom ends.
	bool separateEndFlaps = false;
	FlapParams topFlaps;
	FlapParams bottomFlaps;

	// For RSC-like styles: control whether each end has flaps.
	bool includeTopFlaps = true;
	bool includeBottomFlaps = true;

	MailerParams mailer;
	TrayParams tray;
	TwoPieceParams twoPiece;
};

struct Result {
	QVector<laserapp::SvgShape> cutShapes;
	QVector<laserapp::SvgShape> scoreShapes;
	QVector<laserapp::SvgShape> labelShapes;
	QRectF bounds;
};

// Build an RSC/FEFCO-0201 style net.
Result makeRscBoxNet(const Params &params);

// Generic entry point: dispatches based on Params::style.
Result makeBoxNet(const Params &params);

} // namespace cardboard
