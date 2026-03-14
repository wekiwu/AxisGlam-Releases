// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "welcome_dialog.h"
#include <QtWidgets/QVBoxLayout>
#include <QtWidgets/QHBoxLayout>
#include <QtWidgets/QLabel>
#include <QtWidgets/QPushButton>
#include <QtWidgets/QFrame>
#include <QtGui/QFont>
#include <QtCore/QFile>

WelcomeDialog::WelcomeDialog(QWidget *parent)
	: QDialog(parent)
{
	setWindowTitle("Welcome to AxisGlam");
	setupUi();
}

void WelcomeDialog::setupUi() {
	auto *mainLayout = new QVBoxLayout(this);
	mainLayout->setSpacing(16);
	mainLayout->setContentsMargins(24, 24, 24, 24);

	// Title
	auto *titleLabel = new QLabel("Welcome to AxisGlam", this);
	QFont titleFont = titleLabel->font();
	titleFont.setPointSize(16);
	titleFont.setBold(true);
	titleLabel->setFont(titleFont);
	titleLabel->setAlignment(Qt::AlignCenter);
	mainLayout->addWidget(titleLabel);

	// Subtitle
	auto *subtitleLabel = new QLabel("Comprehensive laser cutting design software", this);
	subtitleLabel->setAlignment(Qt::AlignCenter);
	subtitleLabel->setStyleSheet("QLabel { color: #666; }");
	mainLayout->addWidget(subtitleLabel);

	mainLayout->addSpacing(10);

	// What would you like to do?
	auto *promptLabel = new QLabel("What would you like to do?", this);
	QFont promptFont = promptLabel->font();
	promptFont.setBold(true);
	promptLabel->setFont(promptFont);
	mainLayout->addWidget(promptLabel);

	// Option 1: Create New Design
	{
		auto *optionFrame = new QFrame(this);
		optionFrame->setFrameShape(QFrame::StyledPanel);
		optionFrame->setStyleSheet("QFrame { border: 1px solid #ccc; border-radius: 4px; padding: 8px; background: #f9f9f9; } QFrame:hover { background: #f0f0f0; }");
		auto *layout = new QVBoxLayout(optionFrame);
		layout->setContentsMargins(12, 12, 12, 12);
		
		auto *btn = new QPushButton("🎨 Create New Design from Scratch", this);
		btn->setStyleSheet("QPushButton { text-align: left; font-size: 11pt; border: none; background: none; } QPushButton:hover { color: #4a90e2; }");
		btn->setFlat(true);
		connect(btn, &QPushButton::clicked, this, [this]() { onChoiceMade(UserChoice::CreateNew); });
		layout->addWidget(btn);
		
		auto *desc = new QLabel("Start with a blank canvas and use drawing tools (Rectangle, Circle, Line, Pencil, Bezier Pen, Text)", this);
		desc->setWordWrap(true);
		desc->setStyleSheet("QLabel { color: #666; font-size: 9pt; }");
		layout->addWidget(desc);
		
		mainLayout->addWidget(optionFrame);
	}

	// Option 2: Import Existing File
	{
		auto *optionFrame = new QFrame(this);
		optionFrame->setFrameShape(QFrame::StyledPanel);
		optionFrame->setStyleSheet("QFrame { border: 1px solid #ccc; border-radius: 4px; padding: 8px; background: #f9f9f9; } QFrame:hover { background: #f0f0f0; }");
		auto *layout = new QVBoxLayout(optionFrame);
		layout->setContentsMargins(12, 12, 12, 12);
		
		auto *btn = new QPushButton("📁 Import Existing Design", this);
		btn->setStyleSheet("QPushButton { text-align: left; font-size: 11pt; border: none; background: none; } QPushButton:hover { color: #4a90e2; }");
		btn->setFlat(true);
		connect(btn, &QPushButton::clicked, this, [this]() { onChoiceMade(UserChoice::ImportFile); });
		layout->addWidget(btn);
		
		auto *desc = new QLabel("Open SVG, XCS (xTool), DXF (AutoCAD), LightBurn, STL/OBJ (3D models), or images", this);
		desc->setWordWrap(true);
		desc->setStyleSheet("QLabel { color: #666; font-size: 9pt; }");
		layout->addWidget(desc);
		
		mainLayout->addWidget(optionFrame);
	}

	// Option 3: Configure Machine
	{
		auto *optionFrame = new QFrame(this);
		optionFrame->setFrameShape(QFrame::StyledPanel);
		optionFrame->setStyleSheet("QFrame { border: 1px solid #ccc; border-radius: 4px; padding: 8px; background: #f9f9f9; } QFrame:hover { background: #f0f0f0; }");
		auto *layout = new QVBoxLayout(optionFrame);
		layout->setContentsMargins(12, 12, 12, 12);
		
		auto *btn = new QPushButton("⚙️ Configure My Laser Machine", this);
		btn->setStyleSheet("QPushButton { text-align: left; font-size: 11pt; border: none; background: none; } QPushButton:hover { color: #4a90e2; }");
		btn->setFlat(true);
		connect(btn, &QPushButton::clicked, this, [this]() { onChoiceMade(UserChoice::ConfigureMachine); });
		layout->addWidget(btn);
		
		auto *desc = new QLabel("Set up machine profile (GRBL, xTool, generic), work area size, and connection settings", this);
		desc->setWordWrap(true);
		desc->setStyleSheet("QLabel { color: #666; font-size: 9pt; }");
		layout->addWidget(desc);
		
		mainLayout->addWidget(optionFrame);
	}

	// Option 4: View Guide
	{
		auto *optionFrame = new QFrame(this);
		optionFrame->setFrameShape(QFrame::StyledPanel);
		optionFrame->setStyleSheet("QFrame { border: 1px solid #ccc; border-radius: 4px; padding: 8px; background: #f9f9f9; } QFrame:hover { background: #f0f0f0; }");
		auto *layout = new QVBoxLayout(optionFrame);
		layout->setContentsMargins(12, 12, 12, 12);
		
		auto *btn = new QPushButton("📖 View User Guide & Keyboard Shortcuts", this);
		btn->setStyleSheet("QPushButton { text-align: left; font-size: 11pt; border: none; background: none; } QPushButton:hover { color: #4a90e2; }");
		btn->setFlat(true);
		connect(btn, &QPushButton::clicked, this, [this]() { onChoiceMade(UserChoice::ViewGuide); });
		layout->addWidget(btn);
		
		auto *desc = new QLabel("Learn about features, workflows, and keyboard shortcuts for efficient laser design", this);
		desc->setWordWrap(true);
		desc->setStyleSheet("QLabel { color: #666; font-size: 9pt; }");
		layout->addWidget(desc);
		
		mainLayout->addWidget(optionFrame);
	}

	mainLayout->addSpacing(10);

	// Checkbox
	dontShowAgainCheck_ = new QCheckBox("Don't show this dialog again", this);
	mainLayout->addWidget(dontShowAgainCheck_);

	// Bottom buttons
	auto *buttonLayout = new QHBoxLayout();
	buttonLayout->addStretch();
	auto *closeBtn = new QPushButton("Close", this);
	connect(closeBtn, &QPushButton::clicked, this, &QDialog::reject);
	buttonLayout->addWidget(closeBtn);
	mainLayout->addLayout(buttonLayout);

	setMinimumWidth(500);
}

void WelcomeDialog::onChoiceMade(UserChoice choice) {
	choice_ = choice;
	accept();
}

bool WelcomeDialog::shouldShowAgain() const {
	return !dontShowAgainCheck_->isChecked();
}
