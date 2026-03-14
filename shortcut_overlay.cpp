// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "shortcut_overlay.h"
#include <QtWidgets/QVBoxLayout>
#include <QtWidgets/QHBoxLayout>
#include <QtWidgets/QLabel>
#include <QtWidgets/QPushButton>
#include <QtWidgets/QFrame>
#include <QtWidgets/QScrollArea>
#include <QtGui/QFont>

ShortcutOverlay::ShortcutOverlay(QWidget *parent)
	: QDialog(parent)
{
	setWindowTitle("Keyboard Shortcuts");
	setMinimumSize(700, 600);
	setupUi();
}

void ShortcutOverlay::setupUi() {
	auto *mainLayout = new QVBoxLayout(this);
	mainLayout->setContentsMargins(0, 0, 0, 0);

	// Create scroll area
	auto *scrollArea = new QScrollArea(this);
	scrollArea->setWidgetResizable(true);
	scrollArea->setFrameShape(QFrame::NoFrame);

	auto *contentWidget = new QWidget();
	auto *contentLayout = new QVBoxLayout(contentWidget);
	contentLayout->setContentsMargins(24, 24, 24, 24);
	contentLayout->setSpacing(20);

	// Title
	auto *titleLabel = new QLabel("Keyboard Shortcuts", this);
	QFont titleFont = titleLabel->font();
	titleFont.setPointSize(16);
	titleFont.setBold(true);
	titleLabel->setFont(titleFont);
	contentLayout->addWidget(titleLabel);

	// File Operations
	addSection(contentWidget, contentLayout, "File Operations");
	addShortcut(contentWidget, contentLayout, "Ctrl+N", "Create new document");
	addShortcut(contentWidget, contentLayout, "Ctrl+O", "Open SVG file");
	addShortcut(contentWidget, contentLayout, "Ctrl+S", "Save current document");
	addShortcut(contentWidget, contentLayout, "Ctrl+Shift+S", "Save as new file");
	addShortcut(contentWidget, contentLayout, "Ctrl+E", "Export G-code");

	// Edit Operations
	addSection(contentWidget, contentLayout, "Edit Operations");
	addShortcut(contentWidget, contentLayout, "Ctrl+Z", "Undo last action");
	addShortcut(contentWidget, contentLayout, "Ctrl+Y / Ctrl+Shift+Z", "Redo action");
	addShortcut(contentWidget, contentLayout, "Ctrl+A", "Select all objects");
	addShortcut(contentWidget, contentLayout, "Delete / Backspace", "Delete selected objects");
	addShortcut(contentWidget, contentLayout, "Ctrl+X", "Cut to clipboard");
	addShortcut(contentWidget, contentLayout, "Ctrl+C", "Copy to clipboard");
	addShortcut(contentWidget, contentLayout, "Ctrl+V", "Paste from clipboard");
	addShortcut(contentWidget, contentLayout, "Ctrl+D", "Duplicate selection");

	// Drawing Tools
	addSection(contentWidget, contentLayout, "Drawing Tools");
	addShortcut(contentWidget, contentLayout, "V", "Select tool");
	addShortcut(contentWidget, contentLayout, "A", "Edit nodes tool");
	addShortcut(contentWidget, contentLayout, "R", "Rectangle tool");
	addShortcut(contentWidget, contentLayout, "C", "Circle tool");
	addShortcut(contentWidget, contentLayout, "L", "Line tool");
	addShortcut(contentWidget, contentLayout, "P", "Pencil tool");
	addShortcut(contentWidget, contentLayout, "B", "Bezier pen tool");
	addShortcut(contentWidget, contentLayout, "T", "Text tool");
	addShortcut(contentWidget, contentLayout, "M", "Measure tool");

	// View Controls
	addSection(contentWidget, contentLayout, "View Controls");
	addShortcut(contentWidget, contentLayout, "Ctrl++", "Zoom in");
	addShortcut(contentWidget, contentLayout, "Ctrl+-", "Zoom out");
	addShortcut(contentWidget, contentLayout, "Ctrl+0", "Reset zoom to 100%");
	addShortcut(contentWidget, contentLayout, "Ctrl+Shift+F", "Fit to view");
	addShortcut(contentWidget, contentLayout, "Space+Drag", "Pan view");
	addShortcut(contentWidget, contentLayout, "Mouse Wheel", "Zoom in/out");

	// Transform Operations
	addSection(contentWidget, contentLayout, "Transform Operations");
	addShortcut(contentWidget, contentLayout, "Ctrl+R", "Resize selection");
	addShortcut(contentWidget, contentLayout, "Ctrl+Shift+R", "Rotate selection");
	addShortcut(contentWidget, contentLayout, "Ctrl+H", "Flip horizontal");
	addShortcut(contentWidget, contentLayout, "Ctrl+Shift+V", "Flip vertical");
	addShortcut(contentWidget, contentLayout, "Ctrl+G", "Group selection");
	addShortcut(contentWidget, contentLayout, "Ctrl+U", "Ungroup selection");

	// Arrangement
	addSection(contentWidget, contentLayout, "Arrangement");
	addShortcut(contentWidget, contentLayout, "PgUp", "Bring forward");
	addShortcut(contentWidget, contentLayout, "PgDn", "Send backward");
	addShortcut(contentWidget, contentLayout, "Home", "Bring to front");
	addShortcut(contentWidget, contentLayout, "End", "Send to back");

	// Framing Operations
	addSection(contentWidget, contentLayout, "Framing Operations");
	addShortcut(contentWidget, contentLayout, "F7", "Frame selection (enter/repeat framing mode)");
	addShortcut(contentWidget, contentLayout, "F8", "Frame all (entire job bounds)");
	addShortcut(contentWidget, contentLayout, "F9", "Frame outlines (actual shape paths)");
	addShortcut(contentWidget, contentLayout, "Esc", "Exit framing mode");

	// Other
	addSection(contentWidget, contentLayout, "Other");
	addShortcut(contentWidget, contentLayout, "?", "Show this help dialog");
	addShortcut(contentWidget, contentLayout, "Esc", "Cancel current operation");
	addShortcut(contentWidget, contentLayout, "F11", "Toggle fullscreen");

	contentLayout->addStretch();

	scrollArea->setWidget(contentWidget);
	mainLayout->addWidget(scrollArea);

	// Close button
	auto *buttonLayout = new QHBoxLayout();
	buttonLayout->setContentsMargins(24, 12, 24, 12);
	buttonLayout->addStretch();
	auto *closeBtn = new QPushButton("Close", this);
	closeBtn->setDefault(true);
	connect(closeBtn, &QPushButton::clicked, this, &QDialog::accept);
	buttonLayout->addWidget(closeBtn);
	mainLayout->addLayout(buttonLayout);
}

void ShortcutOverlay::addSection(QWidget *parent, QVBoxLayout *layout, const QString &title) {
	auto *sectionLabel = new QLabel(title, parent);
	QFont sectionFont = sectionLabel->font();
	sectionFont.setPointSize(11);
	sectionFont.setBold(true);
	sectionLabel->setFont(sectionFont);
	sectionLabel->setStyleSheet("QLabel { color: #4a90e2; margin-top: 8px; }");
	layout->addWidget(sectionLabel);
}

void ShortcutOverlay::addShortcut(QWidget *parent, QVBoxLayout *layout, const QString &keys, const QString &description) {
	auto *row = new QHBoxLayout();
	row->setSpacing(16);

	auto *keysLabel = new QLabel(keys, parent);
	keysLabel->setStyleSheet("QLabel { background: #f0f0f0; border: 1px solid #ccc; border-radius: 3px; padding: 4px 8px; font-family: monospace; min-width: 150px; }");
	keysLabel->setFixedWidth(180);
	row->addWidget(keysLabel);

	auto *descLabel = new QLabel(description, parent);
	descLabel->setWordWrap(true);
	row->addWidget(descLabel, 1);

	layout->addLayout(row);
}
