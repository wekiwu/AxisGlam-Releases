// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "ai_tools_compartment.h"
#include "ai/ai_tools_panel.h"

#include <QGridLayout>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>

using Op = laserapp::ai::AiToolsPanel::Operation;

// ─── Styles ─────────────────────────────────────────────────────────────────

static const char *kLocalButtonStyle =
	"QPushButton { "
	"  color: rgba(220, 190, 255, 0.95); "
	"  background: rgba(160, 80, 255, 0.12); "
	"  border: 1px solid rgba(160, 80, 255, 0.30); "
	"  border-radius: 4px; "
	"  padding: 3px 2px; "
	"  font-size: 10px; "
	"  font-weight: 600; "
	"} "
	"QPushButton:hover { "
	"  background: rgba(160, 80, 255, 0.22); "
	"  border: 1px solid rgba(160, 80, 255, 0.55); "
	"  color: #fff; "
	"} "
	"QPushButton:pressed { "
	"  background: rgba(160, 80, 255, 0.32); "
	"} "
	"QPushButton:disabled { "
	"  color: rgba(160, 140, 190, 0.35); "
	"  background: rgba(60, 40, 80, 0.10); "
	"  border: 1px solid rgba(100, 70, 140, 0.15); "
	"}";

static const char *kCloudButtonStyle =
	"QPushButton { "
	"  color: rgba(180, 210, 255, 0.90); "
	"  background: rgba(60, 140, 255, 0.10); "
	"  border: 1px solid rgba(60, 140, 255, 0.25); "
	"  border-radius: 4px; "
	"  padding: 3px 2px; "
	"  font-size: 10px; "
	"  font-weight: 600; "
	"} "
	"QPushButton:hover { "
	"  background: rgba(60, 140, 255, 0.20); "
	"  border: 1px solid rgba(60, 140, 255, 0.50); "
	"  color: #fff; "
	"} "
	"QPushButton:pressed { "
	"  background: rgba(60, 140, 255, 0.30); "
	"}";

static const char *kSectionStyle =
	"QLabel { "
	"  color: rgba(200, 180, 240, 0.60); "
	"  font-size: 9px; "
	"  font-weight: 700; "
	"  letter-spacing: 1px; "
	"  background: transparent; "
	"  border: none; "
	"  padding: 0px; "
	"}";

static const char *kHintStyle =
	"QLabel { "
	"  color: rgba(160, 160, 200, 0.45); "
	"  font-size: 9px; "
	"  font-style: italic; "
	"  background: transparent; "
	"  border: none; "
	"  padding: 0px; "
	"}";

// ─── Helpers ────────────────────────────────────────────────────────────────

static QPushButton *makeOpButton(const QString &text, const QString &tooltip,
                                 Op op, QWidget *parent, AiToolsCompartment *comp) {
	auto *btn = new QPushButton(text, parent);
	btn->setStyleSheet(QLatin1String(kLocalButtonStyle));
	btn->setCursor(Qt::PointingHandCursor);
	btn->setToolTip(tooltip);
	btn->setMinimumHeight(26);
	QObject::connect(btn, &QPushButton::clicked, comp, [comp, op]() {
		emit comp->operationRequested(static_cast<int>(op));
	});
	return btn;
}

static QPushButton *makeCloudButton(const QString &text, const QString &tooltip,
                                    QWidget *parent) {
	auto *btn = new QPushButton(text, parent);
	btn->setStyleSheet(QLatin1String(kCloudButtonStyle));
	btn->setCursor(Qt::PointingHandCursor);
	btn->setToolTip(tooltip);
	btn->setMinimumHeight(26);
	return btn;
}

static QLabel *makeSectionLabel(const QString &text, QWidget *parent) {
	auto *lbl = new QLabel(text, parent);
	lbl->setStyleSheet(QLatin1String(kSectionStyle));
	return lbl;
}

// ─── Construction ───────────────────────────────────────────────────────────

AiToolsCompartment::AiToolsCompartment(QWidget *parent)
	: CanvasCompartment(parent) {
	createContent();
	setCompartmentStyle(QStringLiteral("AI TOOLS"), QColor(160, 80, 255), 280, 900);
}

