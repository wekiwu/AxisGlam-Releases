// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.


#include "pch.h"
#include "main_parts/dialogs_chunk1.h"

// Implementation uses function hooks assigned by the MainWindow TU so
// this TU does not need the complete MainWindow definition.

namespace dialogs_chunk1 {

std::function<void(MainWindow *)> traceSelectedImageImpl;
std::function<void(MainWindow *)> offsetSelectionImpl;

} // namespace dialogs_chunk1
