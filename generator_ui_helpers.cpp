// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "generator_ui_helpers.h"
#include <QVBoxLayout>
#include <QScrollArea>
#include <QWidget>
#include <QFormLayout>
#include <QDialog>

namespace generator_ui_helpers {

QFormLayout *createScrollableGeneratorForm(QDialog &dlg, QVBoxLayout **outOuterLayout) {
    auto *outer = new QVBoxLayout(&dlg);
    auto *scroll = new QScrollArea(&dlg);
    scroll->setWidgetResizable(true);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    auto *content = new QWidget(scroll);
    content->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Minimum);
    scroll->setWidget(content);
    outer->addWidget(scroll);
    auto *form = new QFormLayout(content);
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    if (outOuterLayout) {
        *outOuterLayout = outer;
    }
    return form;
}

QFormLayout *createEnhancedGeneratorForm(QDialog &dlg, QVBoxLayout **outOuterLayout) {
    dlg.setStyleSheet(R"(
        QDialog {
            background: qlineargradient(x1:0, y1:0, x2:0, y2:1, 
                stop:0 #1a1e2b, stop:1 #14161f);
            color: #ebf0fa;
        }
        QGroupBox {
            font-weight: 600;
            font-size: 14px;
            border: 2px solid rgba(16, 185, 210, 40);
            border-radius: 10px;
            margin-top: 18px;
            padding-top: 16px;
            background: rgba(255, 255, 255, 6);
            color: #ebf0fa;
        }
        QGroupBox::title {
            subcontrol-origin: margin;
            left: 14px;
            padding: 6px 12px;
            background: qlineargradient(x1:0, y1:0, x2:1, y2:0, 
                stop:0 rgba(16, 185, 210, 30), stop:1 rgba(16, 185, 210, 20));
            border: 1px solid rgba(16, 185, 210, 80);
            border-radius: 6px;
            color: white;
        }
        QLabel { 
            color: #d5dce8; 
            font-size: 13px; 
            padding: 2px;
        }
        QSpinBox, QDoubleSpinBox, QComboBox, QLineEdit {
            border: 1px solid rgba(255, 255, 255, 25);
            border-radius: 8px;
            padding: 8px 14px;
            font-size: 13px;
            background: rgba(12, 15, 22, 180);
            color: #ebf0fa;
            selection-background-color: rgba(16, 185, 210, 80);
        }
        QSpinBox:focus, QDoubleSpinBox:focus, QComboBox:focus, QLineEdit:focus {
            border: 2px solid rgba(16, 185, 210, 140);
            background: rgba(12, 15, 22, 220);
        }
        QSpinBox:hover, QDoubleSpinBox:hover, QComboBox:hover, QLineEdit:hover {
            border-color: rgba(16, 185, 210, 80);
        }
        QComboBox::drop-down { 
            border: none; 
            border-top-right-radius: 7px;
            border-bottom-right-radius: 7px;
            width: 30px;
            background: rgba(255, 255, 255, 10); 
        }
        QComboBox::drop-down:hover {
            background: rgba(16, 185, 210, 25);
        }
        QComboBox::down-arrow { 
            image: none;
            border-left: 5px solid transparent; 
            border-right: 5px solid transparent; 
            border-top: 6px solid #d5dce8; 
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
        QCheckBox {
            spacing: 8px;
            color: #ebf0fa;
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
        QPushButton {
            background: qlineargradient(x1:0, y1:0, x2:0, y2:1, 
                stop:0 rgba(255, 255, 255, 12), stop:1 rgba(255, 255, 255, 6));
            border: 1px solid rgba(16, 185, 210, 60);
            border-radius: 10px;
            padding: 10px 18px;
            color: #ebf0fa;
            font-weight: 500;
            font-size: 13px;
        }
        QPushButton:hover {
            background: qlineargradient(x1:0, y1:0, x2:0, y2:1, 
                stop:0 rgba(16, 185, 210, 20), stop:1 rgba(16, 185, 210, 12));
            border: 1px solid rgba(16, 185, 210, 150);
        }
        QPushButton:pressed {
            background: rgba(16, 185, 210, 35);
        }
        QScrollArea {
            border: none;
            background: transparent;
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
    )");

    auto *outer = new QVBoxLayout(&dlg);
    outer->setContentsMargins(12, 12, 12, 12);
    outer->setSpacing(10);
    auto *scroll = new QScrollArea(&dlg);
    scroll->setWidgetResizable(true);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    auto *content = new QWidget(scroll);
    content->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Minimum);
    scroll->setWidget(content);
    outer->addWidget(scroll);
    auto *form = new QFormLayout(content);
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    form->setSpacing(12);
    form->setContentsMargins(8, 8, 8, 8);
    if (outOuterLayout) {
        *outOuterLayout = outer;
    }
    return form;
}

} // namespace generator_ui_helpers
