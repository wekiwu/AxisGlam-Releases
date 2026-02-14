#include "pch.h"
#include "easyset_helpers.h"

QString easySetPreferredDeviceModeCode() {
    // xTool D1 Pro 2.0 (as seen in EasySet payloads) uses deviceMode.code == "MDP2".
    return QStringLiteral("MDP2");
}
