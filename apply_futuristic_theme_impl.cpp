#include "apply_futuristic_theme.h"
#include <QApplication>
#include <QPalette>
#include <QColor>
#include <QString>

void applyFuturisticThemeImpl(QApplication &app) {
    QApplication::setStyle("Fusion");
    QPalette p;
    p.setColor(QPalette::Window, QColor(13, 16, 24));
    p.setColor(QPalette::WindowText, QColor(230, 235, 245));
    p.setColor(QPalette::Base, QColor(10, 12, 18));
    p.setColor(QPalette::AlternateBase, QColor(16, 19, 28));
    p.setColor(QPalette::Text, QColor(230, 235, 245));
    p.setColor(QPalette::Button, QColor(18, 22, 32));
    p.setColor(QPalette::ButtonText, QColor(230, 235, 245));
    p.setColor(QPalette::ToolTipBase, QColor(10, 12, 18));
    p.setColor(QPalette::ToolTipText, QColor(230, 235, 245));
    p.setColor(QPalette::Highlight, QColor(0, 200, 220));
    p.setColor(QPalette::HighlightedText, QColor(10, 12, 18));
    p.setColor(QPalette::Link, QColor(0, 200, 220));
    p.setColor(QPalette::BrightText, QColor(255, 90, 140));
    app.setPalette(p);

    const QString qss = QString::fromUtf8(R"QSS(
QMainWindow { background: palette(window); }
)QSS");

    app.setStyleSheet(qss);
}
