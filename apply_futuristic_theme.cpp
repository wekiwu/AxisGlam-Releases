// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "apply_futuristic_theme.h"
#include <QApplication>
#include <QPalette>
#include <QColor>

void applyFuturisticThemeImpl(QApplication &app) {
    QApplication::setStyle("Fusion");
    QPalette p;
    // Modern dark theme with richer contrast
    p.setColor(QPalette::Window, QColor(18, 21, 30));
    p.setColor(QPalette::WindowText, QColor(235, 240, 250));
    p.setColor(QPalette::Base, QColor(12, 15, 22));
    p.setColor(QPalette::AlternateBase, QColor(20, 24, 34));
    p.setColor(QPalette::Text, QColor(235, 240, 250));
    p.setColor(QPalette::Button, QColor(24, 28, 40));
    p.setColor(QPalette::ButtonText, QColor(235, 240, 250));
    p.setColor(QPalette::ToolTipBase, QColor(32, 36, 48));
    p.setColor(QPalette::ToolTipText, QColor(235, 240, 250));
    p.setColor(QPalette::Highlight, QColor(16, 185, 210));
    p.setColor(QPalette::HighlightedText, QColor(255, 255, 255));
    p.setColor(QPalette::Link, QColor(32, 200, 225));
    p.setColor(QPalette::BrightText, QColor(255, 105, 150));
    app.setPalette(p);

    const QString qss = QString::fromUtf8(R"QSS(
/* Main Window & Global */
QMainWindow { 
    background: palette(window); 
}

* {
    outline: 0;
}

/* Menu Bar - Sleek Modern Look */
QMenuBar { 
    background: transparent; 
    padding: 6px 8px; 
    spacing: 4px;
}
QMenuBar::item { 
    padding: 8px 14px; 
    border-radius: 8px; 
    background: transparent;
    color: palette(window-text);
}
QMenuBar::item:selected { 
    background: rgba(16, 185, 210, 35); 
    color: white;
}
QMenuBar::item:pressed { 
    background: rgba(16, 185, 210, 50); 
}

/* Dropdown Menus - Enhanced with shadows */
QMenu { 
    background: #1a1e2b; 
    border: 1px solid rgba(16, 185, 210, 80); 
    border-radius: 10px; 
    padding: 8px; 
    margin: 4px;
}
QMenu::item { 
    padding: 10px 24px; 
    border-radius: 7px; 
    margin: 2px 4px;
    background: transparent;
}
QMenu::item:selected { 
    background: rgba(16, 185, 210, 45); 
    color: white;
}
QMenu::separator { 
    height: 1px; 
    background: rgba(255, 255, 255, 15); 
    margin: 6px 12px;
}
QMenu::indicator {
    width: 16px;
    height: 16px;
    border-radius: 3px;
    margin-right: 6px;
}
QMenu::indicator:checked {
    background: qlineargradient(x1:0, y1:0, x2:1, y2:1, 
        stop:0 #10b9d2, stop:1 #0ea0b8);
    border: 1px solid #0ea0b8;
}

/* ToolBar - Modern Floating Buttons */
QToolBar { 
    background: transparent; 
    border: 0px; 
    spacing: 8px; 
    padding: 6px;
}
QToolButton { 
    background: qlineargradient(x1:0, y1:0, x2:0, y2:1, 
        stop:0 rgba(255, 255, 255, 12), stop:1 rgba(255, 255, 255, 6)); 
    border: 1px solid rgba(16, 185, 210, 50); 
    border-radius: 10px; 
    padding: 8px 12px; 
    margin: 2px;
    color: palette(button-text);
}
QToolButton:hover { 
    background: qlineargradient(x1:0, y1:0, x2:0, y2:1, 
        stop:0 rgba(16, 185, 210, 20), stop:1 rgba(16, 185, 210, 10)); 
    border: 1px solid rgba(16, 185, 210, 140); 
}
QToolButton:checked { 
    background: qlineargradient(x1:0, y1:0, x2:0, y2:1, 
        stop:0 rgba(16, 185, 210, 45), stop:1 rgba(16, 185, 210, 35)); 
    border: 1px solid rgba(16, 185, 210, 160); 
    color: white;
}
QToolButton:pressed { 
    background: rgba(16, 185, 210, 30); 
}

/* Push Buttons - Elevated Modern Look */
QPushButton { 
    background: qlineargradient(x1:0, y1:0, x2:0, y2:1, 
        stop:0 rgba(255, 255, 255, 12), stop:1 rgba(255, 255, 255, 6)); 
    border: 1px solid rgba(16, 185, 210, 60); 
    border-radius: 10px; 
    padding: 9px 16px; 
    color: palette(button-text);
    font-weight: 500;
}
QPushButton:hover { 
    background: qlineargradient(x1:0, y1:0, x2:0, y2:1, 
        stop:0 rgba(16, 185, 210, 20), stop:1 rgba(16, 185, 210, 12)); 
    border: 1px solid rgba(16, 185, 210, 150); 
}
QPushButton:pressed { 
    background: rgba(16, 185, 210, 35); 
}
QPushButton:disabled { 
    background: rgba(255, 255, 255, 4); 
    border: 1px solid rgba(255, 255, 255, 15); 
    color: rgba(235, 240, 250, 100);
}
QPushButton:default { 
    border: 2px solid rgba(16, 185, 210, 120);
}

/* Input Fields - Enhanced Focus States */
QLineEdit, QTextEdit, QPlainTextEdit {
    background: rgba(12, 15, 22, 180);
    border: 1px solid rgba(255, 255, 255, 25);
    border-radius: 8px;
    padding: 8px 12px;
    color: palette(text);
    selection-background-color: rgba(16, 185, 210, 80);
}
QLineEdit:focus, QTextEdit:focus, QPlainTextEdit:focus {
    border: 2px solid rgba(16, 185, 210, 140);
    background: rgba(12, 15, 22, 220);
}
QLineEdit:disabled, QTextEdit:disabled {
    background: rgba(255, 255, 255, 6);
    color: rgba(235, 240, 250, 100);
}

/* Spin Boxes - Clean Modern Look */
QSpinBox, QDoubleSpinBox {
    background: rgba(12, 15, 22, 180);
    border: 1px solid rgba(255, 255, 255, 25);
    border-radius: 8px;
    padding: 6px 8px;
    color: palette(text);
}
QSpinBox:focus, QDoubleSpinBox:focus {
    border: 2px solid rgba(16, 185, 210, 140);
}
QSpinBox::up-button, QDoubleSpinBox::up-button {
    subcontrol-origin: border;
    subcontrol-position: top right;
    border-left: 1px solid rgba(255, 255, 255, 20);
    border-top-right-radius: 7px;
    width: 20px;
    background: rgba(255, 255, 255, 8);
}
QSpinBox::up-button:hover, QDoubleSpinBox::up-button:hover {
    background: rgba(16, 185, 210, 25);
}
QSpinBox::down-button, QDoubleSpinBox::down-button {
    subcontrol-origin: border;
    subcontrol-position: bottom right;
    border-left: 1px solid rgba(255, 255, 255, 20);
    border-bottom-right-radius: 7px;
    width: 20px;
    background: rgba(255, 255, 255, 8);
}
QSpinBox::down-button:hover, QDoubleSpinBox::down-button:hover {
    background: rgba(16, 185, 210, 25);
}

/* Combo Boxes - Refined Dropdown */
QComboBox {
    background: rgba(12, 15, 22, 180);
    border: 1px solid rgba(255, 255, 255, 25);
    border-radius: 8px;
    padding: 7px 12px;
    color: palette(text);
}
QComboBox:focus {
    border: 2px solid rgba(16, 185, 210, 140);
}
QComboBox::drop-down {
    border: none;
    border-top-right-radius: 7px;
    border-bottom-right-radius: 7px;
    width: 30px;
    background: rgba(255, 255, 255, 8);
}
QComboBox::down-arrow {
    image: none;
    border-left: 5px solid transparent;
    border-right: 5px solid transparent;
    border-top: 6px solid palette(text);
    margin-right: 8px;
}
QComboBox QAbstractItemView {
    background: #1a1e2b;
    border: 1px solid rgba(16, 185, 210, 80);
    border-radius: 8px;
    padding: 4px;
    selection-background-color: rgba(16, 185, 210, 45);
    selection-color: white;
}

/* Sliders - Modern Gradient Track */
QSlider::groove:horizontal {
    border: 1px solid rgba(255, 255, 255, 20);
    background: rgba(12, 15, 22, 180);
    height: 10px;
    border-radius: 5px;
}
QSlider::sub-page:horizontal {
    background: qlineargradient(x1:0, y1:0, x2:1, y2:0, 
        stop:0 #10b9d2, stop:1 #0da8c0);
    border: 1px solid #0da8c0;
    height: 10px;
    border-radius: 5px;
}
QSlider::add-page:horizontal {
    background: rgba(255, 255, 255, 12);
    border: 1px solid rgba(255, 255, 255, 20);
    height: 10px;
    border-radius: 5px;
}
QSlider::handle:horizontal {
    background: qlineargradient(x1:0, y1:0, x2:1, y2:1, 
        stop:0 #ffffff, stop:1 #e0e5f0);
    border: 2px solid #10b9d2;
    width: 18px;
    height: 18px;
    margin: -5px 0;
    border-radius: 9px;
}
QSlider::handle:horizontal:hover {
    background: white;
    border: 2px solid #20c9e2;
}

/* Vertical Sliders */
QSlider::groove:vertical {
    border: 1px solid rgba(255, 255, 255, 20);
    background: rgba(12, 15, 22, 180);
    width: 10px;
    border-radius: 5px;
}
QSlider::sub-page:vertical {
    background: qlineargradient(x1:0, y1:1, x2:0, y2:0, 
        stop:0 #10b9d2, stop:1 #0da8c0);
    border: 1px solid #0da8c0;
    width: 10px;
    border-radius: 5px;
}
QSlider::add-page:vertical {
    background: rgba(255, 255, 255, 12);
    border: 1px solid rgba(255, 255, 255, 20);
    width: 10px;
    border-radius: 5px;
}
QSlider::handle:vertical {
    background: qlineargradient(x1:0, y1:0, x2:1, y2:1, 
        stop:0 #ffffff, stop:1 #e0e5f0);
    border: 2px solid #10b9d2;
    width: 18px;
    height: 18px;
    margin: 0 -5px;
    border-radius: 9px;
}
QSlider::handle:vertical:hover {
    background: white;
    border: 2px solid #20c9e2;
}

/* Check Boxes - Modern Toggle Look */
QCheckBox {
    spacing: 8px;
    color: palette(window-text);
}
QCheckBox::indicator {
    width: 20px;
    height: 20px;
    border-radius: 5px;
    border: 2px solid rgba(255, 255, 255, 30);
    background: rgba(12, 15, 22, 180);
}
QCheckBox::indicator:hover {
    border: 2px solid rgba(16, 185, 210, 100);
}
QCheckBox::indicator:checked {
    background: qlineargradient(x1:0, y1:0, x2:1, y2:1, 
        stop:0 #10b9d2, stop:1 #0da8c0);
    border: 2px solid #0da8c0;
}

/* Radio Buttons - Clean Circular */
QRadioButton {
    spacing: 8px;
    color: palette(window-text);
}
QRadioButton::indicator {
    width: 20px;
    height: 20px;
    border-radius: 10px;
    border: 2px solid rgba(255, 255, 255, 30);
    background: rgba(12, 15, 22, 180);
}
QRadioButton::indicator:hover {
    border: 2px solid rgba(16, 185, 210, 100);
}
QRadioButton::indicator:checked {
    background: qradial-gradient(cx:0.5, cy:0.5, radius:0.5, 
        fx:0.5, fy:0.5, stop:0 #10b9d2, stop:0.6 #10b9d2, stop:0.7 transparent);
    border: 2px solid #10b9d2;
}

/* Group Boxes - Card-like Design */
QGroupBox {
    background: rgba(255, 255, 255, 5);
    border: 1px solid rgba(255, 255, 255, 20);
    border-radius: 10px;
    margin-top: 16px;
    padding-top: 20px;
    font-weight: 600;
    color: palette(window-text);
}
QGroupBox::title {
    subcontrol-origin: margin;
    subcontrol-position: top left;
    left: 16px;
    padding: 4px 10px;
    background: rgba(16, 185, 210, 20);
    border: 1px solid rgba(16, 185, 210, 80);
    border-radius: 6px;
    color: white;
}

/* Tab Widget - Modern Tabs */
QTabWidget::pane {
    border: 1px solid rgba(255, 255, 255, 20);
    border-radius: 10px;
    background: rgba(255, 255, 255, 5);
    top: -1px;
}
QTabBar::tab {
    background: rgba(255, 255, 255, 8);
    border: 1px solid rgba(255, 255, 255, 20);
    border-bottom: none;
    border-top-left-radius: 8px;
    border-top-right-radius: 8px;
    padding: 10px 20px;
    margin-right: 4px;
    color: palette(window-text);
}
QTabBar::tab:selected {
    background: qlineargradient(x1:0, y1:0, x2:0, y2:1, 
        stop:0 rgba(16, 185, 210, 30), stop:1 rgba(16, 185, 210, 20));
    border: 1px solid rgba(16, 185, 210, 100);
    border-bottom: none;
    color: white;
}
QTabBar::tab:hover {
    background: rgba(16, 185, 210, 15);
}

/* Scrollbars - Sleek Minimal Design */
QScrollBar:horizontal {
    background: rgba(255, 255, 255, 5);
    height: 14px;
    border-radius: 7px;
    margin: 0px;
}
QScrollBar::handle:horizontal {
    background: rgba(16, 185, 210, 60);
    min-width: 30px;
    border-radius: 7px;
}
QScrollBar::handle:horizontal:hover {
    background: rgba(16, 185, 210, 90);
}
QScrollBar::add-line:horizontal, QScrollBar::sub-line:horizontal {
    width: 0px;
}

QScrollBar:vertical {
    background: rgba(255, 255, 255, 5);
    width: 14px;
    border-radius: 7px;
    margin: 0px;
}
QScrollBar::handle:vertical {
    background: rgba(16, 185, 210, 60);
    min-height: 30px;
    border-radius: 7px;
}
QScrollBar::handle:vertical:hover {
    background: rgba(16, 185, 210, 90);
}
QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical {
    height: 0px;
}

/* Tables & Lists - Clean Grid Design */
QTableWidget, QTableView, QListWidget, QListView, QTreeWidget, QTreeView {
    background: rgba(12, 15, 22, 180);
    alternate-background-color: rgba(255, 255, 255, 6);
    border: 1px solid rgba(255, 255, 255, 20);
    border-radius: 10px;
    gridline-color: rgba(255, 255, 255, 15);
    selection-background-color: rgba(16, 185, 210, 45);
    selection-color: white;
}
QTableWidget::item:hover, QListWidget::item:hover, QTreeView::item:hover {
    background: rgba(16, 185, 210, 20);
}
QHeaderView::section {
    background: qlineargradient(x1:0, y1:0, x2:0, y2:1, 
        stop:0 rgba(255, 255, 255, 15), stop:1 rgba(255, 255, 255, 8));
    border: none;
    border-right: 1px solid rgba(255, 255, 255, 15);
    border-bottom: 1px solid rgba(255, 255, 255, 20);
    padding: 8px 12px;
    color: palette(window-text);
    font-weight: 600;
}
QHeaderView::section:hover {
    background: rgba(16, 185, 210, 20);
}

/* Dock Widgets - Modern Floating Panels */
QDockWidget {
    border: 1px solid rgba(255, 255, 255, 20);
    border-radius: 10px;
    titlebar-close-icon: none;
    titlebar-normal-icon: none;
}
QDockWidget::title {
    background: qlineargradient(x1:0, y1:0, x2:0, y2:1, 
        stop:0 rgba(16, 185, 210, 25), stop:1 rgba(16, 185, 210, 15));
    border: 1px solid rgba(16, 185, 210, 60);
    border-top-left-radius: 10px;
    border-top-right-radius: 10px;
    padding: 8px 12px;
    color: white;
    font-weight: 600;
}
QDockWidget::close-button, QDockWidget::float-button {
    background: rgba(255, 255, 255, 15);
    border: 1px solid rgba(255, 255, 255, 30);
    border-radius: 5px;
    padding: 3px;
}
QDockWidget::close-button:hover, QDockWidget::float-button:hover {
    background: rgba(255, 90, 140, 60);
}

/* Progress Bars - Animated Gradient */
QProgressBar {
    background: rgba(12, 15, 22, 180);
    border: 1px solid rgba(255, 255, 255, 20);
    border-radius: 8px;
    text-align: center;
    color: white;
    height: 22px;
}
QProgressBar::chunk {
    background: qlineargradient(x1:0, y1:0, x2:1, y2:0, 
        stop:0 #10b9d2, stop:1 #0da8c0);
    border-radius: 7px;
}

/* Tooltips - Enhanced with Shadow Effect */
QToolTip {
    background: #252a38;
    border: 1px solid rgba(16, 185, 210, 100);
    border-radius: 8px;
    padding: 8px 12px;
    color: white;
    font-size: 13px;
}

/* Status Bar - Subtle Bottom Bar */
QStatusBar {
    background: rgba(255, 255, 255, 5);
    border-top: 1px solid rgba(255, 255, 255, 20);
    color: palette(window-text);
}
QStatusBar::item {
    border: none;
}

/* Splitters - Clean Dividers */
QSplitter::handle {
    background: rgba(16, 185, 210, 30);
}
QSplitter::handle:hover {
    background: rgba(16, 185, 210, 60);
}
QSplitter::handle:horizontal {
    width: 2px;
}
QSplitter::handle:vertical {
    height: 2px;
}

/* Dialog Buttons - Standard Layout */
QDialogButtonBox {
    dialogbuttonbox-buttons-have-icons: 0;
}
QDialogButtonBox QPushButton {
    min-width: 80px;
}
)QSS");

    app.setStyleSheet(qss);
}

)")QSS");

    app.setStyleSheet(qss);
}
