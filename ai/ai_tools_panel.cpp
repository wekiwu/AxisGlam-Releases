// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "ai_tools_panel.h"

#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QFormLayout>
#include <QGroupBox>
#include <QFrame>
#include <QPixmap>
#include <QPainter>
#include <QTimer>
#include <QFileInfo>
#include <QSettings>

namespace laserapp::ai {

AiToolsPanel::AiToolsPanel(QWidget *parent)
	: QWidget(parent) {
	setupUi();
	setImageSelected(false);
}

void AiToolsPanel::setupUi() {
	auto *mainLayout = new QVBoxLayout(this);
	mainLayout->setContentsMargins(8, 8, 8, 8);
	mainLayout->setSpacing(8);

	// Operation selection
	auto *opGroup = new QGroupBox("AI Operation", this);
	auto *opLayout = new QVBoxLayout(opGroup);
	opLayout->setContentsMargins(8, 12, 8, 8);

	operationCombo_ = new QComboBox(this);
	operationCombo_->addItem("Background Removal", static_cast<int>(Operation::BackgroundRemoval));
	operationCombo_->addItem("Upscale 2x", static_cast<int>(Operation::Upscale));
	operationCombo_->addItem("Denoise", static_cast<int>(Operation::Denoise));
	operationCombo_->addItem("Style Transfer", static_cast<int>(Operation::StyleTransfer));
	operationCombo_->addItem("Depth Map (3D)", static_cast<int>(Operation::DepthEstimation));
	operationCombo_->addItem("Enhance Faces", static_cast<int>(Operation::FaceEnhance));
	operationCombo_->addItem("Text Detection", static_cast<int>(Operation::TextDetection));
	operationCombo_->addItem("Object Detection (YOLO)", static_cast<int>(Operation::ObjectDetection));
	operationCombo_->addItem("Object Segmentation", static_cast<int>(Operation::ObjectSegmentation));
	operationCombo_->addItem("Material Classification", static_cast<int>(Operation::MaterialClassify));
	operationCombo_->addItem("Colorize", static_cast<int>(Operation::Colorize));
	operationCombo_->addItem("Inpaint (Remove)", static_cast<int>(Operation::Inpaint));
	operationCombo_->addItem("AI Vectorize", static_cast<int>(Operation::Vectorize));
	operationCombo_->addItem("Auto-Nest Layout", static_cast<int>(Operation::AutoNest));
	operationCombo_->addItem("Engrave Optimizer", static_cast<int>(Operation::EngraveDepthMap));
	operationCombo_->addItem("Auto Layer Separation", static_cast<int>(Operation::AutoLayerSeparation));
	operationCombo_->addItem("Portrait Engrave", static_cast<int>(Operation::PortraitEngrave));
	operationCombo_->addItem("Kerf Compensation", static_cast<int>(Operation::KerfCompensation));
	operationCombo_->addItem("Photo Lithophane", static_cast<int>(Operation::PhotoLithophane));
	opLayout->addWidget(operationCombo_);

	// Status indicator
	statusLabel_ = new QLabel("AI models: Checking...", this);
	statusLabel_->setStyleSheet("QLabel { color: #888; font-style: italic; }");
	opLayout->addWidget(statusLabel_);

	preferFreeLocalAiCheck_ = new QCheckBox("Use free local AI tools first (recommended)", this);
	preferFreeLocalAiCheck_->setToolTip("When enabled, AxisGlam runs built-in ONNX/CPU tools before cloud AI.\nCloud AI may consume energy tokens.");
	QSettings settings;
	preferFreeLocalAiCheck_->setChecked(settings.value(QStringLiteral("AI/preferFreeLocalFirst"), true).toBool());
	opLayout->addWidget(preferFreeLocalAiCheck_);

	aiCostHintLabel_ = new QLabel("Free tools: local ONNX/CPU. Cloud tools may consume AI energy.", this);
	aiCostHintLabel_->setWordWrap(true);
	aiCostHintLabel_->setStyleSheet("QLabel { color: #6b7280; font-size: 11px; }");
	opLayout->addWidget(aiCostHintLabel_);

	mainLayout->addWidget(opGroup);

	// Check AI model availability
	QTimer::singleShot(100, this, [this]() {
		updateAiStatus();
	});

	// Settings stack (different settings per operation)
	settingsStack_ = new QStackedWidget(this);

	// Add all settings pages
	settingsStack_->addWidget(createBackgroundRemovalPage());
	settingsStack_->addWidget(createUpscalePage());
	settingsStack_->addWidget(createDenoisePage());
	settingsStack_->addWidget(createStyleTransferPage());
	settingsStack_->addWidget(createDepthEstimationPage());
	settingsStack_->addWidget(createFaceEnhancePage());
	settingsStack_->addWidget(createTextDetectionPage());
	settingsStack_->addWidget(createObjectDetectionPage());
	settingsStack_->addWidget(createSegmentationPage());
	settingsStack_->addWidget(createMaterialClassifyPage());
	settingsStack_->addWidget(createColorizePage());
	settingsStack_->addWidget(createInpaintPage());
	settingsStack_->addWidget(createVectorizePage());
	settingsStack_->addWidget(createAutoNestPage());
	settingsStack_->addWidget(createEngraveDepthPage());
	settingsStack_->addWidget(createAutoLayerSepPage());
	settingsStack_->addWidget(createPortraitEngravePage());
	settingsStack_->addWidget(createKerfCompPage());
	settingsStack_->addWidget(createLithophanePage());

	mainLayout->addWidget(settingsStack_);

	// Separator
	auto *separator = new QFrame(this);
	separator->setFrameShape(QFrame::HLine);
	separator->setFrameShadow(QFrame::Sunken);
	mainLayout->addWidget(separator);

	// Processing mode indicator
	processingModeLabel_ = new QLabel(this);
	processingModeLabel_->setWordWrap(true);
	processingModeLabel_->setStyleSheet(QStringLiteral("QLabel { color: #6b7280; font-size: 11px; padding: 2px 0; }"));
	processingModeLabel_->hide();
	mainLayout->addWidget(processingModeLabel_);

	// Live preview option
	showPreviewCheck_ = new QCheckBox("Live preview on canvas", this);
	showPreviewCheck_->setChecked(true);
	showPreviewCheck_->setToolTip("Show AI processing result directly on the canvas.\nChanges are not saved until you click Apply.");
	mainLayout->addWidget(showPreviewCheck_);

	// Action buttons
	auto *buttonLayout = new QHBoxLayout();
	cancelBtn_ = new QPushButton("Cancel", this);
	cancelBtn_->setToolTip("Discard preview and revert to original image.");
	applyBtn_ = new QPushButton("Apply", this);
	applyBtn_->setToolTip("Apply the AI operation to the selected image.");
	applyBtn_->setDefault(true);
	buttonLayout->addWidget(cancelBtn_);
	buttonLayout->addWidget(applyBtn_);
	mainLayout->addLayout(buttonLayout);

	mainLayout->addStretch();

	// Connect signals
	connect(operationCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged),
		this, &AiToolsPanel::onOperationComboChanged);

	connect(showPreviewCheck_, &QCheckBox::toggled, this, [this](bool checked) {
		if (checked && onPreviewRequested) {
			onPreviewRequested(currentOperation());
		} else if (!checked && onCancelRequested) {
			onCancelRequested();
		}
	});

	connect(preferFreeLocalAiCheck_, &QCheckBox::toggled, this, [this](bool checked) {
		QSettings settings;
		settings.setValue(QStringLiteral("AI/preferFreeLocalFirst"), checked);
		if (onSettingsChanged) {
			onSettingsChanged();
		}
	});

	connect(applyBtn_, &QPushButton::clicked, this, &AiToolsPanel::onApplyClicked);
	connect(cancelBtn_, &QPushButton::clicked, this, &AiToolsPanel::onCancelClicked);

	updateSettingsVisibility();
}

QWidget* AiToolsPanel::createBackgroundRemovalPage() {
	bgRemovalPage_ = new QWidget(this);
	auto *bgLayout = new QVBoxLayout(bgRemovalPage_);
	bgLayout->setContentsMargins(0, 0, 0, 0);

	auto *bgSettingsGroup = new QGroupBox("Background Removal Settings", bgRemovalPage_);
	auto *bgForm = new QFormLayout(bgSettingsGroup);
	bgForm->setContentsMargins(8, 12, 8, 8);

	// Threshold slider
	auto *thresholdLayout = new QHBoxLayout();
	thresholdSlider_ = new QSlider(Qt::Horizontal, this);
	thresholdSlider_->setRange(0, 100);
	thresholdSlider_->setValue(50);
	thresholdSlider_->setToolTip("Controls how aggressively background is removed.");
	thresholdValueLabel_ = new QLabel("50%", this);
	thresholdValueLabel_->setFixedWidth(40);
	thresholdLayout->addWidget(thresholdSlider_);
	thresholdLayout->addWidget(thresholdValueLabel_);
	bgForm->addRow("Threshold:", thresholdLayout);

	// Edge softness slider
	auto *edgeLayout = new QHBoxLayout();
	edgeSoftnessSlider_ = new QSlider(Qt::Horizontal, this);
	edgeSoftnessSlider_->setRange(0, 40);
	edgeSoftnessSlider_->setValue(0);
	edgeSoftnessSlider_->setToolTip("Feathers the edges of the mask for smoother transitions.");
	edgeSoftnessValueLabel_ = new QLabel("0 px", this);
	edgeSoftnessValueLabel_->setFixedWidth(40);
	edgeLayout->addWidget(edgeSoftnessSlider_);
	edgeLayout->addWidget(edgeSoftnessValueLabel_);
	bgForm->addRow("Edge Softness:", edgeLayout);

	preserveEdgesCheck_ = new QCheckBox("Preserve fine edge detail", this);
	preserveEdgesCheck_->setChecked(true);
	bgForm->addRow("", preserveEdgesCheck_);

	invertMaskCheck_ = new QCheckBox("Invert mask (keep background)", this);
	bgForm->addRow("", invertMaskCheck_);

	refinementCombo_ = new QComboBox(this);
	refinementCombo_->addItem("None", 0);
	refinementCombo_->addItem("Light (1 pass)", 1);
	refinementCombo_->addItem("Medium (2 passes)", 2);
	refinementCombo_->addItem("Heavy (3 passes)", 3);
	bgForm->addRow("Refinement:", refinementCombo_);

	bgLayout->addWidget(bgSettingsGroup);
	bgLayout->addStretch();

	// Connect signals - update labels instantly, trigger preview on mouse release
	connect(thresholdSlider_, &QSlider::valueChanged, this, [this](int val) {
		thresholdValueLabel_->setText(QString("%1%").arg(val));
	});
	connect(thresholdSlider_, &QSlider::sliderReleased, this, &AiToolsPanel::onSettingChanged);
	connect(edgeSoftnessSlider_, &QSlider::valueChanged, this, [this](int val) {
		edgeSoftnessValueLabel_->setText(QString("%1 px").arg(val / 2.0, 0, 'f', 1));
	});
	connect(edgeSoftnessSlider_, &QSlider::sliderReleased, this, &AiToolsPanel::onSettingChanged);
	connect(invertMaskCheck_, &QCheckBox::toggled, this, &AiToolsPanel::onSettingChanged);
	connect(preserveEdgesCheck_, &QCheckBox::toggled, this, &AiToolsPanel::onSettingChanged);
	connect(refinementCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &AiToolsPanel::onSettingChanged);

	return bgRemovalPage_;
}

