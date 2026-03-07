#pragma once

class QApplication;

enum class AxisGlamTheme {
	Light,
	Dark,
};

// Applies the selected app-wide theme palette and base stylesheet.
void applyAxisGlamTheme(QApplication &app, AxisGlamTheme theme);

// Backward-compatible helper (kept for existing call sites).
void applyFuturisticThemeImpl(QApplication &app);
