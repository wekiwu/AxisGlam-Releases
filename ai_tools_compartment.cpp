// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "ai_tools_compartment.h"
#include "ai/ai_tools_panel.h"

#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>

using Op = laserapp::ai::AiToolsPanel::Operation;

// ─── Button style ───────────────────────────────────────────────────────────

static const char *kButtonStyle =
	"QPushButton { "
	"  color: rgba(220, 190, 255, 0.95); "
	"  background: rgba(160, 80, 255, 0.15); "
	"  border: 1px solid rgba(160, 80, 255, 0.35); "
	"  border-radius: 5px; "
	"  padding: 6px 10px; "
	"  font-size: 10px; "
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
	"}";

static const char *kSectionStyle =
	"QLabel { "
	"  color: rgba(200, 180, 240, 0.55); "
	"  font-size: 8px; "
	"  font-weight: 700; "
	"  letter-spacing: 1px; "
	"  background: transparent; "
	"  border: none; "
	"  padding: 0px; "
	"}";

// ─── Helpers ────────────────────────────────────────────────────────────────

static QPushButton *makeButton(const QString &text, Op op, QWidget *parent,
							   AiToolsCompartment *compartment) {
	auto *btn = new QPushButton(text, parent);
	btn->setStyleSheet(QLatin1String(kButtonStyle));
	btn->setCursor(Qt::PointingHandCursor);
	btn->setMinimumHeight(34);
	QObject::connect(btn, &QPushButton::clicked, compartment, [compartment, op]() {
		emit compartment->operationRequested(static_cast<int>(op));
	});
	return btn;
}

static QLabel *makeSectionLabel(const QString &text, QWidget *parent) {
	auto *lbl = new QLabel(text, parent);
	lbl->setStyleSheet(QLatin1String(kSectionStyle));
	return lbl;
}

static QPushButton *makeUtilityButton(const QString &text, QWidget *parent) {
	auto *btn = new QPushButton(text, parent);
	btn->setStyleSheet(QLatin1String(kButtonStyle));
	btn->setCursor(Qt::PointingHandCursor);
	btn->setMinimumHeight(32);
	return btn;
}

// ─── Construction ───────────────────────────────────────────────────────────

AiToolsCompartment::AiToolsCompartment(QWidget *parent)
	: CanvasCompartment(parent) {
	createContent();
	setCompartmentStyle(QStringLiteral("AI TOOLS"), QColor(160, 80, 255), 230, 700);
}

void AiToolsCompartment::setCloudStatusText(const QString &text) {
	if (cloudStatusLabel_) {
		cloudStatusLabel_->setText(text);
	}
}

