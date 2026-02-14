#include "ai_tools_compartment.h"
#include <QVBoxLayout>
#include <QLabel>

AiToolsCompartment::AiToolsCompartment(QWidget *parent)
	: CanvasCompartment(parent) {
	createContent();
	setCompartmentStyle("AI TOOLS", QColor(160, 80, 255), 220, 320);  // Purple accent for AI theme
}

void AiToolsCompartment::createContent() {
	auto *layout = contentLayout();
	
	// Description
	auto *descLabel = new QLabel("AI-powered image enhancements", getContentWidget());
	descLabel->setStyleSheet(
		"QLabel { "
		"  color: rgba(200, 180, 240, 0.7); "
		"  font-size: 9px; "
		"  background: transparent; "
		"  border: none; "
		"  padding: 2px; "
		"}");
	descLabel->setWordWrap(true);
	layout->addWidget(descLabel);
	
	layout->addSpacing(8);
	
	// === Remove Background Button ===
	removeBgButton_ = new QPushButton("Remove Background", getContentWidget());
	removeBgButton_->setStyleSheet(
		"QPushButton { "
		"  color: rgba(220, 190, 255, 0.95); "
		"  background: rgba(160, 80, 255, 0.15); "
		"  border: 1px solid rgba(160, 80, 255, 0.35); "
		"  border-radius: 6px; "
		"  padding: 12px; "
		"  font-size: 11px; "
		"  font-weight: 600; "
		"  text-align: left; "
		"} "
		"QPushButton:hover { "
		"  background: rgba(160, 80, 255, 0.25); "
		"  border: 1px solid rgba(160, 80, 255, 0.55); "
		"  color: #fff; "
		"} "
		"QPushButton:pressed { "
		"  background: rgba(160, 80, 255, 0.35); "
		"}");
	removeBgButton_->setCursor(Qt::PointingHandCursor);
	removeBgButton_->setMinimumHeight(44);
	layout->addWidget(removeBgButton_);
	
	connect(removeBgButton_, &QPushButton::clicked, this, &AiToolsCompartment::removeBackgroundRequested);
	
	layout->addSpacing(6);
	
	// === Upscale 2x Button ===
	upscale2xButton_ = new QPushButton("Upscale 2×", getContentWidget());
	upscale2xButton_->setStyleSheet(
		"QPushButton { "
		"  color: rgba(220, 190, 255, 0.95); "
		"  background: rgba(160, 80, 255, 0.15); "
		"  border: 1px solid rgba(160, 80, 255, 0.35); "
		"  border-radius: 6px; "
		"  padding: 12px; "
		"  font-size: 11px; "
		"  font-weight: 600; "
		"  text-align: left; "
		"} "
		"QPushButton:hover { "
		"  background: rgba(160, 80, 255, 0.25); "
		"  border: 1px solid rgba(160, 80, 255, 0.55); "
		"  color: #fff; "
		"} "
		"QPushButton:pressed { "
		"  background: rgba(160, 80, 255, 0.35); "
		"}");
	upscale2xButton_->setCursor(Qt::PointingHandCursor);
	upscale2xButton_->setMinimumHeight(44);
	layout->addWidget(upscale2xButton_);
	
	connect(upscale2xButton_, &QPushButton::clicked, this, &AiToolsCompartment::upscale2xRequested);
	
	layout->addSpacing(6);
	
	// === Upscale 4x Button ===
	upscale4xButton_ = new QPushButton("Upscale 4×", getContentWidget());
	upscale4xButton_->setStyleSheet(
		"QPushButton { "
		"  color: rgba(220, 190, 255, 0.95); "
		"  background: rgba(160, 80, 255, 0.15); "
		"  border: 1px solid rgba(160, 80, 255, 0.35); "
		"  border-radius: 6px; "
		"  padding: 12px; "
		"  font-size: 11px; "
		"  font-weight: 600; "
		"  text-align: left; "
		"} "
		"QPushButton:hover { "
		"  background: rgba(160, 80, 255, 0.25); "
		"  border: 1px solid rgba(160, 80, 255, 0.55); "
		"  color: #fff; "
		"} "
		"QPushButton:pressed { "
		"  background: rgba(160, 80, 255, 0.35); "
		"}");
	upscale4xButton_->setCursor(Qt::PointingHandCursor);
	upscale4xButton_->setMinimumHeight(44);
	layout->addWidget(upscale4xButton_);
	
	connect(upscale4xButton_, &QPushButton::clicked, this, &AiToolsCompartment::upscale4xRequested);
	
	layout->addSpacing(6);
	
	// === Auto Enhance Button ===
	enhanceButton_ = new QPushButton("Auto Enhance", getContentWidget());
	enhanceButton_->setStyleSheet(
		"QPushButton { "
		"  color: rgba(220, 190, 255, 0.95); "
		"  background: rgba(160, 80, 255, 0.15); "
		"  border: 1px solid rgba(160, 80, 255, 0.35); "
		"  border-radius: 6px; "
		"  padding: 12px; "
		"  font-size: 11px; "
		"  font-weight: 600; "
		"  text-align: left; "
		"} "
		"QPushButton:hover { "
		"  background: rgba(160, 80, 255, 0.25); "
		"  border: 1px solid rgba(160, 80, 255, 0.55); "
		"  color: #fff; "
		"} "
		"QPushButton:pressed { "
		"  background: rgba(160, 80, 255, 0.35); "
		"}");
	enhanceButton_->setCursor(Qt::PointingHandCursor);
	enhanceButton_->setMinimumHeight(44);
	layout->addWidget(enhanceButton_);
	
	connect(enhanceButton_, &QPushButton::clicked, this, &AiToolsCompartment::autoEnhanceRequested);
	
	layout->addStretch();
}
