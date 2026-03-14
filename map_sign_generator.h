// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include "svg_structured.h"

#include <QtCore/QByteArray>
#include <QtCore/QRectF>
#include <QtCore/QString>
#include <QtCore/QVector>

#include <optional>

namespace laserapp::mapsign {

struct BBox {
	double south = 0.0;
	double west = 0.0;
	double north = 0.0;
	double east = 0.0;

	bool isValid(QString *errOut = nullptr) const;
};

struct Params {
	BBox bbox;
	double widthMm = 300.0;
	double heightMm = 200.0;
	double marginMm = 8.0;

	// Panelization (optional): split the generated map into a grid of panels.
	// Total panel count = panelCols * panelRows.
	int panelCols = 1;
	int panelRows = 1;
	double panelGapMm = 8.0;

	bool includeRoads = true;
	// Road detail preset:
	// 0 = Major roads only
	// 1 = City roads (default)
	// 2 = Neighborhood (adds residential/unclassified)
	// 3 = All ways (adds service/paths; can be very dense)
	int roadDetailPreset = 1;
	// Simplification in document mm: consecutive points closer than this are dropped.
	// Higher values reduce detail but improve performance.
	double simplifyEpsMm = 0.02;
	bool includeWater = true;
	bool includeParks = false;

	// If true, roads are generated as filled/buffered "pieces" (stroked centerlines -> outline path)
	// suitable for cutting as raised elements.
	bool roadsAsRaisedPieces = false;

	bool addBorderCut = true;

	double roadStrokeMm = 0.25;
	double waterStrokeMm = 0.35;
	double parkStrokeMm = 0.15;
	double attributionFontMm = 3.0;
};

struct Result {
	QVector<laserapp::SvgShape> shapes;
	QRectF signRectMm;
	QString attribution;
};

// Builds an Overpass QL query.
QString buildOverpassQuery(const Params &p);

// Converts Overpass JSON to document-space shapes in a local sign coordinate system:
// x in [0..widthMm], y in [0..heightMm]. Shapes have translate=(0,0); caller can translate.
std::optional<Result> generateFromOverpassJson(const QByteArray &jsonUtf8, const Params &p, QString *errOut);

} // namespace laserapp::mapsign
