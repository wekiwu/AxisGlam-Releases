// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include <QFormLayout>

class QDialog;
class QVBoxLayout;

namespace generator_ui_helpers {
    QFormLayout *createScrollableGeneratorForm(QDialog &dlg, QVBoxLayout **outOuterLayout);
    QFormLayout *createEnhancedGeneratorForm(QDialog &dlg, QVBoxLayout **outOuterLayout);
}

// Backwards-compatible global wrappers
inline QFormLayout *createScrollableGeneratorForm(QDialog &dlg, QVBoxLayout **outOuterLayout) {
    return generator_ui_helpers::createScrollableGeneratorForm(dlg, outOuterLayout);
}
inline QFormLayout *createEnhancedGeneratorForm(QDialog &dlg, QVBoxLayout **outOuterLayout) {
    return generator_ui_helpers::createEnhancedGeneratorForm(dlg, outOuterLayout);
}
