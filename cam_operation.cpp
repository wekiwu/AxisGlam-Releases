// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "cam_operation.h"
#include "main_helpers.h"

#include <QTransform>

namespace laserapp {

// ---------------------------------------------------------------------------
// ToolpathOp helpers
// ---------------------------------------------------------------------------

ToolpathOp CamOperation::makeRapid(double x, double y, double z)
{
	return ToolpathOp::rapid(x, y, z);
}

ToolpathOp CamOperation::makeLinear(double x, double y, double z, double feed)
{
	return ToolpathOp::linear(x, y, z, feed);
}

QPolygonF CamOperation::flattenPath(const QPainterPath &path, double tolerance)
{
	// Use Qt's built-in flattening
	const QList<QPolygonF> polys = path.toSubpathPolygons(QTransform());
	QPolygonF result;
	for (const auto &poly : polys) {
		if (!result.isEmpty() && !poly.isEmpty()) {
			// Insert a break marker if needed; for now, just append
			result << poly;
		} else {
			result = poly;
		}
	}
	Q_UNUSED(tolerance);
	return result;
}

QVector<QPolygonF> CamOperation::offsetPolygon(const QPolygonF &poly, double offset)
{
	// Simple polygon offset using QPainterPathStroker.
	// For production quality, Clipper2 would be used. This is a reasonable
	// approximation for basic CAM work.
	if (poly.size() < 3 || qFuzzyIsNull(offset))
		return { poly };

	QPainterPath pp;
	pp.addPolygon(poly);
	pp.closeSubpath();

	QPainterPathStroker stroker;
	stroker.setWidth(std::abs(offset) * 2.0);
	stroker.setJoinStyle(Qt::MiterJoin);
	stroker.setCapStyle(Qt::FlatCap);

	QPainterPath stroked = stroker.createStroke(pp);

	// For outward offset, use the outer boundary of the stroked path.
	// For inward offset, intersect with original.
	QPainterPath result;
	if (offset > 0) {
		result = main_helpers::safeUnite(pp, stroked);
	} else {
		// Inward: subtract stroke from original
		result = main_helpers::safeDiff(pp, stroked);
	}

	QVector<QPolygonF> polys;
	const auto subPaths = result.toSubpathPolygons(QTransform());
	for (const auto &sp : subPaths) {
		if (sp.size() >= 3)
			polys.append(sp);
	}

	if (polys.isEmpty())
		polys.append(poly); // fallback

	return polys;
}

// ---------------------------------------------------------------------------
// Main dispatch
// ---------------------------------------------------------------------------

QVector<ToolpathOp> CamOperation::generate(const QPainterPath &contour,
                                            const CamOperationDef &def,
                                            const ToolDefinition &tool)
{
	QVector<ToolpathOp> ops;

	// Comment header
	const QString commentText = def.name.isEmpty()
		? QStringLiteral("CAM operation: %1").arg(camOpTypeDisplayName(def.type))
		: def.name;
	ops.append(ToolpathOp::makeComment(commentText));

	switch (def.type) {
	case CamOpType::ProfileOutside:
	case CamOpType::ProfileInside:
	case CamOpType::ProfileOnLine:
		ops += generateProfile(contour, def, tool);
		break;
	case CamOpType::Pocket:
		ops += generatePocket(contour, def, tool);
		break;
	case CamOpType::Drill:
		ops += generateDrill(contour, def);
		break;
	case CamOpType::FaceMill:
		ops += generateFaceMill(contour, def, tool);
		break;
	case CamOpType::Engrave:
		ops += generateEngrave(contour, def);
		break;
	}

	// Retract to safe Z at end
	ops.append(makeRapid(0, 0, def.safeZ));

	return ops;
}

// ---------------------------------------------------------------------------
// Multi-pass contour cutting with Z stepping
// ---------------------------------------------------------------------------

QVector<ToolpathOp> CamOperation::multiPassContour(const QPolygonF &poly,
                                                    const CamOperationDef &def,
                                                    bool closedPath)
{
	QVector<ToolpathOp> ops;
	if (poly.size() < 2) return ops;

	const double startZ = def.topOfStock;
	const double endZ = def.topOfStock - def.totalDepth;
	double currentZ = startZ;

	while (currentZ > endZ + 1e-6) {
		currentZ -= def.depthPerPass;
		if (currentZ < endZ) currentZ = endZ;

		// Rapid to safe Z
		ops.append(makeRapid(poly.first().x(), poly.first().y(), def.safeZ));

		// Plunge to cut depth
		ops.append(makeLinear(poly.first().x(), poly.first().y(), currentZ, def.plungeRate));

		// Cut along contour
		for (int i = 1; i < poly.size(); ++i) {
			ops.append(makeLinear(poly[i].x(), poly[i].y(), currentZ, def.feedRate));
		}

		// Close path if needed
		if (closedPath && poly.size() > 2) {
			ops.append(makeLinear(poly.first().x(), poly.first().y(), currentZ, def.feedRate));
		}

		// Retract
		ops.append(makeRapid(poly.last().x(), poly.last().y(), def.safeZ));
	}

	return ops;
}

// ---------------------------------------------------------------------------
// Profile cut
// ---------------------------------------------------------------------------

QVector<ToolpathOp> CamOperation::generateProfile(const QPainterPath &contour,
                                                    const CamOperationDef &def,
                                                    const ToolDefinition &tool)
{
	QPolygonF poly = flattenPath(contour);
	if (poly.size() < 2) return {};

	// Apply tool offset
	double offset = 0.0;
	if (def.type == CamOpType::ProfileOutside)
		offset = tool.diameter / 2.0;
	else if (def.type == CamOpType::ProfileInside)
		offset = -tool.diameter / 2.0;
	// ProfileOnLine: offset = 0

	if (!qFuzzyIsNull(offset)) {
		auto offsetPolys = offsetPolygon(poly, offset);
		if (!offsetPolys.isEmpty())
			poly = offsetPolys.first();
	}

	return multiPassContour(poly, def, true);
}

// ---------------------------------------------------------------------------
// Pocket clearing
// ---------------------------------------------------------------------------

QVector<ToolpathOp> CamOperation::generatePocket(const QPainterPath &contour,
                                                   const CamOperationDef &def,
                                                   const ToolDefinition &tool)
{
	QVector<ToolpathOp> ops;
	const QPolygonF boundary = flattenPath(contour);
	if (boundary.size() < 3) return ops;

	const double stepOverMm = tool.diameter * def.stepOver;
	const QRectF bounds = contour.boundingRect();
	const double startZ = def.topOfStock;
	const double endZ = def.topOfStock - def.totalDepth;

	if (def.pocketStrategy == PocketStrategy::ParallelLines) {
		// Parallel line raster clearing within contour
		double currentZ = startZ;

		while (currentZ > endZ + 1e-6) {
			currentZ -= def.depthPerPass;
			if (currentZ < endZ) currentZ = endZ;

			bool forward = true;
			for (double y = bounds.top() + stepOverMm / 2.0;
			     y <= bounds.bottom(); y += stepOverMm)
			{
				// Find intersections of scanline with contour
				double xStart = bounds.left() + tool.diameter / 2.0;
				double xEnd = bounds.right() - tool.diameter / 2.0;

				if (xStart >= xEnd) continue;

				// Check if scanline points are inside contour
				if (!contour.contains(QPointF(xStart, y)) &&
				    !contour.contains(QPointF(xEnd, y)))
					continue;

				double xa = forward ? xStart : xEnd;
				double xb = forward ? xEnd : xStart;

				ops.append(makeRapid(xa, y, def.safeZ));
				ops.append(makeLinear(xa, y, currentZ, def.plungeRate));
				ops.append(makeLinear(xb, y, currentZ, def.feedRate));
				ops.append(makeRapid(xb, y, def.safeZ));

				forward = !forward;
			}
		}
	} else {
		// Contour offset: progressively offset inward
		double currentOffset = -tool.diameter / 2.0;
		QVector<QPolygonF> rings;

		while (true) {
			auto offsetPolys = offsetPolygon(boundary, currentOffset);
			bool anyValid = false;
			for (const auto &p : offsetPolys) {
				if (p.size() >= 3) {
					rings.append(p);
					anyValid = true;
				}
			}
			if (!anyValid) break;
			currentOffset -= stepOverMm;
		}

		// Cut each ring at each depth level
		double currentZ = startZ;
		while (currentZ > endZ + 1e-6) {
			currentZ -= def.depthPerPass;
			if (currentZ < endZ) currentZ = endZ;

			for (const auto &ring : rings) {
				ops.append(makeRapid(ring.first().x(), ring.first().y(), def.safeZ));
				ops.append(makeLinear(ring.first().x(), ring.first().y(), currentZ, def.plungeRate));

				for (int i = 1; i < ring.size(); ++i) {
					ops.append(makeLinear(ring[i].x(), ring[i].y(), currentZ, def.feedRate));
				}
				// Close
				ops.append(makeLinear(ring.first().x(), ring.first().y(), currentZ, def.feedRate));
				ops.append(makeRapid(ring.first().x(), ring.first().y(), def.safeZ));
			}
		}
	}

	return ops;
}

// ---------------------------------------------------------------------------
// Peck drilling
// ---------------------------------------------------------------------------

QVector<ToolpathOp> CamOperation::generateDrill(const QPainterPath &contour,
                                                  const CamOperationDef &def)
{
	QVector<ToolpathOp> ops;

	// Extract drill points: use element centroids
	const auto polys = contour.toSubpathPolygons(QTransform());
	QVector<QPointF> drillPoints;
	for (const auto &poly : polys) {
		if (poly.isEmpty()) continue;
		QPointF centroid(0, 0);
		for (const auto &pt : poly)
			centroid += pt;
		centroid /= poly.size();
		drillPoints.append(centroid);
	}

	if (drillPoints.isEmpty()) {
		// Use bounding rect center as single drill point
		drillPoints.append(contour.boundingRect().center());
	}

	const double startZ = def.topOfStock;
	const double endZ = def.topOfStock - (def.spotDrill ? def.spotDepth : def.totalDepth);

	for (const auto &pt : drillPoints) {
		// Rapid to position
		ops.append(makeRapid(pt.x(), pt.y(), def.safeZ));

		if (def.spotDrill) {
			// Simple spot drill
			ops.append(makeLinear(pt.x(), pt.y(), endZ, def.plungeRate));
			if (def.dwellSeconds > 0)
				ops.append(ToolpathOp::dwell(def.dwellSeconds * 1000.0));
			ops.append(makeRapid(pt.x(), pt.y(), def.safeZ));
		} else {
			// Peck drilling
			double currentDepth = startZ;
			while (currentDepth > endZ + 1e-6) {
				currentDepth -= def.peckDepth;
				if (currentDepth < endZ) currentDepth = endZ;

				ops.append(makeLinear(pt.x(), pt.y(), currentDepth, def.plungeRate));

				// Dwell at bottom
				if (def.dwellSeconds > 0)
					ops.append(ToolpathOp::dwell(def.dwellSeconds * 1000.0));

				// Retract to clear chips
				ops.append(makeRapid(pt.x(), pt.y(), def.safeZ));

				// Re-approach (rapid to just above previous depth if more pecks)
				if (currentDepth > endZ + 1e-6) {
					ops.append(makeRapid(pt.x(), pt.y(), currentDepth + 0.5));
				}
			}
		}
	}

	return ops;
}

// ---------------------------------------------------------------------------
// Face milling
// ---------------------------------------------------------------------------

QVector<ToolpathOp> CamOperation::generateFaceMill(const QPainterPath &contour,
                                                     const CamOperationDef &def,
                                                     const ToolDefinition &tool)
{
	QVector<ToolpathOp> ops;
	const QRectF bounds = contour.boundingRect();
	const double stepOverMm = tool.diameter * def.stepOver;
	const double startZ = def.topOfStock;
	const double endZ = def.topOfStock - def.totalDepth;
	double currentZ = startZ;

	while (currentZ > endZ + 1e-6) {
		currentZ -= def.depthPerPass;
		if (currentZ < endZ) currentZ = endZ;

		bool forward = true;
		for (double y = bounds.top() - tool.diameter / 2.0;
		     y <= bounds.bottom() + tool.diameter / 2.0;
		     y += stepOverMm)
		{
			double xa = bounds.left() - tool.diameter / 2.0;
			double xb = bounds.right() + tool.diameter / 2.0;

			if (!forward) std::swap(xa, xb);

			ops.append(makeRapid(xa, y, def.safeZ));
			ops.append(makeLinear(xa, y, currentZ, def.plungeRate));
			ops.append(makeLinear(xb, y, currentZ, def.feedRate));
			ops.append(makeRapid(xb, y, def.safeZ));

			forward = !forward;
		}
	}

	return ops;
}

// ---------------------------------------------------------------------------
// Engrave (surface follow)
// ---------------------------------------------------------------------------

QVector<ToolpathOp> CamOperation::generateEngrave(const QPainterPath &contour,
                                                    const CamOperationDef &def)
{
	QVector<ToolpathOp> ops;
	const auto polys = contour.toSubpathPolygons(QTransform());

	const double cutZ = def.topOfStock - def.totalDepth;

	for (const auto &poly : polys) {
		if (poly.size() < 2) continue;

		ops.append(makeRapid(poly.first().x(), poly.first().y(), def.safeZ));
		ops.append(makeLinear(poly.first().x(), poly.first().y(), cutZ, def.plungeRate));

		for (int i = 1; i < poly.size(); ++i) {
			ops.append(makeLinear(poly[i].x(), poly[i].y(), cutZ, def.feedRate));
		}

		ops.append(makeRapid(poly.last().x(), poly.last().y(), def.safeZ));
	}

	return ops;
}

// ---------------------------------------------------------------------------
// String helpers
// ---------------------------------------------------------------------------

QString camOpTypeToString(CamOpType t)
{
	switch (t) {
	case CamOpType::ProfileOutside: return QStringLiteral("profile_outside");
	case CamOpType::ProfileInside:  return QStringLiteral("profile_inside");
	case CamOpType::ProfileOnLine:  return QStringLiteral("profile_on_line");
	case CamOpType::Pocket:         return QStringLiteral("pocket");
	case CamOpType::Drill:          return QStringLiteral("drill");
	case CamOpType::Engrave:        return QStringLiteral("engrave");
	case CamOpType::FaceMill:       return QStringLiteral("face_mill");
	}
	return QStringLiteral("profile_outside");
}

CamOpType camOpTypeFromString(const QString &s)
{
	if (s == QStringLiteral("profile_outside")) return CamOpType::ProfileOutside;
	if (s == QStringLiteral("profile_inside"))  return CamOpType::ProfileInside;
	if (s == QStringLiteral("profile_on_line")) return CamOpType::ProfileOnLine;
	if (s == QStringLiteral("pocket"))          return CamOpType::Pocket;
	if (s == QStringLiteral("drill"))           return CamOpType::Drill;
	if (s == QStringLiteral("engrave"))         return CamOpType::Engrave;
	if (s == QStringLiteral("face_mill"))       return CamOpType::FaceMill;
	return CamOpType::ProfileOutside;
}

QString camOpTypeDisplayName(CamOpType t)
{
	switch (t) {
	case CamOpType::ProfileOutside: return QStringLiteral("Profile (Outside)");
	case CamOpType::ProfileInside:  return QStringLiteral("Profile (Inside)");
	case CamOpType::ProfileOnLine:  return QStringLiteral("Profile (On Line)");
	case CamOpType::Pocket:         return QStringLiteral("Pocket");
	case CamOpType::Drill:          return QStringLiteral("Drill");
	case CamOpType::Engrave:        return QStringLiteral("Engrave");
	case CamOpType::FaceMill:       return QStringLiteral("Face Mill");
	}
	return QStringLiteral("Profile (Outside)");
}

QVector<QPair<CamOpType, QString>> allCamOpTypes()
{
	return {
		{ CamOpType::ProfileOutside, QStringLiteral("Profile (Outside)") },
		{ CamOpType::ProfileInside,  QStringLiteral("Profile (Inside)") },
		{ CamOpType::ProfileOnLine,  QStringLiteral("Profile (On Line)") },
		{ CamOpType::Pocket,         QStringLiteral("Pocket") },
		{ CamOpType::Drill,          QStringLiteral("Drill") },
		{ CamOpType::Engrave,        QStringLiteral("Engrave") },
		{ CamOpType::FaceMill,       QStringLiteral("Face Mill") },
	};
}

} // namespace laserapp
