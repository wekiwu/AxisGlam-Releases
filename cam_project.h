// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once
// cam_project.h — CAM project / job orchestration.
//
// CamJob holds a list of CamOperationDef entries, stock dimensions,
// and generates complete G-code via the post-processor.

#include "cam_operation.h"
#include "gcode_post_processor.h"
#include "tool_library.h"
#include "tool_change_handler.h"

#include <QPainterPath>
#include <QJsonObject>

namespace laserapp {

// ---------------------------------------------------------------------------
// Stock definition
// ---------------------------------------------------------------------------
struct StockDef {
	double width = 100.0;   // X dimension (mm)
	double height = 100.0;  // Y dimension (mm)
	double thickness = 10.0; // Z dimension (mm)
	double originX = 0.0;   // stock origin offset X
	double originY = 0.0;   // stock origin offset Y
	double topZ = 0.0;      // Z of the stock top surface

	QJsonObject toJson() const;
	static StockDef fromJson(const QJsonObject &obj);
};

// ---------------------------------------------------------------------------
// An operation entry in a CAM job (def + contour reference)
// ---------------------------------------------------------------------------
struct CamJobEntry {
	CamOperationDef def;
	QPainterPath contour;  // the geometry for this operation
	bool enabled = true;

	QJsonObject toJson() const; // contour not serialized (referenced by shape index)
	static CamJobEntry fromJson(const QJsonObject &obj);
};

// ---------------------------------------------------------------------------
// CAM job — the top-level project
// ---------------------------------------------------------------------------
class CamJob {
public:
	CamJob() = default;

	// Stock
	StockDef stock;

	// Operations (ordered)
	QVector<CamJobEntry> operations;

	// Add / remove operations
	void addOperation(const CamJobEntry &entry);
	void removeOperation(int index);
	void moveOperation(int from, int to);

	// Generate complete G-code
	QString generateGcode(const GcodeSettings &settings) const;

	// JSON serialization
	QJsonObject toJson() const;
	static CamJob fromJson(const QJsonObject &obj);

private:
	/// Generate toolpath ops for all operations with tool changes.
	QVector<ToolpathOp> generateAllOps(const GcodeSettings &settings) const;
};

} // namespace laserapp
