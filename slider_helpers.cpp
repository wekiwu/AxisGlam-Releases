// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "slider_helpers.h"
#include <QHBoxLayout>
#include <QSlider>

namespace slider_helpers {

QWidget *createSliderSpinBox(QDoubleSpinBox *spinBox, double minVal, double maxVal, double step) {
    auto *container = new QWidget();
    auto *layout = new QHBoxLayout(container);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(10);

    auto *slider = new QSlider(Qt::Horizontal, container);
    slider->setRange(static_cast<int>(minVal / step), static_cast<int>(maxVal / step));
    slider->setValue(static_cast<int>(spinBox->value() / step));
    slider->setTickPosition(QSlider::TicksBelow);
    slider->setTickInterval(static_cast<int>((maxVal - minVal) / step / 10));

    layout->addWidget(slider, 2);
    layout->addWidget(spinBox, 1);

    QObject::connect(slider, &QSlider::valueChanged, [spinBox, step](int value) {
        spinBox->setValue(value * step);
    });

    QObject::connect(spinBox, qOverload<double>(&QDoubleSpinBox::valueChanged), [slider, step](double value) {
        slider->setValue(static_cast<int>(value / step));
    });

    return container;
}

QWidget *createSliderSpinBox(QSpinBox *spinBox, int minVal, int maxVal, int step) {
    auto *container = new QWidget();
    auto *layout = new QHBoxLayout(container);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(10);

    auto *slider = new QSlider(Qt::Horizontal, container);
    slider->setRange(minVal / step, maxVal / step);
    slider->setValue(spinBox->value() / step);
    slider->setTickPosition(QSlider::TicksBelow);
    slider->setTickInterval((maxVal - minVal) / step / 10);

    layout->addWidget(slider, 2);
    layout->addWidget(spinBox, 1);

    QObject::connect(slider, &QSlider::valueChanged, [spinBox, step](int value) {
        spinBox->setValue(value * step);
    });

    QObject::connect(spinBox, qOverload<int>(&QSpinBox::valueChanged), [slider, step](int value) {
        slider->setValue(value / step);
    });

    return container;
}

} // namespace slider_helpers