void AiToolsCompartment::createContent() {
	auto *layout = contentLayout();
	auto *w = getContentWidget();

	// ── Image Enhancement ──
	layout->addWidget(makeSectionLabel(QStringLiteral("IMAGE ENHANCEMENT"), w));
	auto *freeHintLabel = new QLabel(
		QStringLiteral("Free to try: built-in ONNX/CPU tools run first by default.\nCloud AI actions may consume energy tokens."),
		w);
	freeHintLabel->setWordWrap(true);
	freeHintLabel->setStyleSheet(QLatin1String(kSectionStyle));
	layout->addWidget(freeHintLabel);
	layout->addSpacing(2);
	auto *generateBtn = makeUtilityButton(QStringLiteral("Generate Image (Cloud AI)"), w);
	QObject::connect(generateBtn, &QPushButton::clicked, this, [this]() {
		emit generateImageRequested();
	});
	layout->addWidget(generateBtn);
	layout->addWidget(makeButton(QStringLiteral("Remove Background"), Op::BackgroundRemoval, w, this));
	layout->addWidget(makeButton(QStringLiteral("Upscale"),           Op::Upscale,           w, this));
	auto *smartCropBtn = makeUtilityButton(QStringLiteral("Smart Crop (Cloud AI)"), w);
	QObject::connect(smartCropBtn, &QPushButton::clicked, this, [this]() {
		emit smartCropRequested();
	});
	layout->addWidget(smartCropBtn);
	layout->addWidget(makeButton(QStringLiteral("Denoise"),           Op::Denoise,           w, this));
	layout->addWidget(makeButton(QStringLiteral("Colorize"),          Op::Colorize,          w, this));
	layout->addWidget(makeButton(QStringLiteral("Face Enhance"),      Op::FaceEnhance,       w, this));

	layout->addSpacing(6);

	// ── Style & Depth ──
	layout->addWidget(makeSectionLabel(QStringLiteral("STYLE & DEPTH"), w));
	layout->addSpacing(2);
	layout->addWidget(makeButton(QStringLiteral("Style Transfer"), Op::StyleTransfer,    w, this));
	layout->addWidget(makeButton(QStringLiteral("Depth Map"),      Op::DepthEstimation,  w, this));

	layout->addSpacing(6);

	// ── Detection & Analysis ──
	layout->addWidget(makeSectionLabel(QStringLiteral("DETECTION & ANALYSIS"), w));
	layout->addSpacing(2);
	layout->addWidget(makeButton(QStringLiteral("Text Detection (OCR)"),  Op::TextDetection,       w, this));
	layout->addWidget(makeButton(QStringLiteral("Object Detection"),      Op::ObjectDetection,     w, this));
	layout->addWidget(makeButton(QStringLiteral("Segmentation"),          Op::ObjectSegmentation,  w, this));
	layout->addWidget(makeButton(QStringLiteral("Material Classify"),     Op::MaterialClassify,    w, this));

	layout->addSpacing(6);

	// ── Editing ──
	layout->addWidget(makeSectionLabel(QStringLiteral("EDITING"), w));
	layout->addSpacing(2);
	layout->addWidget(makeButton(QStringLiteral("Inpaint"),       Op::Inpaint,   w, this));
	layout->addWidget(makeButton(QStringLiteral("AI Vectorize"),  Op::Vectorize, w, this));

	layout->addSpacing(8);

	// ── SVG AI (Cloud) ──
	layout->addWidget(makeSectionLabel(QStringLiteral("SVG AI (CLOUD)"), w));
	layout->addSpacing(2);
	auto *genSvgBtn = makeUtilityButton(QStringLiteral("Generate SVG from Text"), w);
	QObject::connect(genSvgBtn, &QPushButton::clicked, this, [this]() {
		emit generateSvgRequested();
	});
	layout->addWidget(genSvgBtn);
	auto *editSvgBtn = makeUtilityButton(QStringLiteral("Edit SVG with AI"), w);
	QObject::connect(editSvgBtn, &QPushButton::clicked, this, [this]() {
		emit editSvgRequested();
	});
	layout->addWidget(editSvgBtn);
	auto *styleSvgBtn = makeUtilityButton(QStringLiteral("Style Transfer (SVG)"), w);
	QObject::connect(styleSvgBtn, &QPushButton::clicked, this, [this]() {
		emit styleSvgRequested();
	});
	layout->addWidget(styleSvgBtn);

	layout->addSpacing(8);

	// ── Marketplace ──
	layout->addWidget(makeSectionLabel(QStringLiteral("MARKETPLACE"), w));
	layout->addSpacing(2);
	cloudStatusLabel_ = new QLabel(QStringLiteral("Cloud AI: checking session..."), w);
	cloudStatusLabel_->setWordWrap(true);
	cloudStatusLabel_->setStyleSheet(QLatin1String(kSectionStyle));
	layout->addWidget(cloudStatusLabel_);
	auto *openMarketplaceBtn = makeUtilityButton(QStringLiteral("Open Asset Marketplace"), w);
	auto *refreshMarketplaceBtn = makeUtilityButton(QStringLiteral("Refresh Marketplace Catalog"), w);
	QObject::connect(openMarketplaceBtn, &QPushButton::clicked, this, [this]() {
		emit marketplaceOpenRequested();
	});
	QObject::connect(refreshMarketplaceBtn, &QPushButton::clicked, this, [this]() {
		emit marketplaceRefreshRequested();
	});
	layout->addWidget(openMarketplaceBtn);
	layout->addWidget(refreshMarketplaceBtn);

	layout->addStretch();
}
