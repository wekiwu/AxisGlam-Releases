// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include <QWidget>
#include <QDoubleSpinBox>
#include <QSpinBox>

namespace slider_helpers {
    QWidget *createSliderSpinBox(QDoubleSpinBox *spinBox, double minVal, double maxVal, double step = 1.0);
    QWidget *createSliderSpinBox(QSpinBox *spinBox, int minVal, int maxVal, int step = 1);
}

// Backwards-compatible global inline wrappers
inline QWidget *createSliderSpinBox(QDoubleSpinBox *spinBox, double minVal, double maxVal, double step = 1.0) { return slider_helpers::createSliderSpinBox(spinBox, minVal, maxVal, step); }
inline QWidget *createSliderSpinBox(QSpinBox *spinBox, int minVal, int maxVal, int step = 1) { return slider_helpers::createSliderSpinBox(spinBox, minVal, maxVal, step); }