QWidget* AiToolsPanel::createUpscalePage() {
	upscalePage_ = new QWidget(this);
	auto *upLayout = new QVBoxLayout(upscalePage_);
	upLayout->setContentsMargins(0, 0, 0, 0);

	auto *upSettingsGroup = new QGroupBox("Upscale Settings", upscalePage_);
	auto *upForm = new QFormLayout(upSettingsGroup);
	upForm->setContentsMargins(8, 12, 8, 8);

	scaleFactorCombo_ = new QComboBox(this);
	scaleFactorCombo_->addItem("2x (Real-ESRGAN)", 2);
	scaleFactorCombo_->setToolTip("Upscaling factor. 2x doubles the resolution.");
	upForm->addRow("Scale Factor:", scaleFactorCombo_);

	enhanceDetailsCheck_ = new QCheckBox("Enhance details", this);
	enhanceDetailsCheck_->setChecked(true);
	enhanceDetailsCheck_->setToolTip("Apply sharpening and detail enhancement after upscaling.");
	upForm->addRow("", enhanceDetailsCheck_);

	denoiseFirstCheck_ = new QCheckBox("Denoise before upscaling", this);
	denoiseFirstCheck_->setToolTip("Run noise reduction before upscaling to avoid amplifying noise.");
	upForm->addRow("", denoiseFirstCheck_);

	upLayout->addWidget(upSettingsGroup);
	upLayout->addStretch();

	connect(scaleFactorCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &AiToolsPanel::onSettingChanged);
	connect(enhanceDetailsCheck_, &QCheckBox::toggled, this, &AiToolsPanel::onSettingChanged);
	connect(denoiseFirstCheck_, &QCheckBox::toggled, this, &AiToolsPanel::onSettingChanged);

	return upscalePage_;
}

QWidget* AiToolsPanel::createDenoisePage() {
	denoisePage_ = new QWidget(this);
	auto *layout = new QVBoxLayout(denoisePage_);
	layout->setContentsMargins(0, 0, 0, 0);

	auto *group = new QGroupBox("Denoise Settings", denoisePage_);
	auto *form = new QFormLayout(group);
	form->setContentsMargins(8, 12, 8, 8);

	auto *strengthLayout = new QHBoxLayout();
	denoiseStrengthSlider_ = new QSlider(Qt::Horizontal, this);
	denoiseStrengthSlider_->setRange(0, 100);
	denoiseStrengthSlider_->setValue(50);
	denoiseStrengthSlider_->setToolTip("Noise reduction strength. Higher = smoother but may lose detail.");
	denoiseStrengthLabel_ = new QLabel("50%", this);
	denoiseStrengthLabel_->setFixedWidth(40);
	strengthLayout->addWidget(denoiseStrengthSlider_);
	strengthLayout->addWidget(denoiseStrengthLabel_);
	form->addRow("Strength:", strengthLayout);

	preserveDetailsCheck_ = new QCheckBox("Preserve fine details", this);
	preserveDetailsCheck_->setChecked(true);
	preserveDetailsCheck_->setToolTip("Use edge-aware filtering to preserve detail.");
	form->addRow("", preserveDetailsCheck_);

	colorDenoiseCheck_ = new QCheckBox("Denoise color channels", this);
	colorDenoiseCheck_->setChecked(true);
	colorDenoiseCheck_->setToolTip("Also remove color noise, not just luminance noise.");
	form->addRow("", colorDenoiseCheck_);

	layout->addWidget(group);
	layout->addStretch();

	connect(denoiseStrengthSlider_, &QSlider::valueChanged, this, [this](int val) {
		denoiseStrengthLabel_->setText(QString("%1%").arg(val));
	});
	connect(denoiseStrengthSlider_, &QSlider::sliderReleased, this, &AiToolsPanel::onSettingChanged);
	connect(preserveDetailsCheck_, &QCheckBox::toggled, this, &AiToolsPanel::onSettingChanged);
	connect(colorDenoiseCheck_, &QCheckBox::toggled, this, &AiToolsPanel::onSettingChanged);

	return denoisePage_;
}

QWidget* AiToolsPanel::createStyleTransferPage() {
	stylePage_ = new QWidget(this);
	auto *layout = new QVBoxLayout(stylePage_);
	layout->setContentsMargins(0, 0, 0, 0);

	auto *group = new QGroupBox("Style Transfer Settings", stylePage_);
	auto *form = new QFormLayout(group);
	form->setContentsMargins(8, 12, 8, 8);

	styleCombo_ = new QComboBox(this);
	styleCombo_->addItem("Sketch", static_cast<int>(StyleTransferSettings::Style::Sketch));
	styleCombo_->addItem("Pencil Drawing", static_cast<int>(StyleTransferSettings::Style::Pencil));
	styleCombo_->addItem("Line Art", static_cast<int>(StyleTransferSettings::Style::LineArt));
	styleCombo_->addItem("Stipple", static_cast<int>(StyleTransferSettings::Style::Stipple));
	styleCombo_->addItem("Woodcut", static_cast<int>(StyleTransferSettings::Style::Woodcut));
	styleCombo_->addItem("Watercolor", static_cast<int>(StyleTransferSettings::Style::Watercolor));
	styleCombo_->addItem("Oil Paint", static_cast<int>(StyleTransferSettings::Style::OilPaint));
	styleCombo_->addItem("Cartoon", static_cast<int>(StyleTransferSettings::Style::Cartoon));
	styleCombo_->setToolTip("Choose artistic style for engraving.");
	form->addRow("Style:", styleCombo_);

	auto *strengthLayout = new QHBoxLayout();
	styleStrengthSlider_ = new QSlider(Qt::Horizontal, this);
	styleStrengthSlider_->setRange(0, 100);
	styleStrengthSlider_->setValue(80);
	styleStrengthSlider_->setToolTip("Style intensity. Higher = stronger effect.");
	styleStrengthLabel_ = new QLabel("80%", this);
	styleStrengthLabel_->setFixedWidth(40);
	strengthLayout->addWidget(styleStrengthSlider_);
	strengthLayout->addWidget(styleStrengthLabel_);
	form->addRow("Strength:", strengthLayout);

	preserveColorsCheck_ = new QCheckBox("Preserve original colors", this);
	preserveColorsCheck_->setToolTip("Keep original image colors with style texture overlay.");
	form->addRow("", preserveColorsCheck_);

	layout->addWidget(group);
	layout->addStretch();

	connect(styleCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &AiToolsPanel::onSettingChanged);
	connect(styleStrengthSlider_, &QSlider::valueChanged, this, [this](int val) {
		styleStrengthLabel_->setText(QString("%1%").arg(val));
	});
	connect(styleStrengthSlider_, &QSlider::sliderReleased, this, &AiToolsPanel::onSettingChanged);
	connect(preserveColorsCheck_, &QCheckBox::toggled, this, &AiToolsPanel::onSettingChanged);

	return stylePage_;
}

QWidget* AiToolsPanel::createDepthEstimationPage() {
	depthPage_ = new QWidget(this);
	auto *layout = new QVBoxLayout(depthPage_);
	layout->setContentsMargins(0, 0, 0, 0);

	auto *group = new QGroupBox("Depth Map Settings", depthPage_);
	auto *form = new QFormLayout(group);
	form->setContentsMargins(8, 12, 8, 8);

	auto *infoLabel = new QLabel("Generate depth maps for 3D relief engraving.\nLighter areas = closer, darker = farther.", this);
	infoLabel->setWordWrap(true);
	form->addRow(infoLabel);

	depthModeCombo_ = new QComboBox(this);
	depthModeCombo_->addItem("Luminance (smooth height)", static_cast<int>(DepthEstimationSettings::Mode::Luminance));
	depthModeCombo_->addItem("Edges (Sobel relief)", static_cast<int>(DepthEstimationSettings::Mode::Edges));
	depthModeCombo_->addItem("Monocular depth (if available)", static_cast<int>(DepthEstimationSettings::Mode::Monocular));
	depthModeCombo_->addItem("3D Relief (sculpted)", static_cast<int>(DepthEstimationSettings::Mode::Relief3D));
	depthModeCombo_->setCurrentIndex(0);
	depthModeCombo_->setToolTip("Choose how to compute depth: smooth luminance, edge-based relief, monocular (when available), or sculpted 3D relief.");
	form->addRow("Method:", depthModeCombo_);

	invertDepthCheck_ = new QCheckBox("Invert depth (swap near/far)", this);
	invertDepthCheck_->setToolTip("Invert the depth map values.");
	form->addRow("", invertDepthCheck_);

	normalizeDepthCheck_ = new QCheckBox("Normalize to full range", this);
	normalizeDepthCheck_->setChecked(true);
	normalizeDepthCheck_->setToolTip("Stretch depth values to use full 0-255 range.");
	form->addRow("", normalizeDepthCheck_);

	auto *contrastLayout = new QHBoxLayout();
	depthContrastSlider_ = new QSlider(Qt::Horizontal, this);
	depthContrastSlider_->setRange(50, 200);
	depthContrastSlider_->setValue(100);
	depthContrastSlider_->setToolTip("Adjust depth contrast for more/less relief.");
	depthContrastLabel_ = new QLabel("1.0x", this);
	depthContrastLabel_->setFixedWidth(40);
	contrastLayout->addWidget(depthContrastSlider_);
	contrastLayout->addWidget(depthContrastLabel_);
	form->addRow("Contrast:", contrastLayout);

	colorizeDepthCheck_ = new QCheckBox("Colorize depth map", this);
	colorizeDepthCheck_->setToolTip("Apply color gradient visualization (blue=far, red=close).");
	form->addRow("", colorizeDepthCheck_);

	layout->addWidget(group);
	layout->addStretch();

	connect(depthModeCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &AiToolsPanel::onSettingChanged);
	connect(invertDepthCheck_, &QCheckBox::toggled, this, &AiToolsPanel::onSettingChanged);
	connect(normalizeDepthCheck_, &QCheckBox::toggled, this, &AiToolsPanel::onSettingChanged);
	connect(depthContrastSlider_, &QSlider::valueChanged, this, [this](int val) {
		depthContrastLabel_->setText(QString("%1x").arg(val / 100.0, 0, 'f', 1));
	});
	connect(depthContrastSlider_, &QSlider::sliderReleased, this, &AiToolsPanel::onSettingChanged);
	connect(colorizeDepthCheck_, &QCheckBox::toggled, this, &AiToolsPanel::onSettingChanged);

	return depthPage_;
}

