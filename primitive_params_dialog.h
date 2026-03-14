// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once


#include <QDialog>
#include "tool_3d_compartment.h"

class QDoubleSpinBox;
class QSpinBox;
class QWidget;

namespace laserapp {

/// Small wireframe preview widget for primitive parameter dialog.
class PrimitivePreviewWidget : public QWidget {
    Q_OBJECT
public:
    explicit PrimitivePreviewWidget(Primitive3dKind kind, QWidget *parent = nullptr);
    void setParams(float a, float b, float c, int segments);

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    Primitive3dKind kind_;
    float paramA_ = 20.0f, paramB_ = 20.0f, paramC_ = 20.0f;
    int segments_ = 32;
};

/// Compact dark-themed dialog shown when adding a primitive, allowing the user
/// to set initial size/segments before creation.
class PrimitiveParamsDialog : public QDialog {
    Q_OBJECT
public:
    explicit PrimitiveParamsDialog(Primitive3dKind kind, QWidget *parent = nullptr);

    float paramA() const;   ///< Width / Height / Radius depending on kind
    float paramB() const;   ///< Depth / Radius / Minor radius
    float paramC() const;   ///< Height (cone/box)
    int   segments() const; ///< Segment count for curved primitives

private:
    void buildUi(Primitive3dKind kind);

    QDoubleSpinBox *spinA_ = nullptr;
    QDoubleSpinBox *spinB_ = nullptr;
    QDoubleSpinBox *spinC_ = nullptr;
    QSpinBox *spinSegments_ = nullptr;
    PrimitivePreviewWidget *preview_ = nullptr;
};

} // namespace laserapp

