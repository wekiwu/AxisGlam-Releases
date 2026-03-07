#include "apply_futuristic_theme.h"
#include <QApplication>
#include <QPalette>
#include <QColor>
#include <QString>
#include <QStyle>

void applyAxisGlamTheme(QApplication &app, AxisGlamTheme theme) {
    // Only set Fusion if it's not already the active style.  Calling
    // setStyle("Fusion") creates a NEW QFusionStyle object every time;
    // the pointer differs from the current style, so Qt performs a full
    // un-polish / re-polish of every widget — disrupting QMainWindow's
    // cached layout on maximized windows and pushing the status bar
    // off-screen.
    if (!QApplication::style()
        || QApplication::style()->name().compare(
               QLatin1String("Fusion"), Qt::CaseInsensitive) != 0) {
        QApplication::setStyle(QStringLiteral("Fusion"));
    }

    const bool dark = (theme == AxisGlamTheme::Dark);
    QPalette p;

    if (dark) {
        p.setColor(QPalette::Window, QColor(18, 22, 30));
        p.setColor(QPalette::WindowText, QColor(228, 236, 248));
        p.setColor(QPalette::Base, QColor(12, 16, 24));
        p.setColor(QPalette::AlternateBase, QColor(22, 28, 38));
        p.setColor(QPalette::Text, QColor(228, 236, 248));
        p.setColor(QPalette::Button, QColor(24, 30, 40));
        p.setColor(QPalette::ButtonText, QColor(228, 236, 248));
        p.setColor(QPalette::ToolTipBase, QColor(30, 36, 46));
        p.setColor(QPalette::ToolTipText, QColor(236, 242, 252));
        p.setColor(QPalette::Highlight, QColor(48, 160, 232));
        p.setColor(QPalette::HighlightedText, QColor(10, 14, 20));
        p.setColor(QPalette::Link, QColor(92, 182, 242));
        p.setColor(QPalette::BrightText, QColor(255, 120, 150));
        p.setColor(QPalette::Mid, QColor(60, 78, 100));
        p.setColor(QPalette::Dark, QColor(8, 11, 16));
        p.setColor(QPalette::Shadow, QColor(0, 0, 0));
        p.setColor(QPalette::PlaceholderText, QColor(150, 168, 190));
    } else {
        p.setColor(QPalette::Window, QColor(250, 253, 255));
        p.setColor(QPalette::WindowText, QColor(26, 36, 50));
        p.setColor(QPalette::Base, QColor(255, 255, 255));
        p.setColor(QPalette::AlternateBase, QColor(238, 244, 250));
        p.setColor(QPalette::Text, QColor(26, 36, 50));
        p.setColor(QPalette::Button, QColor(232, 240, 248));
        p.setColor(QPalette::ButtonText, QColor(26, 36, 50));
        p.setColor(QPalette::ToolTipBase, QColor(255, 255, 255));
        p.setColor(QPalette::ToolTipText, QColor(26, 36, 50));
        p.setColor(QPalette::Highlight, QColor(0, 122, 204));
        p.setColor(QPalette::HighlightedText, QColor(255, 255, 255));
        p.setColor(QPalette::Link, QColor(0, 122, 204));
        p.setColor(QPalette::BrightText, QColor(180, 40, 80));
        p.setColor(QPalette::Mid, QColor(154, 174, 198));
        p.setColor(QPalette::Dark, QColor(128, 148, 172));
        p.setColor(QPalette::Shadow, QColor(88, 108, 132));
        p.setColor(QPalette::PlaceholderText, QColor(124, 142, 166));
    }

    app.setPalette(p);

    // Force all widgets to re-read the updated palette by re-applying a
    // minimal app-level stylesheet.  This triggers un-polish / re-polish,
    // which is necessary for complete theme propagation.
    //
    // The layout disruption that previously pushed the status bar
    // off-screen was caused by normalizeTopToolbars() re-showing hidden
    // toolbars (fixed separately), NOT by this stylesheet call.  With
    // those toolbars staying hidden and layout()->activate() in the
    // toggle handlers, the re-polish is safe.
    app.setStyleSheet(QStringLiteral(
        "QMainWindow { background: palette(window); }"));
}

void applyFuturisticThemeImpl(QApplication &app) {
    applyAxisGlamTheme(app, AxisGlamTheme::Dark);
}