QWidget* AiToolsPanel::createFaceEnhancePage() {
	facePage_ = new QWidget(this);
	auto *layout = new QVBoxLayout(facePage_);
	layout->setContentsMargins(0, 0, 0, 0);

	auto *group = new QGroupBox("Face Enhancement Settings", facePage_);
	auto *form = new QFormLayout(group);
	form->setContentsMargins(8, 12, 8, 8);

	auto *infoLabel = new QLabel("Detect and enhance faces for better portrait engraving.", this);
	infoLabel->setWordWrap(true);
	form->addRow(infoLabel);

	detectOnlyCheck_ = new QCheckBox("Detect only (show boxes)", this);
	detectOnlyCheck_->setToolTip("Only show detected face regions without enhancement.");
	form->addRow("", detectOnlyCheck_);

	auto *enhanceLayout = new QHBoxLayout();
	faceEnhanceSlider_ = new QSlider(Qt::Horizontal, this);
	faceEnhanceSlider_->setRange(0, 100);
	faceEnhanceSlider_->setValue(70);
	faceEnhanceSlider_->setToolTip("Face enhancement strength.");
	faceEnhanceLabel_ = new QLabel("70%", this);
	faceEnhanceLabel_->setFixedWidth(40);
	enhanceLayout->addWidget(faceEnhanceSlider_);
	enhanceLayout->addWidget(faceEnhanceLabel_);
	form->addRow("Enhancement:", enhanceLayout);

	upscaleFacesCheck_ = new QCheckBox("Upscale detected faces", this);
	upscaleFacesCheck_->setChecked(true);
	upscaleFacesCheck_->setToolTip("Apply additional upscaling to detected face regions for sharper results.");
	form->addRow("", upscaleFacesCheck_);

	restoreDetailsCheck_ = new QCheckBox("Restore fine details", this);
	restoreDetailsCheck_->setChecked(true);
	restoreDetailsCheck_->setToolTip("Enhance eyes, skin texture, and fine facial features.");
	form->addRow("", restoreDetailsCheck_);

	layout->addWidget(group);
	layout->addStretch();

	connect(detectOnlyCheck_, &QCheckBox::toggled, this, &AiToolsPanel::onSettingChanged);
	connect(faceEnhanceSlider_, &QSlider::valueChanged, this, [this](int val) {
		faceEnhanceLabel_->setText(QString("%1%").arg(val));
	});
	connect(faceEnhanceSlider_, &QSlider::sliderReleased, this, &AiToolsPanel::onSettingChanged);
	connect(upscaleFacesCheck_, &QCheckBox::toggled, this, &AiToolsPanel::onSettingChanged);
	connect(restoreDetailsCheck_, &QCheckBox::toggled, this, &AiToolsPanel::onSettingChanged);

	return facePage_;
}

QWidget* AiToolsPanel::createTextDetectionPage() {
	textPage_ = new QWidget(this);
	auto *layout = new QVBoxLayout(textPage_);
	layout->setContentsMargins(0, 0, 0, 0);

	auto *group = new QGroupBox("Text Detection", textPage_);
	auto *form = new QFormLayout(group);
	form->setContentsMargins(8, 12, 8, 8);

	auto *infoLabel = new QLabel("Detect text in images and optionally convert to vector paths for cutting.", this);
	infoLabel->setWordWrap(true);
	form->addRow(infoLabel);

	detectBoxesOnlyCheck_ = new QCheckBox("Show detection boxes only", this);
	detectBoxesOnlyCheck_->setToolTip("Only show text region boxes, don't recognize text.");
	form->addRow("", detectBoxesOnlyCheck_);

	auto *confLayout = new QHBoxLayout();
	ocrConfidenceSlider_ = new QSlider(Qt::Horizontal, this);
	ocrConfidenceSlider_->setRange(0, 100);
	ocrConfidenceSlider_->setValue(50);
	ocrConfidenceSlider_->setToolTip("Minimum confidence for text detection.");
	ocrConfidenceLabel_ = new QLabel("50%", this);
	ocrConfidenceLabel_->setFixedWidth(40);
	confLayout->addWidget(ocrConfidenceSlider_);
	confLayout->addWidget(ocrConfidenceLabel_);
	form->addRow("Confidence:", confLayout);

	straightenTextCheck_ = new QCheckBox("Straighten detected text", this);
	straightenTextCheck_->setChecked(true);
	straightenTextCheck_->setToolTip("Deskew rotated text regions.");
	form->addRow("", straightenTextCheck_);

	convertToVectorCheck_ = new QCheckBox("Convert detected regions to vector outlines", this);
	convertToVectorCheck_->setToolTip("Trace detected text region edges as vector paths for laser cutting.");
	form->addRow("", convertToVectorCheck_);

	layout->addWidget(group);
	layout->addStretch();

	connect(detectBoxesOnlyCheck_, &QCheckBox::toggled, this, &AiToolsPanel::onSettingChanged);
	connect(ocrConfidenceSlider_, &QSlider::valueChanged, this, [this](int val) {
		ocrConfidenceLabel_->setText(QString("%1%").arg(val));
	});
	connect(ocrConfidenceSlider_, &QSlider::sliderReleased, this, &AiToolsPanel::onSettingChanged);
	connect(straightenTextCheck_, &QCheckBox::toggled, this, &AiToolsPanel::onSettingChanged);
	connect(convertToVectorCheck_, &QCheckBox::toggled, this, &AiToolsPanel::onSettingChanged);

	return textPage_;
}

QWidget* AiToolsPanel::createObjectDetectionPage() {
	objectDetectionPage_ = new QWidget(this);
	auto *layout = new QVBoxLayout(objectDetectionPage_);
	layout->setContentsMargins(0, 0, 0, 0);

	auto *group = new QGroupBox("Object Detection (YOLO)", objectDetectionPage_);
	auto *form = new QFormLayout(group);
	form->setContentsMargins(8, 12, 8, 8);

	auto *infoLabel = new QLabel("Detect objects in images using YOLO AI models. Can identify people, cars, furniture, and more.", this);
	infoLabel->setWordWrap(true);
	form->addRow(infoLabel);

	auto *confLayout = new QHBoxLayout();
	objConfidenceSlider_ = new QSlider(Qt::Horizontal, this);
	objConfidenceSlider_->setRange(0, 100);
	objConfidenceSlider_->setValue(50);
	objConfidenceSlider_->setToolTip("Minimum confidence for object detection.");
	objConfidenceLabel_ = new QLabel("50%", this);
	objConfidenceLabel_->setFixedWidth(40);
	confLayout->addWidget(objConfidenceSlider_);
	confLayout->addWidget(objConfidenceLabel_);
	form->addRow("Confidence:", confLayout);

	auto *nmsLayout = new QHBoxLayout();
	objNmsSlider_ = new QSlider(Qt::Horizontal, this);
	objNmsSlider_->setRange(0, 100);
	objNmsSlider_->setValue(45);
	objNmsSlider_->setToolTip("Non-maximum suppression threshold to remove overlapping detections.");
	objNmsLabel_ = new QLabel("45%", this);
	objNmsLabel_->setFixedWidth(40);
	nmsLayout->addWidget(objNmsSlider_);
	nmsLayout->addWidget(objNmsLabel_);
	form->addRow("NMS Threshold:", nmsLayout);

	showLabelsCheck_ = new QCheckBox("Show object labels", this);
	showLabelsCheck_->setChecked(true);
	showLabelsCheck_->setToolTip("Display class names on detected objects.");
	form->addRow("", showLabelsCheck_);

	showConfidenceCheck_ = new QCheckBox("Show confidence scores", this);
	showConfidenceCheck_->setChecked(true);
	showConfidenceCheck_->setToolTip("Display confidence percentages on detected objects.");
	form->addRow("", showConfidenceCheck_);

	layout->addWidget(group);
	layout->addStretch();

	connect(objConfidenceSlider_, &QSlider::valueChanged, this, [this](int val) {
		objConfidenceLabel_->setText(QString("%1%").arg(val));
	});
	connect(objConfidenceSlider_, &QSlider::sliderReleased, this, &AiToolsPanel::onSettingChanged);
	connect(objNmsSlider_, &QSlider::valueChanged, this, [this](int val) {
		objNmsLabel_->setText(QString("%1%").arg(val));
	});
	connect(objNmsSlider_, &QSlider::sliderReleased, this, &AiToolsPanel::onSettingChanged);
	connect(showLabelsCheck_, &QCheckBox::toggled, this, &AiToolsPanel::onSettingChanged);
	connect(showConfidenceCheck_, &QCheckBox::toggled, this, &AiToolsPanel::onSettingChanged);

	return objectDetectionPage_;
}

