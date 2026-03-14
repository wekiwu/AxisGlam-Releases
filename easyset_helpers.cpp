// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "easyset_helpers.h"

QString easySetPreferredDeviceModeCode() {
    // xTool D1 Pro 2.0 (as seen in EasySet payloads) uses deviceMode.code == "MDP2".
    return QStringLiteral("MDP2");
}
