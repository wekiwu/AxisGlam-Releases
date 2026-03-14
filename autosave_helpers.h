// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include <QString>

namespace autosave_helpers {
	QString getAutoSavePath();
	QString getAutoSaveBackupPath();
	void logAppEvent(const QString &event);
}