void AiToolsCompartment::setCloudStatusText(const QString &text) {
	if (cloudStatusLabel_)
		cloudStatusLabel_->setText(text);
}

void AiToolsCompartment::setImageSelected(bool selected) {
	for (auto *btn : imageOpButtons_)
		btn->setEnabled(selected);
}

// ─── Content ────────────────────────────────────────────────────────────────

void AiToolsCompartment::createContent() {
	auto *lay = contentLayout();
	auto *w = getContentWidget();
	lay->setSpacing(1);

	// Helpers for compact 2-column grid layout
	auto makeGrid = [&]() -> QGridLayout * {
		auto *g = new QGridLayout();
		g->setContentsMargins(0, 0, 0, 0);
		g->setHorizontalSpacing(4);
		g->setVerticalSpacing(3);
		g->setColumnStretch(0, 1);
		g->setColumnStretch(1, 1);
		lay->addLayout(g);
		return g;
	};

	auto addSection = [&](const QString &title) {
		lay->addSpacing(4);
		lay->addWidget(makeSectionLabel(title, w));
		lay->addSpacing(1);
	};

	int n = 0;
	QGridLayout *g = nullptr;

	auto addOp = [&](const QString &text, const QString &tip, Op op) {
		auto *btn = makeOpButton(text, tip, op, w, this);
		imageOpButtons_.append(btn);
		g->addWidget(btn, n / 2, n % 2);
		++n;
	};

	auto addCloudOp = [&](const QString &text, const QString &tip, auto signal) {
		auto *btn = makeCloudButton(text, tip, w);
		QObject::connect(btn, &QPushButton::clicked, this, signal);
		g->addWidget(btn, n / 2, n % 2);
		++n;
	};

	// ── IMAGE ───────────────────────────────────────────────────────────

	addSection(QStringLiteral("IMAGE"));
	g = makeGrid(); n = 0;

	addOp(QStringLiteral("Remove BG"),
	      QStringLiteral("Remove the image background using AI segmentation.\nRuns locally \u2014 no internet required."),
	      Op::BackgroundRemoval);
	addOp(QStringLiteral("Upscale 2\u00d7"),
	      QStringLiteral("Increase image resolution 2\u00d7 with AI enhancement.\nRuns locally."),
	      Op::Upscale);
	addOp(QStringLiteral("Denoise"),
	      QStringLiteral("Reduce noise and grain while preserving edges.\nRuns locally."),
	      Op::Denoise);
	addOp(QStringLiteral("Colorize"),
	      QStringLiteral("Add natural color to grayscale images.\nRuns locally."),
	      Op::Colorize);
	addOp(QStringLiteral("Enhance Faces"),
	      QStringLiteral("Improve face regions with sharpening and contrast.\nRuns locally."),
	      Op::FaceEnhance);
	addOp(QStringLiteral("Inpaint"),
	      QStringLiteral("Fill erased or transparent areas.\nRuns locally."),
	      Op::Inpaint);
	addOp(QStringLiteral("Style Transfer"),
	      QStringLiteral("Apply artistic styles: sketch, pencil, woodcut, and more.\nRuns locally."),
	      Op::StyleTransfer);
	addOp(QStringLiteral("Depth Map"),
	      QStringLiteral("Generate a depth map for 3D relief engraving.\nModes: luminance, edges, monocular, relief. Runs locally."),
	      Op::DepthEstimation);

	// ── DETECT ──────────────────────────────────────────────────────────

	addSection(QStringLiteral("DETECT"));
	g = makeGrid(); n = 0;

	addOp(QStringLiteral("Text Detect"),
	      QStringLiteral("Detect and locate text regions for extraction.\nRuns locally."),
	      Op::TextDetection);
	addOp(QStringLiteral("Object Detect"),
	      QStringLiteral("Detect objects with bounding boxes (YOLO).\nRuns locally."),
	      Op::ObjectDetection);
	addOp(QStringLiteral("Segmentation"),
	      QStringLiteral("Segment image into distinct regions.\nRuns locally."),
	      Op::ObjectSegmentation);
	addOp(QStringLiteral("Material ID"),
	      QStringLiteral("Identify material type and suggest laser settings.\nRuns locally."),
	      Op::MaterialClassify);

	// ── LASER ───────────────────────────────────────────────────────────

	addSection(QStringLiteral("LASER"));
	g = makeGrid(); n = 0;

	addOp(QStringLiteral("Vectorize"),
	      QStringLiteral("Convert raster to vector paths (Potrace).\n10 adjustable parameters. Runs locally."),
	      Op::Vectorize);
	addOp(QStringLiteral("Engrave Opt."),
	      QStringLiteral("Photo \u2192 laser-optimised depth map for 3D relief.\nGamma, contrast, sharpness, relief bands. Runs locally."),
	      Op::EngraveDepthMap);
	addOp(QStringLiteral("Portrait Engr."),
	      QStringLiteral("Optimise portraits for wood/acrylic engraving.\n4 dithering algorithms, face boost. Runs locally."),
	      Op::PortraitEngrave);
	addOp(QStringLiteral("Lithophane"),
	      QStringLiteral("Photo \u2192 lithophane heightmap for backlit acrylic.\nThickness, quantisation, border. Runs locally."),
	      Op::PhotoLithophane);
	addOp(QStringLiteral("Auto-Nest"),
	      QStringLiteral("Arrange shapes on the sheet to minimise waste.\nSpacing, rotation, mirror. Runs locally."),
	      Op::AutoNest);
	addOp(QStringLiteral("Auto Layers"),
	      QStringLiteral("Separate image into Cut, Engrave, Score layers.\nEdge + fill analysis. Runs locally."),
	      Op::AutoLayerSeparation);
	addOp(QStringLiteral("Kerf Comp."),
	      QStringLiteral("Offset cut paths for laser beam width.\nAuto-detect or manual. Runs locally."),
	      Op::KerfCompensation);

	// ── CLOUD AI ☁ ──────────────────────────────────────────────────────

	addSection(QStringLiteral("CLOUD AI  \xE2\x98\x81"));  // ☁
	auto *cloudHint = new QLabel(QStringLiteral("Uses energy tokens."), w);
	cloudHint->setStyleSheet(QLatin1String(kHintStyle));
	lay->addWidget(cloudHint);
	g = makeGrid(); n = 0;

	addCloudOp(QStringLiteral("Generate Image"),
	           QStringLiteral("Generate a new image from a text prompt."),
	           &AiToolsCompartment::generateImageRequested);
	addCloudOp(QStringLiteral("Smart Crop"),
	           QStringLiteral("Intelligently crop to focus on the subject."),
	           &AiToolsCompartment::smartCropRequested);
	addCloudOp(QStringLiteral("Text \u2192 SVG"),
	           QStringLiteral("Generate vector SVG from a text description."),
	           &AiToolsCompartment::generateSvgRequested);
	addCloudOp(QStringLiteral("Edit SVG"),
	           QStringLiteral("Modify SVG with natural language instructions."),
	           &AiToolsCompartment::editSvgRequested);
	addCloudOp(QStringLiteral("Style SVG"),
	           QStringLiteral("Apply an artistic style to SVG paths."),
	           &AiToolsCompartment::styleSvgRequested);

	// ── MARKETPLACE ─────────────────────────────────────────────────────

	addSection(QStringLiteral("MARKETPLACE"));
	g = makeGrid(); n = 0;

	addCloudOp(QStringLiteral("Browse Assets"),
	           QStringLiteral("Browse and download community design assets."),
	           &AiToolsCompartment::marketplaceOpenRequested);
	addCloudOp(QStringLiteral("Refresh"),
	           QStringLiteral("Refresh the marketplace catalog."),
	           &AiToolsCompartment::marketplaceRefreshRequested);

	lay->addSpacing(4);
	cloudStatusLabel_ = new QLabel(QStringLiteral("Cloud: checking session\xE2\x80\xA6"), w);  // …
	cloudStatusLabel_->setWordWrap(true);
	cloudStatusLabel_->setStyleSheet(QLatin1String(kHintStyle));
	lay->addWidget(cloudStatusLabel_);

	lay->addStretch();
}