QWidget* AiToolsPanel::createSegmentationPage() {
	segmentPage_ = new QWidget(this);
	auto *layout = new QVBoxLayout(segmentPage_);
	layout->setContentsMargins(0, 0, 0, 0);

	auto *group = new QGroupBox("Object Segmentation", segmentPage_);
	auto *form = new QFormLayout(group);
	form->setContentsMargins(8, 12, 8, 8);

	auto *infoLabel = new QLabel("Automatically detect and separate objects in the image.", this);
	infoLabel->setWordWrap(true);
	form->addRow(infoLabel);

	maxObjectsSpin_ = new QSpinBox(this);
	maxObjectsSpin_->setRange(1, 20);
	maxObjectsSpin_->setValue(10);
	maxObjectsSpin_->setToolTip("Maximum number of objects to detect.");
	form->addRow("Max Objects:", maxObjectsSpin_);

	auto *confLayout = new QHBoxLayout();
	segConfidenceSlider_ = new QSlider(Qt::Horizontal, this);
	segConfidenceSlider_->setRange(0, 100);
	segConfidenceSlider_->setValue(50);
	segConfidenceSlider_->setToolTip("Minimum detection confidence.");
	segConfidenceLabel_ = new QLabel("50%", this);
	segConfidenceLabel_->setFixedWidth(40);
	confLayout->addWidget(segConfidenceSlider_);
	confLayout->addWidget(segConfidenceLabel_);
	form->addRow("Confidence:", confLayout);

	outputMasksCheck_ = new QCheckBox("Generate object masks", this);
	outputMasksCheck_->setChecked(true);
	outputMasksCheck_->setToolTip("Create separate masks for each detected object.");
	form->addRow("", outputMasksCheck_);

	autoSelectLargestCheck_ = new QCheckBox("Auto-select largest object", this);
	autoSelectLargestCheck_->setChecked(true);
	autoSelectLargestCheck_->setToolTip("Automatically select the largest detected object.");
	form->addRow("", autoSelectLargestCheck_);

	layout->addWidget(group);
	layout->addStretch();

	connect(maxObjectsSpin_, QOverload<int>::of(&QSpinBox::valueChanged), this, &AiToolsPanel::onSettingChanged);
	connect(segConfidenceSlider_, &QSlider::valueChanged, this, [this](int val) {
		segConfidenceLabel_->setText(QString("%1%").arg(val));
	});
	connect(segConfidenceSlider_, &QSlider::sliderReleased, this, &AiToolsPanel::onSettingChanged);
	connect(outputMasksCheck_, &QCheckBox::toggled, this, &AiToolsPanel::onSettingChanged);
	connect(autoSelectLargestCheck_, &QCheckBox::toggled, this, &AiToolsPanel::onSettingChanged);

	return segmentPage_;
}

QWidget* AiToolsPanel::createMaterialClassifyPage() {
	materialPage_ = new QWidget(this);
	auto *layout = new QVBoxLayout(materialPage_);
	layout->setContentsMargins(0, 0, 0, 0);

	auto *group = new QGroupBox("Material Classification", materialPage_);
	auto *form = new QFormLayout(group);
	form->setContentsMargins(8, 12, 8, 8);

	auto *infoLabel = new QLabel("Analyze image to identify material and suggest optimal laser settings.", this);
	infoLabel->setWordWrap(true);
	form->addRow(infoLabel);

	topKSpin_ = new QSpinBox(this);
	topKSpin_->setRange(1, 5);
	topKSpin_->setValue(3);
	topKSpin_->setToolTip("Number of top material predictions to show.");
	form->addRow("Show Top:", topKSpin_);

	applySettingsCheck_ = new QCheckBox("Auto-apply suggested settings", this);
	applySettingsCheck_->setToolTip("Automatically apply the suggested laser power/speed settings.");
	form->addRow("", applySettingsCheck_);

	materialResultLabel_ = new QLabel("Click Preview to analyze material.", this);
	materialResultLabel_->setWordWrap(true);
	materialResultLabel_->setStyleSheet("QLabel { background-color: #f0f0f0; padding: 8px; border-radius: 4px; }");
	form->addRow("Result:", materialResultLabel_);

	layout->addWidget(group);
	layout->addStretch();

	connect(topKSpin_, QOverload<int>::of(&QSpinBox::valueChanged), this, &AiToolsPanel::onSettingChanged);
	connect(applySettingsCheck_, &QCheckBox::toggled, this, &AiToolsPanel::onSettingChanged);

	return materialPage_;
}

QWidget* AiToolsPanel::createColorizePage() {
	colorizePage_ = new QWidget(this);
	auto *layout = new QVBoxLayout(colorizePage_);
	layout->setContentsMargins(0, 0, 0, 0);

	auto *group = new QGroupBox("Colorization Settings", colorizePage_);
	auto *form = new QFormLayout(group);
	form->setContentsMargins(8, 12, 8, 8);

	auto *infoLabel = new QLabel("Colorize grayscale or old photos for better layer separation.", this);
	infoLabel->setWordWrap(true);
	form->addRow(infoLabel);

	auto *satLayout = new QHBoxLayout();
	saturationSlider_ = new QSlider(Qt::Horizontal, this);
	saturationSlider_->setRange(0, 200);
	saturationSlider_->setValue(100);
	saturationSlider_->setToolTip("Output color saturation. 100% = normal, higher = more vibrant.");
	saturationLabel_ = new QLabel("100%", this);
	saturationLabel_->setFixedWidth(40);
	satLayout->addWidget(saturationSlider_);
	satLayout->addWidget(saturationLabel_);
	form->addRow("Saturation:", satLayout);

	autoWhiteBalanceCheck_ = new QCheckBox("Auto white balance", this);
	autoWhiteBalanceCheck_->setChecked(true);
	autoWhiteBalanceCheck_->setToolTip("Automatically correct color temperature.");
	form->addRow("", autoWhiteBalanceCheck_);

	layout->addWidget(group);
	layout->addStretch();

	connect(saturationSlider_, &QSlider::valueChanged, this, [this](int val) {
		saturationLabel_->setText(QString("%1%").arg(val));
	});
	connect(saturationSlider_, &QSlider::sliderReleased, this, &AiToolsPanel::onSettingChanged);
	connect(autoWhiteBalanceCheck_, &QCheckBox::toggled, this, &AiToolsPanel::onSettingChanged);

	return colorizePage_;
}

QWidget* AiToolsPanel::createInpaintPage() {
	inpaintPage_ = new QWidget(this);
	auto *layout = new QVBoxLayout(inpaintPage_);
	layout->setContentsMargins(0, 0, 0, 0);

	auto *group = new QGroupBox("Inpaint / Content Removal", inpaintPage_);
	auto *form = new QFormLayout(group);
	form->setContentsMargins(8, 12, 8, 8);

	inpaintInfoLabel_ = new QLabel("Remove unwanted objects from images.\nErase areas to create a transparent mask, then run Inpaint to fill them.", this);
	inpaintInfoLabel_->setWordWrap(true);
	form->addRow(inpaintInfoLabel_);

	auto *dilateLayout = new QHBoxLayout();
	dilateRadiusSlider_ = new QSlider(Qt::Horizontal, this);
	dilateRadiusSlider_->setRange(0, 20);
	dilateRadiusSlider_->setValue(2);
	dilateRadiusSlider_->setToolTip("Expand mask area before inpainting for better results.");
	dilateRadiusLabel_ = new QLabel("2 px", this);
	dilateRadiusLabel_->setFixedWidth(40);
	dilateLayout->addWidget(dilateRadiusSlider_);
	dilateLayout->addWidget(dilateRadiusLabel_);
	form->addRow("Dilate Mask:", dilateLayout);

	useBrushMaskCheck_ = new QCheckBox("Use alpha channel as mask", this);
	useBrushMaskCheck_->setChecked(true);
	useBrushMaskCheck_->setToolTip("Transparent areas in the image are treated as the inpaint region.\nTo define a mask, erase areas you want filled before running Inpaint.");
	form->addRow("", useBrushMaskCheck_);

	layout->addWidget(group);
	layout->addStretch();

	connect(dilateRadiusSlider_, &QSlider::valueChanged, this, [this](int val) {
		dilateRadiusLabel_->setText(QString("%1 px").arg(val));
	});
	connect(dilateRadiusSlider_, &QSlider::sliderReleased, this, &AiToolsPanel::onSettingChanged);
	connect(useBrushMaskCheck_, &QCheckBox::toggled, this, &AiToolsPanel::onSettingChanged);

	return inpaintPage_;
}

