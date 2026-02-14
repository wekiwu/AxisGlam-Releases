#pragma once

#include <QApplication>

// Applies the futuristic dark theme. Implemented in apply_futuristic_theme.cpp
void applyFuturisticThemeImpl(QApplication &app);
#ifndef APPLY_FUTURISTIC_THEME_H
#define APPLY_FUTURISTIC_THEME_H

class QApplication;

void applyFuturisticThemeImpl(QApplication &app);

#endif // APPLY_FUTURISTIC_THEME_H
