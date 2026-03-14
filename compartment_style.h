// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include <QString>

/// Shared styling constants for the 2D and 3D left tool compartments.
/// Both mainwindow_compartments.cpp and tool_3d_compartment.cpp reference
/// these values to ensure pixel-perfect visual consistency between workspaces.
namespace compartment_style {

// --- Container dimensions ---
inline constexpr int kCompartmentWidth = 64;

// --- Shadow parameters ---
inline constexpr int kShadowBlurRadius = 20;
inline constexpr int kShadowOffsetX = 0;
inline constexpr int kShadowOffsetY = 3;
// Shadow color: QColor(20, 100, 200, 60) — applied programmatically.

// --- Layout ---
inline constexpr int kMarginLeft = 4;
inline constexpr int kMarginTop = 6;
inline constexpr int kMarginRight = 4;
inline constexpr int kMarginBottom = 6;
inline constexpr int kSpacing = 2;

// --- Group label style ---
inline const QString kGroupLabelStyle = QStringLiteral(
    "QLabel {"
    "  color: rgba(130, 175, 220, 0.60);"
    "  font-size: 9px;"
    "  font-weight: 700;"
    "  letter-spacing: 1.5px;"
    "  padding: 2px 3px;"
    "  background: transparent;"
    "  border: none;"
    "}");

// --- Divider style ---
inline const QString kDividerStyle = QStringLiteral(
    "background: rgba(64, 180, 255, 0.18);"
    "border: none;"
    "margin: 3px 6px;");

} // namespace compartment_style