QWidget* AiToolsPanel::createVectorizePage() {
	vectorizePage_ = new QWidget(this);
	auto *layout = new QVBoxLayout(vectorizePage_);
	layout->setContentsMargins(0, 0, 0, 0);

	auto *group = new QGroupBox("AI Vectorization", vectorizePage_);
	auto *form = new QFormLayout(group);
	form->setContentsMargins(8, 12, 8, 8);

	auto *infoLabel = new QLabel("Convert images to clean vector paths using AI edge detection.", this);
	infoLabel->setWordWrap(true);
	form->addRow(infoLabel);

	// --- Threshold ---
	auto *threshLayout = new QHBoxLayout();
	vecThresholdSlider_ = new QSlider(Qt::Horizontal, this);
	vecThresholdSlider_->setRange(1, 255);
	vecThresholdSlider_->setValue(128);
	vecThresholdSlider_->setToolTip("Brightness cutoff: pixels darker than this become foreground.");
	vecThresholdLabel_ = new QLabel("128", this);
	vecThresholdLabel_->setFixedWidth(36);
	threshLayout->addWidget(vecThresholdSlider_);
	threshLayout->addWidget(vecThresholdLabel_);
	form->addRow("Threshold:", threshLayout);

	// --- Auto threshold (Otsu) ---
	autoThresholdCheck_ = new QCheckBox("Auto-detect threshold (Otsu)", this);
	autoThresholdCheck_->setChecked(false);
	autoThresholdCheck_->setToolTip("Automatically compute the optimal binarization threshold.\nOverrides the manual slider when checked.");
	form->addRow("", autoThresholdCheck_);

	// --- Invert ---
	invertCheck_ = new QCheckBox("Invert (trace light areas)", this);
	invertCheck_->setChecked(false);
	invertCheck_->setToolTip("Swap foreground and background for tracing.");
	form->addRow("", invertCheck_);

	// --- Path simplification ---
	simplifyCombo_ = new QComboBox(this);
	simplifyCombo_->addItem("None (raw)", 0);
	simplifyCombo_->addItem("Light", 1);
	simplifyCombo_->addItem("Medium", 2);
	simplifyCombo_->addItem("Aggressive", 3);
	simplifyCombo_->setCurrentIndex(2);
	simplifyCombo_->setToolTip("How aggressively to reduce path nodes. Higher = fewer nodes.");
	form->addRow("Simplify:", simplifyCombo_);

	// --- Smoothness ---
	auto *smoothLayout = new QHBoxLayout();
	smoothnessSlider_ = new QSlider(Qt::Horizontal, this);
	smoothnessSlider_->setRange(0, 100);
	smoothnessSlider_->setValue(50);
	smoothnessSlider_->setToolTip("Curve smoothness. 0%=straight lines, 100%=maximum rounding.");
	smoothnessLabel_ = new QLabel("50%", this);
	smoothnessLabel_->setFixedWidth(40);
	smoothLayout->addWidget(smoothnessSlider_);
	smoothLayout->addWidget(smoothnessLabel_);
	form->addRow("Smoothness:", smoothLayout);

	// --- Corner angle ---
	auto *cornerLayout = new QHBoxLayout();
	cornerAngleSlider_ = new QSlider(Qt::Horizontal, this);
	cornerAngleSlider_->setRange(30, 120);
	cornerAngleSlider_->setValue(55);
	cornerAngleSlider_->setToolTip("Angle threshold for corner preservation. Lower = more corners kept.");
	cornerAngleLabel_ = new QLabel(QStringLiteral("55\u00B0"), this);
	cornerAngleLabel_->setFixedWidth(40);
	cornerLayout->addWidget(cornerAngleSlider_);
	cornerLayout->addWidget(cornerAngleLabel_);
	form->addRow("Corner angle:", cornerLayout);

	// --- Detect corners ---
	detectCornersCheck_ = new QCheckBox("Preserve sharp corners", this);
	detectCornersCheck_->setChecked(true);
	detectCornersCheck_->setToolTip("Keep sharp corners as line junctions instead of rounding them.");
	form->addRow("", detectCornersCheck_);

	// --- Closed paths ---
	closedPathsCheck_ = new QCheckBox("Close open contours", this);
	closedPathsCheck_->setChecked(true);
	closedPathsCheck_->setToolTip("Connect start and end of each contour into a closed shape.");
	form->addRow("", closedPathsCheck_);

	// --- Speckle filter ---
	auto *speckleLayout = new QHBoxLayout();
	speckleSlider_ = new QSlider(Qt::Horizontal, this);
	speckleSlider_->setRange(0, 200);
	speckleSlider_->setValue(4);
	speckleSlider_->setToolTip("Remove small contours below this area (in pixels). Filters noise.");
	speckleLabel_ = new QLabel("4 px", this);
	speckleLabel_->setFixedWidth(50);
	speckleLayout->addWidget(speckleSlider_);
	speckleLayout->addWidget(speckleLabel_);
	form->addRow("Despeckle:", speckleLayout);

	// --- Thin edges ---
	thinEdgesCheck_ = new QCheckBox("Thin edges (for edge images)", this);
	thinEdgesCheck_->setChecked(false);
	thinEdgesCheck_->setToolTip("Apply morphological thinning. Best for Sobel/Canny edge images.");
	form->addRow("", thinEdgesCheck_);

	// --- Stats display ---
	vecStatsLabel_ = new QLabel("", this);
	vecStatsLabel_->setWordWrap(true);
	vecStatsLabel_->setStyleSheet(QStringLiteral("color: #888; font-size: 11px;"));
	form->addRow(vecStatsLabel_);

	layout->addWidget(group);
	layout->addStretch();

	// Connections
	connect(vecThresholdSlider_, &QSlider::valueChanged, this, [this](int val) {
		vecThresholdLabel_->setText(QString::number(val));
	});
	connect(vecThresholdSlider_, &QSlider::sliderReleased, this, &AiToolsPanel::onSettingChanged);
	connect(invertCheck_, &QCheckBox::toggled, this, &AiToolsPanel::onSettingChanged);
	connect(autoThresholdCheck_, &QCheckBox::toggled, this, [this](bool on) {
		vecThresholdSlider_->setEnabled(!on);
	});
	connect(autoThresholdCheck_, &QCheckBox::toggled, this, &AiToolsPanel::onSettingChanged);
	connect(simplifyCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &AiToolsPanel::onSettingChanged);
	connect(detectCornersCheck_, &QCheckBox::toggled, this, &AiToolsPanel::onSettingChanged);
	connect(smoothnessSlider_, &QSlider::valueChanged, this, [this](int val) {
		smoothnessLabel_->setText(QString("%1%").arg(val));
	});
	connect(smoothnessSlider_, &QSlider::sliderReleased, this, &AiToolsPanel::onSettingChanged);
	connect(cornerAngleSlider_, &QSlider::valueChanged, this, [this](int val) {
		cornerAngleLabel_->setText(QStringLiteral("%1\u00B0").arg(val));
	});
	connect(cornerAngleSlider_, &QSlider::sliderReleased, this, &AiToolsPanel::onSettingChanged);
	connect(closedPathsCheck_, &QCheckBox::toggled, this, &AiToolsPanel::onSettingChanged);
	connect(speckleSlider_, &QSlider::valueChanged, this, [this](int val) {
		speckleLabel_->setText(QStringLiteral("%1 px").arg(val));
	});
	connect(speckleSlider_, &QSlider::sliderReleased, this, &AiToolsPanel::onSettingChanged);
	connect(thinEdgesCheck_, &QCheckBox::toggled, this, &AiToolsPanel::onSettingChanged);

	return vectorizePage_;
}

void AiToolsPanel::onOperationComboChanged(int index) {
	Q_UNUSED(index);
	updateSettingsVisibility();
	Operation op = currentOperation();
	emit operationChanged(op);
	if (onOperationChanged) {
		onOperationChanged(op);
	}
}

void AiToolsPanel::updateSettingsVisibility() {
	settingsStack_->setCurrentIndex(operationCombo_->currentIndex());
}

void AiToolsPanel::onSettingChanged() {
	emit settingsChanged();
	if (onSettingsChanged) {
		onSettingsChanged();
	}
}

void AiToolsPanel::onApplyClicked() {
	emit applyRequested();
	if (onApplyRequested) {
		onApplyRequested(currentOperation());
	}
}

void AiToolsPanel::onPreviewClicked() {
	emit previewRequested();
	if (onPreviewRequested) {
		onPreviewRequested(currentOperation());
	}
}

void AiToolsPanel::onCancelClicked() {
	emit cancelRequested();
	if (onCancelRequested) {
		onCancelRequested();
	}
}

bool AiToolsPanel::isLivePreviewEnabled() const {
	return showPreviewCheck_ && showPreviewCheck_->isChecked();
}

bool AiToolsPanel::preferFreeLocalAi() const {
	if (!preferFreeLocalAiCheck_) {
		return true;
	}
	return preferFreeLocalAiCheck_->isChecked();
}

void AiToolsPanel::setPreferFreeLocalAi(bool preferFreeLocal) {
	if (!preferFreeLocalAiCheck_) {
		return;
	}
	QSignalBlocker blocker(preferFreeLocalAiCheck_);
	preferFreeLocalAiCheck_->setChecked(preferFreeLocal);
	QSettings settings;
	settings.setValue(QStringLiteral("AI/preferFreeLocalFirst"), preferFreeLocal);
}

AiToolsPanel::Operation AiToolsPanel::currentOperation() const {
	return static_cast<Operation>(operationCombo_->currentData().toInt());
}

void AiToolsPanel::setCurrentOperation(Operation op) {
	const int idx = operationCombo_->findData(static_cast<int>(op));
	if (idx >= 0) operationCombo_->setCurrentIndex(idx);
}

BackgroundRemovalSettings AiToolsPanel::backgroundRemovalSettings() const {
	BackgroundRemovalSettings s;
	s.threshold = thresholdSlider_->value() / 100.0;
	s.edgeSoftness = edgeSoftnessSlider_->value() / 2.0;
	s.invertMask = invertMaskCheck_->isChecked();
	s.preserveEdges = preserveEdgesCheck_->isChecked();
	s.refinementPasses = refinementCombo_->currentData().toInt();
	return s;
}

UpscaleSettings AiToolsPanel::upscaleSettings() const {
	UpscaleSettings s;
	s.scaleFactor = scaleFactorCombo_->currentData().toInt();
	s.enhanceDetails = enhanceDetailsCheck_->isChecked();
	s.denoiseFirst = denoiseFirstCheck_->isChecked();
	return s;
}

DenoiseSettings AiToolsPanel::denoiseSettings() const {
	DenoiseSettings s;
	s.strength = denoiseStrengthSlider_->value();
	s.preserveDetails = preserveDetailsCheck_->isChecked();
	s.colorDenoise = colorDenoiseCheck_->isChecked();
	return s;
}

StyleTransferSettings AiToolsPanel::styleTransferSettings() const {
	StyleTransferSettings s;
	s.style = static_cast<StyleTransferSettings::Style>(styleCombo_->currentData().toInt());
	s.strength = styleStrengthSlider_->value() / 100.0;
	s.preserveColors = preserveColorsCheck_->isChecked();
	return s;
}

DepthEstimationSettings AiToolsPanel::depthEstimationSettings() const {
	DepthEstimationSettings s;
	// Safe defaults
	s.mode = DepthEstimationSettings::Mode::Luminance;
	s.invert = false;
	s.normalize = true;
	s.contrast = 1.0;
	s.colorize = false;
	// Update from widgets only if they exist
	if (depthModeCombo_) s.mode = static_cast<DepthEstimationSettings::Mode>(depthModeCombo_->currentData().toInt());
	if (invertDepthCheck_) s.invert = invertDepthCheck_->isChecked();
	if (normalizeDepthCheck_) s.normalize = normalizeDepthCheck_->isChecked();
	if (depthContrastSlider_) s.contrast = depthContrastSlider_->value() / 100.0;
	if (colorizeDepthCheck_) s.colorize = colorizeDepthCheck_->isChecked();
	return s;
}

FaceEnhanceSettings AiToolsPanel::faceEnhanceSettings() const {
	FaceEnhanceSettings s;
	s.detectOnly = detectOnlyCheck_->isChecked();
	s.enhanceStrength = faceEnhanceSlider_->value() / 100.0;
	s.upscaleFaces = upscaleFacesCheck_->isChecked();
	s.restoreDetails = restoreDetailsCheck_->isChecked();
	return s;
}

OcrSettings AiToolsPanel::ocrSettings() const {
	OcrSettings s;
	s.detectBoxesOnly = detectBoxesOnlyCheck_->isChecked();
	s.confidenceThreshold = ocrConfidenceSlider_->value() / 100.0;
	s.straightenText = straightenTextCheck_->isChecked();
	s.convertToVector = convertToVectorCheck_->isChecked();
	return s;
}

SegmentationSettings AiToolsPanel::segmentationSettings() const {
	SegmentationSettings s;
	s.maxObjects = maxObjectsSpin_->value();
	s.confidenceThreshold = segConfidenceSlider_->value() / 100.0;
	s.outputMasks = outputMasksCheck_->isChecked();
	s.autoSelectLargest = autoSelectLargestCheck_->isChecked();
	return s;
}

ObjectDetectionSettings AiToolsPanel::objectDetectionSettings() const {
	ObjectDetectionSettings s;
	s.confidenceThreshold = objConfidenceSlider_->value() / 100.0;
	s.nmsThreshold = objNmsSlider_->value() / 100.0;
	s.showLabels = showLabelsCheck_->isChecked();
	s.showConfidence = showConfidenceCheck_->isChecked();
	return s;
}

MaterialClassifySettings AiToolsPanel::materialClassifySettings() const {
	MaterialClassifySettings s;
	s.topK = topKSpin_->value();
	s.applySettings = applySettingsCheck_->isChecked();
	return s;
}

