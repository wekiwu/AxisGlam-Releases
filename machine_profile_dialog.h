// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include "gcode_preview_view.h"
#include "profiles_manager.h"

#include <QVector>
#include <QRectF>

class QWidget;

struct EstimateResult {
	GcodeEstimate estimate;
	QVector<GcodePreviewSegment> segs;
	QRectF bounds;
	bool hasBounds = false;
};

bool editMachineProfileDialog(QWidget *parent, ProfilesManager::MachineProfile &mp);
