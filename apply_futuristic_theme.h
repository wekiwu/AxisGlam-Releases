// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

class QApplication;

enum class AxisGlamTheme {
	Light,
	Dark,
};

// Applies the selected app-wide theme palette (Fusion style).
// Does NOT call app.setStyleSheet() — Fusion style paints
// QMainWindow backgrounds from QPalette::Window automatically.
void applyAxisGlamTheme(QApplication &app, AxisGlamTheme theme);

// Backward-compatible helper (kept for existing call sites).
void applyFuturisticThemeImpl(QApplication &app);
