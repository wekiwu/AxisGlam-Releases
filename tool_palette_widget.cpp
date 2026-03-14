// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "tool_palette_widget.h"
#include "tool_icon_for.h"
#include <QtWidgets/QPushButton>
#include <QtWidgets/QToolButton>
#include <QtWidgets/QVBoxLayout>
#include <QtWidgets/QLabel>
#include <QtGui/QIcon>

ToolPaletteWidget::ToolPaletteWidget(QWidget *parent)
	: QWidget(parent)
{
	setupUi();
}

void ToolPaletteWidget::setupUi() {
	layout_ = new QVBoxLayout(this);
	layout_->setContentsMargins(4, 4, 4, 4);
	layout_->setSpacing(2);

	toolButtonGroup_ = new QButtonGroup(this);
	toolButtonGroup_->setExclusive(true);

	// Add title label
	auto *titleLabel = new QLabel("Tools", this);
	titleLabel->setStyleSheet("QLabel { font-weight: bold; padding: 4px; }");
	layout_->addWidget(titleLabel);

	// Tool index matches SvgView::Tool enum (Select=0, Crop=1, EditNodes=2, Rect=3, Circle=4, Line=5, Pencil=6, BezierPen=7, Text=8, Measure=9)
	
	QToolButton *selectBtn = createToolButton("", "Select", "V", "Selection tool (V) - Click to select objects");
	toolButtons_[0] = selectBtn;
	toolButtonGroup_->addButton(selectBtn, 0);
	layout_->addWidget(selectBtn);

	QToolButton *cropBtn = createToolButton("", "Crop", "", "Crop tool - Resize work area");
	toolButtons_[1] = cropBtn;
	toolButtonGroup_->addButton(cropBtn, 1);
	layout_->addWidget(cropBtn);

	QToolButton *editNodesBtn = createToolButton("", "Edit Nodes", "A", "Node editor (A) - Edit Bezier curves");
	toolButtons_[2] = editNodesBtn;
	toolButtonGroup_->addButton(editNodesBtn, 2);
	layout_->addWidget(editNodesBtn);

	QToolButton *rectBtn = createToolButton("", "Rectangle", "R", "Rectangle tool (R) - Drag to draw");
	toolButtons_[3] = rectBtn;
	toolButtonGroup_->addButton(rectBtn, 3);
	layout_->addWidget(rectBtn);

	QToolButton *circleBtn = createToolButton("", "Circle", "C", "Circle tool (C) - Drag to draw");
	toolButtons_[4] = circleBtn;
	toolButtonGroup_->addButton(circleBtn, 4);
	layout_->addWidget(circleBtn);

	QToolButton *lineBtn = createToolButton("", "Line", "L", "Line tool (L) - Click two points");
	toolButtons_[5] = lineBtn;
	toolButtonGroup_->addButton(lineBtn, 5);
	layout_->addWidget(lineBtn);

	QToolButton *pencilBtn = createToolButton("", "Pencil", "P", "Freehand pencil (P) - Draw freeform paths");
	toolButtons_[6] = pencilBtn;
	toolButtonGroup_->addButton(pencilBtn, 6);
	layout_->addWidget(pencilBtn);

	QToolButton *bezierBtn = createToolButton("", "Bezier Pen", "B", "Bezier pen (B) - Click for points, drag for curves");
	toolButtons_[7] = bezierBtn;
	toolButtonGroup_->addButton(bezierBtn, 7);
	layout_->addWidget(bezierBtn);

	QToolButton *textBtn = createToolButton("", "Text", "T", "Text tool (T) - Click to add text");
	toolButtons_[8] = textBtn;
	toolButtonGroup_->addButton(textBtn, 8);
	layout_->addWidget(textBtn);

	QToolButton *measureBtn = createToolButton("", "Measure", "M", "Measure tool (M) - Click two points for distance");
	toolButtons_[9] = measureBtn;
	toolButtonGroup_->addButton(measureBtn, 9);
	layout_->addWidget(measureBtn);

	// Add a separator
	layout_->addSpacing(12);

	// Add import image button (not part of tool group, but useful action)
	auto *importBtn = new QToolButton(this);
	importBtn->setIcon(toolIconFor("import", palette()));
	importBtn->setText("Import Image");
	importBtn->setToolTip("Import image into new layer (Ctrl+I)");
	importBtn->setCheckable(false);
	importBtn->setMinimumHeight(32);
	importBtn->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
	importBtn->setToolButtonStyle(Qt::ToolButtonIconOnly);
	importBtn->setVisible(true);  // Explicitly set visible
	importBtn->setStyleSheet(R"(
		QToolButton {
			text-align: center;
			padding: 4px;
			border: 1px solid #10b9d2;
			border-radius: 3px;
			background: #1a2a38;
		}
		QToolButton:hover {
			background: #203d50;
			border-color: #40b8ff;
		}
		QToolButton:pressed {
			background: #0f1f2a;
		}
	)");
	importImageButton_ = importBtn;
	layout_->addWidget(importBtn);

	layout_->addStretch();

	// Connect button group signal
	connect(toolButtonGroup_, QOverload<int>::of(&QButtonGroup::idClicked), this, &ToolPaletteWidget::toolSelected);

	// Default to Select tool
	selectBtn->setChecked(true);
}

QToolButton* ToolPaletteWidget::createToolButton(const QString &iconName, const QString &text, const QString &shortcut, const QString &tooltip) {
	auto *btn = new QToolButton(this);
	btn->setText(text);
	btn->setToolTip(tooltip);
	btn->setCheckable(true);
	btn->setMinimumHeight(32);
	btn->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
	btn->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
	
	// Style for better visibility
	btn->setStyleSheet(R"(
		QToolButton {
			text-align: left;
			padding: 4px 8px;
			border: 1px solid #888;
			border-radius: 3px;
			background: #f0f0f0;
		}
		QToolButton:hover {
			background: #e0e0e0;
			border-color: #666;
		}
		QToolButton:checked {
			background: #4a90e2;
			color: white;
			border-color: #3070c0;
			font-weight: bold;
		}
	)");

	return btn;
}

void ToolPaletteWidget::setActiveTool(int toolIndex) {
	if (toolButtons_.contains(toolIndex)) {
		toolButtons_[toolIndex]->setChecked(true);
	}
}

int ToolPaletteWidget::activeTool() const {
	return toolButtonGroup_->checkedId();
}
