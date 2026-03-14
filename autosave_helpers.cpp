// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "autosave_helpers.h"
#include "main_helpers.h"

namespace autosave_helpers {
    QString getAutoSavePath() {
        return main_helpers::getAutoSavePath();
    }

    QString getAutoSaveBackupPath() {
        return main_helpers::getAutoSaveBackupPath();
    }

    void logAppEvent(const QString &event) {
        main_helpers::logAppEvent(event);
    }
}