ColorizeSettings AiToolsPanel::colorizeSettings() const {
	ColorizeSettings s;
	s.saturation = saturationSlider_->value() / 100.0;
	s.autoWhiteBalance = autoWhiteBalanceCheck_->isChecked();
	return s;
}

InpaintSettings AiToolsPanel::inpaintSettings() const {
	InpaintSettings s;
	s.dilateRadius = dilateRadiusSlider_->value();
	s.useBrushMask = useBrushMaskCheck_->isChecked();
	return s;
}

VectorizeSettings AiToolsPanel::vectorizeSettings() const {
	VectorizeSettings s;
	s.simplifyLevel = simplifyCombo_->currentData().toInt();
	s.detectCorners = detectCornersCheck_->isChecked();
	s.smoothness = smoothnessSlider_->value() / 100.0;
	s.outputClosedPaths = closedPathsCheck_->isChecked();
	s.threshold = vecThresholdSlider_->value();
	s.autoThreshold = autoThresholdCheck_->isChecked();
	s.invert = invertCheck_->isChecked();
	s.cornerAngle = cornerAngleSlider_->value();
	s.minArea = speckleSlider_->value();
	s.thinEdges = thinEdgesCheck_->isChecked();
	return s;
}

// ═══════════════════════════════════════════════════════════════
// Tier 1 + Tier 2 page creators
// ═══════════════════════════════════════════════════════════════

QWidget* AiToolsPanel::createAutoNestPage() {
	autoNestPage_ = new QWidget(this);
	auto *layout = new QVBoxLayout(autoNestPage_);
	layout->setContentsMargins(0, 0, 0, 0);

	auto *group = new QGroupBox("Auto-Nest Settings", autoNestPage_);
	auto *form = new QFormLayout(group);
	form->setContentsMargins(8, 12, 8, 8);

	auto *info = new QLabel("Automatically arrange parts to minimize material waste.\n"
		"Select multiple shapes on the canvas, then click Apply.", this);
	info->setWordWrap(true);
	form->addRow(info);

	bedWidthSpin_ = new QDoubleSpinBox(this);
	bedWidthSpin_->setRange(10.0, 5000.0);
	bedWidthSpin_->setValue(300.0);
	bedWidthSpin_->setSuffix(" mm");
	bedWidthSpin_->setDecimals(1);
	bedWidthSpin_->setToolTip("Material sheet width.");
	form->addRow("Bed width:", bedWidthSpin_);

	bedHeightSpin_ = new QDoubleSpinBox(this);
	bedHeightSpin_->setRange(10.0, 5000.0);
	bedHeightSpin_->setValue(200.0);
	bedHeightSpin_->setSuffix(" mm");
	bedHeightSpin_->setDecimals(1);
	bedHeightSpin_->setToolTip("Material sheet height.");
	form->addRow("Bed height:", bedHeightSpin_);

	partSpacingSpin_ = new QDoubleSpinBox(this);
	partSpacingSpin_->setRange(0.0, 50.0);
	partSpacingSpin_->setValue(2.0);
	partSpacingSpin_->setSuffix(" mm");
	partSpacingSpin_->setDecimals(1);
	partSpacingSpin_->setToolTip("Minimum gap between parts.");
	form->addRow("Part spacing:", partSpacingSpin_);

	rotationStepCombo_ = new QComboBox(this);
	rotationStepCombo_->addItem("No rotation", 0);
	rotationStepCombo_->addItem("90\u00B0 steps", 90);
	rotationStepCombo_->addItem("45\u00B0 steps", 45);
	rotationStepCombo_->addItem("15\u00B0 steps", 15);
	rotationStepCombo_->addItem("1\u00B0 (fine)", 1);
	rotationStepCombo_->setCurrentIndex(1);
	rotationStepCombo_->setToolTip("Allow parts to rotate for tighter packing.");
	form->addRow("Rotation:", rotationStepCombo_);

	allowMirrorCheck_ = new QCheckBox("Allow mirror", this);
	allowMirrorCheck_->setChecked(false);
	allowMirrorCheck_->setToolTip("Allow flipped placements (not suitable for engrave-only parts with asymmetric detail).");
	form->addRow("", allowMirrorCheck_);

	layout->addWidget(group);
	layout->addStretch();

	connect(bedWidthSpin_, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, &AiToolsPanel::onSettingChanged);
	connect(bedHeightSpin_, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, &AiToolsPanel::onSettingChanged);
	connect(partSpacingSpin_, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, &AiToolsPanel::onSettingChanged);
	connect(rotationStepCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &AiToolsPanel::onSettingChanged);
	connect(allowMirrorCheck_, &QCheckBox::toggled, this, &AiToolsPanel::onSettingChanged);

	return autoNestPage_;
}

QWidget* AiToolsPanel::createEngraveDepthPage() {
	engraveDepthPage_ = new QWidget(this);
	auto *layout = new QVBoxLayout(engraveDepthPage_);
	layout->setContentsMargins(0, 0, 0, 0);

	auto *group = new QGroupBox("Engrave Optimizer", engraveDepthPage_);
	auto *form = new QFormLayout(group);
	form->setContentsMargins(8, 12, 8, 8);

	auto *info = new QLabel("Convert a photo into a laser-optimized grayscale depth map for 3D engraving.", this);
	info->setWordWrap(true);
	form->addRow(info);

	// Gamma
	auto *gammaLayout = new QHBoxLayout();
	edGammaSlider_ = new QSlider(Qt::Horizontal, this);
	edGammaSlider_->setRange(20, 500);
	edGammaSlider_->setValue(100);
	edGammaSlider_->setToolTip("Gamma curve: <1.0 brightens midtones, >1.0 deepens shadows.");
	edGammaLabel_ = new QLabel("1.00", this);
	edGammaLabel_->setFixedWidth(40);
	gammaLayout->addWidget(edGammaSlider_);
	gammaLayout->addWidget(edGammaLabel_);
	form->addRow("Gamma:", gammaLayout);

	// Contrast
	auto *contrastLayout = new QHBoxLayout();
	edContrastSlider_ = new QSlider(Qt::Horizontal, this);
	edContrastSlider_->setRange(0, 300);
	edContrastSlider_->setValue(100);
	edContrastSlider_->setToolTip("Contrast multiplier. 1.0 = unchanged.");
	edContrastLabel_ = new QLabel("1.00", this);
	edContrastLabel_->setFixedWidth(40);
	contrastLayout->addWidget(edContrastSlider_);
	contrastLayout->addWidget(edContrastLabel_);
	form->addRow("Contrast:", contrastLayout);

	// Sharpness
	auto *sharpLayout = new QHBoxLayout();
	edSharpnessSlider_ = new QSlider(Qt::Horizontal, this);
	edSharpnessSlider_->setRange(0, 200);
	edSharpnessSlider_->setValue(50);
	edSharpnessSlider_->setToolTip("Unsharp mask strength to bring out fine detail.");
	edSharpnessLabel_ = new QLabel("0.50", this);
	edSharpnessLabel_->setFixedWidth(40);
	sharpLayout->addWidget(edSharpnessSlider_);
	sharpLayout->addWidget(edSharpnessLabel_);
	form->addRow("Sharpness:", sharpLayout);

	// Relief levels
	edReliefCombo_ = new QComboBox(this);
	edReliefCombo_->addItem("Continuous (smooth)", 0);
	edReliefCombo_->addItem("4 levels", 4);
	edReliefCombo_->addItem("8 levels", 8);
	edReliefCombo_->addItem("16 levels", 16);
	edReliefCombo_->addItem("32 levels", 32);
	edReliefCombo_->setToolTip("Quantize to discrete depth bands for a layered relief effect.");
	form->addRow("Relief bands:", edReliefCombo_);

	edInvertCheck_ = new QCheckBox("Invert", this);
	edInvertCheck_->setToolTip("Invert so darker areas correspond to deeper engraving.");
	form->addRow("", edInvertCheck_);

	edWoodTypeCombo_ = new QComboBox(this);
	edWoodTypeCombo_->addItem("Light Birch");
	edWoodTypeCombo_->addItem("Medium Maple");
	edWoodTypeCombo_->addItem("Dark Walnut");
	edWoodTypeCombo_->setToolTip("Wood tone for the burn-preview simulation.");
	form->addRow("Preview wood:", edWoodTypeCombo_);

	layout->addWidget(group);
	layout->addStretch();

	connect(edGammaSlider_, &QSlider::valueChanged, this, [this](int v) { edGammaLabel_->setText(QString::number(v / 100.0, 'f', 2)); });
	connect(edContrastSlider_, &QSlider::valueChanged, this, [this](int v) { edContrastLabel_->setText(QString::number(v / 100.0, 'f', 2)); });
	connect(edSharpnessSlider_, &QSlider::valueChanged, this, [this](int v) { edSharpnessLabel_->setText(QString::number(v / 100.0, 'f', 2)); });
	connect(edGammaSlider_, &QSlider::sliderReleased, this, &AiToolsPanel::onSettingChanged);
	connect(edContrastSlider_, &QSlider::sliderReleased, this, &AiToolsPanel::onSettingChanged);
	connect(edSharpnessSlider_, &QSlider::sliderReleased, this, &AiToolsPanel::onSettingChanged);
	connect(edReliefCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &AiToolsPanel::onSettingChanged);
	connect(edInvertCheck_, &QCheckBox::toggled, this, &AiToolsPanel::onSettingChanged);
	connect(edWoodTypeCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &AiToolsPanel::onSettingChanged);

	return engraveDepthPage_;
}

QWidget* AiToolsPanel::createAutoLayerSepPage() {
	autoLayerSepPage_ = new QWidget(this);
	auto *layout = new QVBoxLayout(autoLayerSepPage_);
	layout->setContentsMargins(0, 0, 0, 0);

	auto *group = new QGroupBox("Auto Layer Separation", autoLayerSepPage_);
	auto *form = new QFormLayout(group);
	form->setContentsMargins(8, 12, 8, 8);

	auto *info = new QLabel("Automatically separate an imported image or design into Cut, Engrave, and Score layers.", this);
	info->setWordWrap(true);
	form->addRow(info);

	// Edge threshold
	auto *threshLayout = new QHBoxLayout();
	alEdgeThreshSlider_ = new QSlider(Qt::Horizontal, this);
	alEdgeThreshSlider_->setRange(10, 200);
	alEdgeThreshSlider_->setValue(50);
	alEdgeThreshSlider_->setToolTip("Sobel edge detection threshold. Lower = more edges detected.");
	alEdgeThreshLabel_ = new QLabel("50", this);
	alEdgeThreshLabel_->setFixedWidth(36);
	threshLayout->addWidget(alEdgeThreshSlider_);
	threshLayout->addWidget(alEdgeThreshLabel_);
	form->addRow("Edge threshold:", threshLayout);

	alErosionCombo_ = new QComboBox(this);
	for (int i = 0; i <= 5; ++i)
		alErosionCombo_->addItem(QString::number(i), i);
	alErosionCombo_->setCurrentIndex(1);
	alErosionCombo_->setToolTip("Erosion passes to distinguish thin lines (Score) from thick lines (Cut).");
	form->addRow("Erosion passes:", alErosionCombo_);

	alMinScoreWidthSpin_ = new QDoubleSpinBox(this);
	alMinScoreWidthSpin_->setRange(0.1, 5.0);
	alMinScoreWidthSpin_->setValue(0.5);
	alMinScoreWidthSpin_->setSuffix(" mm");
	alMinScoreWidthSpin_->setDecimals(1);
	alMinScoreWidthSpin_->setToolTip("Lines thinner than this are classified as Score.");
	form->addRow("Score threshold:", alMinScoreWidthSpin_);

	alMinEngraveAreaSpin_ = new QSpinBox(this);
	alMinEngraveAreaSpin_->setRange(10, 10000);
	alMinEngraveAreaSpin_->setValue(100);
	alMinEngraveAreaSpin_->setSuffix(" px");
	alMinEngraveAreaSpin_->setToolTip("Minimum filled region area to be classified as an Engrave zone.");
	form->addRow("Min engrave area:", alMinEngraveAreaSpin_);

	layout->addWidget(group);
	layout->addStretch();

	connect(alEdgeThreshSlider_, &QSlider::valueChanged, this, [this](int v) { alEdgeThreshLabel_->setText(QString::number(v)); });
	connect(alEdgeThreshSlider_, &QSlider::sliderReleased, this, &AiToolsPanel::onSettingChanged);
	connect(alErosionCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &AiToolsPanel::onSettingChanged);
	connect(alMinScoreWidthSpin_, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, &AiToolsPanel::onSettingChanged);
	connect(alMinEngraveAreaSpin_, QOverload<int>::of(&QSpinBox::valueChanged), this, &AiToolsPanel::onSettingChanged);

	return autoLayerSepPage_;
}

QWidget* AiToolsPanel::createPortraitEngravePage() {
	portraitEngravePage_ = new QWidget(this);
	auto *layout = new QVBoxLayout(portraitEngravePage_);
	layout->setContentsMargins(0, 0, 0, 0);

	auto *group = new QGroupBox("Portrait Engrave Optimizer", portraitEngravePage_);
	auto *form = new QFormLayout(group);
	form->setContentsMargins(8, 12, 8, 8);

	auto *info = new QLabel("Optimize a portrait photo for laser engraving with face-aware dithering and contrast.", this);
	info->setWordWrap(true);
	form->addRow(info);

	peAlgorithmCombo_ = new QComboBox(this);
	peAlgorithmCombo_->addItem("Floyd\u2013Steinberg", 0);
	peAlgorithmCombo_->addItem("Jarvis\u2013Judice\u2013Ninke", 1);
	peAlgorithmCombo_->addItem("Stucki", 2);
	peAlgorithmCombo_->addItem("Ordered 4\u00D74", 3);
	peAlgorithmCombo_->setToolTip("Dithering algorithm. Floyd-Steinberg is fast; Jarvis produces the smoothest gradients.");
	form->addRow("Dither:", peAlgorithmCombo_);

	// Face boost
	auto *fbLayout = new QHBoxLayout();
	peFaceBoostSlider_ = new QSlider(Qt::Horizontal, this);
	peFaceBoostSlider_->setRange(100, 300);
	peFaceBoostSlider_->setValue(150);
	peFaceBoostSlider_->setToolTip("Extra contrast applied to detected face regions (1.0 = none, 3.0 = maximum).");
	peFaceBoostLabel_ = new QLabel("1.50", this);
	peFaceBoostLabel_->setFixedWidth(40);
	fbLayout->addWidget(peFaceBoostSlider_);
	fbLayout->addWidget(peFaceBoostLabel_);
	form->addRow("Face boost:", fbLayout);

	// Sharpness
	auto *sharpLayout = new QHBoxLayout();
	peSharpnessSlider_ = new QSlider(Qt::Horizontal, this);
	peSharpnessSlider_->setRange(0, 200);
	peSharpnessSlider_->setValue(50);
	peSharpnessSlider_->setToolTip("Pre-engrave sharpening to bring out fine detail.");
	peSharpnessLabel_ = new QLabel("0.50", this);
	peSharpnessLabel_->setFixedWidth(40);
	sharpLayout->addWidget(peSharpnessSlider_);
	sharpLayout->addWidget(peSharpnessLabel_);
	form->addRow("Sharpness:", sharpLayout);

	// Brightness
	auto *brightLayout = new QHBoxLayout();
	peBrightnessSlider_ = new QSlider(Qt::Horizontal, this);
	peBrightnessSlider_->setRange(-100, 100);
	peBrightnessSlider_->setValue(0);
	peBrightnessSlider_->setToolTip("Overall brightness adjustment (-1.0 darker, +1.0 brighter).");
	peBrightnessLabel_ = new QLabel("0.00", this);
	peBrightnessLabel_->setFixedWidth(40);
	brightLayout->addWidget(peBrightnessSlider_);
	brightLayout->addWidget(peBrightnessLabel_);
	form->addRow("Brightness:", brightLayout);

	// Contrast
	auto *contrastLayout = new QHBoxLayout();
	peContrastSlider_ = new QSlider(Qt::Horizontal, this);
	peContrastSlider_->setRange(0, 300);
	peContrastSlider_->setValue(100);
	peContrastSlider_->setToolTip("Overall contrast multiplier (1.0 = unchanged).");
	peContrastLabel_ = new QLabel("1.00", this);
	peContrastLabel_->setFixedWidth(40);
	contrastLayout->addWidget(peContrastSlider_);
	contrastLayout->addWidget(peContrastLabel_);
	form->addRow("Contrast:", contrastLayout);

	peInvertCheck_ = new QCheckBox("Invert for laser (dark = burn)", this);
	peInvertCheck_->setChecked(true);
	peInvertCheck_->setToolTip("Invert the output so dark pixels correspond to laser-on. Required for most materials.");
	form->addRow("", peInvertCheck_);

	peWoodTypeCombo_ = new QComboBox(this);
	peWoodTypeCombo_->addItem("Light Birch");
	peWoodTypeCombo_->addItem("Medium Maple");
	peWoodTypeCombo_->addItem("Dark Walnut");
	peWoodTypeCombo_->setToolTip("Wood tone for the burn-preview simulation.");
	form->addRow("Preview wood:", peWoodTypeCombo_);

	layout->addWidget(group);
	layout->addStretch();

	connect(peFaceBoostSlider_, &QSlider::valueChanged, this, [this](int v) { peFaceBoostLabel_->setText(QString::number(v / 100.0, 'f', 2)); });
	connect(peSharpnessSlider_, &QSlider::valueChanged, this, [this](int v) { peSharpnessLabel_->setText(QString::number(v / 100.0, 'f', 2)); });
	connect(peBrightnessSlider_, &QSlider::valueChanged, this, [this](int v) { peBrightnessLabel_->setText(QString::number(v / 100.0, 'f', 2)); });
	connect(peContrastSlider_, &QSlider::valueChanged, this, [this](int v) { peContrastLabel_->setText(QString::number(v / 100.0, 'f', 2)); });
	connect(peAlgorithmCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &AiToolsPanel::onSettingChanged);
	connect(peFaceBoostSlider_, &QSlider::sliderReleased, this, &AiToolsPanel::onSettingChanged);
	connect(peSharpnessSlider_, &QSlider::sliderReleased, this, &AiToolsPanel::onSettingChanged);
	connect(peBrightnessSlider_, &QSlider::sliderReleased, this, &AiToolsPanel::onSettingChanged);
	connect(peContrastSlider_, &QSlider::sliderReleased, this, &AiToolsPanel::onSettingChanged);
	connect(peInvertCheck_, &QCheckBox::toggled, this, &AiToolsPanel::onSettingChanged);
	connect(peWoodTypeCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &AiToolsPanel::onSettingChanged);

	return portraitEngravePage_;
}

QWidget* AiToolsPanel::createKerfCompPage() {
	kerfCompPage_ = new QWidget(this);
	auto *layout = new QVBoxLayout(kerfCompPage_);
	layout->setContentsMargins(0, 0, 0, 0);

	auto *group = new QGroupBox("Kerf Compensation", kerfCompPage_);
	auto *form = new QFormLayout(group);
	form->setContentsMargins(8, 12, 8, 8);

	auto *info = new QLabel("Offset cut paths inward/outward to compensate for the laser beam width (kerf).\n"
		"Ensures parts fit together precisely.", this);
	info->setWordWrap(true);
	form->addRow(info);

	kcAutoDetectCheck_ = new QCheckBox("Auto-detect kerf from laser settings", this);
	kcAutoDetectCheck_->setChecked(true);
	kcAutoDetectCheck_->setToolTip("Estimate kerf width from your current laser power and speed.");
	form->addRow("", kcAutoDetectCheck_);

	kcKerfWidthSpin_ = new QDoubleSpinBox(this);
	kcKerfWidthSpin_->setRange(0.01, 2.0);
	kcKerfWidthSpin_->setValue(0.15);
	kcKerfWidthSpin_->setSuffix(" mm");
	kcKerfWidthSpin_->setDecimals(2);
	kcKerfWidthSpin_->setSingleStep(0.01);
	kcKerfWidthSpin_->setToolTip("Manual kerf width override (the width of material the laser removes).");
	form->addRow("Kerf width:", kcKerfWidthSpin_);

	kcPowerSpin_ = new QDoubleSpinBox(this);
	kcPowerSpin_->setRange(1.0, 100.0);
	kcPowerSpin_->setValue(50.0);
	kcPowerSpin_->setSuffix(" %");
	kcPowerSpin_->setDecimals(1);
	kcPowerSpin_->setToolTip("Laser power (for auto kerf detection).");
	form->addRow("Power:", kcPowerSpin_);

	kcSpeedSpin_ = new QDoubleSpinBox(this);
	kcSpeedSpin_->setRange(1.0, 50000.0);
	kcSpeedSpin_->setValue(1000.0);
	kcSpeedSpin_->setSuffix(" mm/min");
	kcSpeedSpin_->setDecimals(0);
	kcSpeedSpin_->setToolTip("Cutting speed (for auto kerf detection).");
	form->addRow("Speed:", kcSpeedSpin_);

	layout->addWidget(group);
	layout->addStretch();

	connect(kcAutoDetectCheck_, &QCheckBox::toggled, this, [this](bool on) {
		kcKerfWidthSpin_->setEnabled(!on);
		kcPowerSpin_->setEnabled(on);
		kcSpeedSpin_->setEnabled(on);
	});
	kcKerfWidthSpin_->setEnabled(false);
	kcPowerSpin_->setEnabled(true);
	kcSpeedSpin_->setEnabled(true);

	connect(kcAutoDetectCheck_, &QCheckBox::toggled, this, &AiToolsPanel::onSettingChanged);
	connect(kcKerfWidthSpin_, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, &AiToolsPanel::onSettingChanged);
	connect(kcPowerSpin_, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, &AiToolsPanel::onSettingChanged);
	connect(kcSpeedSpin_, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, &AiToolsPanel::onSettingChanged);

	return kerfCompPage_;
}

QWidget* AiToolsPanel::createLithophanePage() {
	lithophanePage_ = new QWidget(this);
	auto *layout = new QVBoxLayout(lithophanePage_);
	layout->setContentsMargins(0, 0, 0, 0);

	auto *group = new QGroupBox("Photo \u2192 Lithophane", lithophanePage_);
	auto *form = new QFormLayout(group);
	form->setContentsMargins(8, 12, 8, 8);

	auto *info = new QLabel("Convert a photo to a lithophane heightmap for backlit acrylic, 3D-printed, or CNC-routed displays.", this);
	info->setWordWrap(true);
	form->addRow(info);

	ltMinThickSpin_ = new QDoubleSpinBox(this);
	ltMinThickSpin_->setRange(0.1, 2.0);
	ltMinThickSpin_->setValue(0.4);
	ltMinThickSpin_->setSuffix(" mm");
	ltMinThickSpin_->setDecimals(1);
	ltMinThickSpin_->setToolTip("Minimum thickness (brightest areas). Must be thin enough for light to pass through.");
	form->addRow("Min thickness:", ltMinThickSpin_);

	ltMaxThickSpin_ = new QDoubleSpinBox(this);
	ltMaxThickSpin_->setRange(1.0, 10.0);
	ltMaxThickSpin_->setValue(3.0);
	ltMaxThickSpin_->setSuffix(" mm");
	ltMaxThickSpin_->setDecimals(1);
	ltMaxThickSpin_->setToolTip("Maximum thickness (darkest areas). Must be thick enough to fully block light.");
	form->addRow("Max thickness:", ltMaxThickSpin_);

	ltQuantizeCombo_ = new QComboBox(this);
	ltQuantizeCombo_->addItem("Continuous", 0);
	ltQuantizeCombo_->addItem("8 levels", 8);
	ltQuantizeCombo_->addItem("16 levels", 16);
	ltQuantizeCombo_->addItem("32 levels", 32);
	ltQuantizeCombo_->addItem("64 levels", 64);
	ltQuantizeCombo_->setCurrentIndex(2);
	ltQuantizeCombo_->setToolTip("Quantize depth to discrete steps (simulates CNC or 3D-print layer height).");
	form->addRow("Depth levels:", ltQuantizeCombo_);

	ltBlurCombo_ = new QComboBox(this);
	for (int i = 0; i <= 5; ++i)
		ltBlurCombo_->addItem(i == 0 ? "None" : QString("Radius %1").arg(i), i);
	ltBlurCombo_->setCurrentIndex(1);
	ltBlurCombo_->setToolTip("Post-blur smoothing to avoid sharp transitions.");
	form->addRow("Smoothing:", ltBlurCombo_);

	ltBorderCheck_ = new QCheckBox("Add solid border frame", this);
	ltBorderCheck_->setChecked(true);
	ltBorderCheck_->setToolTip("Add a full-thickness border around the lithophane for structural rigidity.");
	form->addRow("", ltBorderCheck_);

	ltBorderWidthSpin_ = new QDoubleSpinBox(this);
	ltBorderWidthSpin_->setRange(0.5, 10.0);
	ltBorderWidthSpin_->setValue(2.0);
	ltBorderWidthSpin_->setSuffix(" mm");
	ltBorderWidthSpin_->setDecimals(1);
	ltBorderWidthSpin_->setToolTip("Border frame width.");
	form->addRow("Border width:", ltBorderWidthSpin_);

	layout->addWidget(group);
	layout->addStretch();

	connect(ltBorderCheck_, &QCheckBox::toggled, this, [this](bool on) {
		ltBorderWidthSpin_->setEnabled(on);
	});
	connect(ltMinThickSpin_, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, &AiToolsPanel::onSettingChanged);
	connect(ltMaxThickSpin_, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, &AiToolsPanel::onSettingChanged);
	connect(ltQuantizeCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &AiToolsPanel::onSettingChanged);
	connect(ltBlurCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &AiToolsPanel::onSettingChanged);
	connect(ltBorderCheck_, &QCheckBox::toggled, this, &AiToolsPanel::onSettingChanged);
	connect(ltBorderWidthSpin_, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, &AiToolsPanel::onSettingChanged);

	return lithophanePage_;
}

// ═══════════════════════════════════════════════════════════════
// Tier 1 + Tier 2 settings getters
// ═══════════════════════════════════════════════════════════════

AutoNestSettings AiToolsPanel::autoNestSettings() const {
	AutoNestSettings s;
	s.bedWidth = bedWidthSpin_->value();
	s.bedHeight = bedHeightSpin_->value();
	s.partSpacing = partSpacingSpin_->value();
	s.rotationStep = rotationStepCombo_->currentData().toInt();
	s.allowMirror = allowMirrorCheck_->isChecked();
	return s;
}

EngraveDepthSettings AiToolsPanel::engraveDepthSettings() const {
	EngraveDepthSettings s;
	s.gamma = edGammaSlider_->value() / 100.0;
	s.contrast = edContrastSlider_->value() / 100.0;
	s.sharpness = edSharpnessSlider_->value() / 100.0;
	s.reliefLevels = edReliefCombo_->currentData().toInt();
	s.invert = edInvertCheck_->isChecked();
	s.woodType = edWoodTypeCombo_->currentIndex();
	return s;
}

AutoLayerSepSettings AiToolsPanel::autoLayerSepSettings() const {
	AutoLayerSepSettings s;
	s.edgeThreshold = alEdgeThreshSlider_->value();
	s.erosionPasses = alErosionCombo_->currentData().toInt();
	s.minScoreWidth = alMinScoreWidthSpin_->value();
	s.minEngraveArea = alMinEngraveAreaSpin_->value();
	return s;
}

PortraitEngraveSettings AiToolsPanel::portraitEngraveSettings() const {
	PortraitEngraveSettings s;
	s.ditherMode = static_cast<PortraitEngraveSettings::DitherMode>(peAlgorithmCombo_->currentData().toInt());
	s.faceBoost = peFaceBoostSlider_->value() / 100.0;
	s.sharpness = peSharpnessSlider_->value() / 100.0;
	s.brightness = peBrightnessSlider_->value() / 100.0;
	s.contrast = peContrastSlider_->value() / 100.0;
	s.invert = peInvertCheck_->isChecked();
	s.woodType = peWoodTypeCombo_->currentIndex();
	return s;
}

KerfCompSettings AiToolsPanel::kerfCompSettings() const {
	KerfCompSettings s;
	s.kerfWidth = kcKerfWidthSpin_->value();
	s.autoDetect = kcAutoDetectCheck_->isChecked();
	s.laserPower = kcPowerSpin_->value();
	s.laserSpeed = kcSpeedSpin_->value();
	return s;
}

LithophaneSettings AiToolsPanel::lithophaneSettings() const {
	LithophaneSettings s;
	s.minThickness = ltMinThickSpin_->value();
	s.maxThickness = ltMaxThickSpin_->value();
	s.quantizeLevels = ltQuantizeCombo_->currentData().toInt();
	s.blurRadius = ltBlurCombo_->currentData().toInt();
	s.addBorder = ltBorderCheck_->isChecked();
	s.borderWidth = ltBorderWidthSpin_->value();
	return s;
}

void AiToolsPanel::setImageSelected(bool selected) {
	imageSelected_ = selected;
	applyBtn_->setEnabled(selected);
	cancelBtn_->setEnabled(selected);
}

void AiToolsPanel::setVectorizeStats(int contours, int nodes, bool fallback) {
	if (!vecStatsLabel_) return;
	QString text = QStringLiteral("%1 contours, %2 nodes").arg(contours).arg(nodes);
	if (fallback)
		text += QStringLiteral("  \u2022  Basic mode (no AI model)");
	vecStatsLabel_->setText(text);
}

void AiToolsPanel::setMaterialResult(const QString &result) {
	if (!materialResultLabel_) return;
	materialResultLabel_->setText(result);
}

void AiToolsPanel::setProcessingMode(const QString &mode) {
	if (!processingModeLabel_) return;
	if (mode.isEmpty()) {
		processingModeLabel_->hide();
	} else {
		processingModeLabel_->setText(mode);
		processingModeLabel_->show();
	}
}

void AiToolsPanel::setPreviewImage(const QImage &original, const QImage &processed) {
	Q_UNUSED(original);
	Q_UNUSED(processed);
}

void AiToolsPanel::setOriginalPreview(const QPixmap &pix) {
	Q_UNUSED(pix);
}

void AiToolsPanel::setProcessedPreview(const QPixmap &pix) {
	Q_UNUSED(pix);
}

void AiToolsPanel::updateAiStatus() {
	if (!statusLabel_) return;

	// Check if ONNX Runtime is available
#ifdef LASERAPP_USE_ONNXRUNTIME
	// Check for model files
	const QString u2netPath = laserapp::ai::AiModelRunner::instance().defaultU2NetModelPath();
	const QString upscalePath = laserapp::ai::AiModelRunner::instance().defaultUpscale2xModelPath();
	
	bool hasU2Net = QFileInfo::exists(u2netPath);
	bool hasUpscale = QFileInfo::exists(upscalePath);
	
	if (hasU2Net && hasUpscale) {
		statusLabel_->setText("AI models: Available");
		statusLabel_->setStyleSheet("QLabel { color: #0a0; }");
	} else if (hasU2Net || hasUpscale) {
		statusLabel_->setText("AI models: Partial");
		statusLabel_->setStyleSheet("QLabel { color: #880; }");
	} else {
		statusLabel_->setText("AI models: Fallback CPU");
		statusLabel_->setStyleSheet("QLabel { color: #888; font-style: italic; }");
	}
#else
	statusLabel_->setText("AI models: CPU only");
	statusLabel_->setStyleSheet("QLabel { color: #888; font-style: italic; }");
#endif
}

} // namespace laserapp::ai
