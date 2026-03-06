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
	operationCombo_->addItem("Face Enhance", static_cast<int>(Operation::FaceEnhance));
	operationCombo_->addItem("Text Detection (OCR)", static_cast<int>(Operation::TextDetection));
	operationCombo_->addItem("Object Detection (YOLO)", static_cast<int>(Operation::ObjectDetection));
	operationCombo_->addItem("Object Segmentation", static_cast<int>(Operation::ObjectSegmentation));
	operationCombo_->addItem("Material Classify", static_cast<int>(Operation::MaterialClassify));
	operationCombo_->addItem("Colorize", static_cast<int>(Operation::Colorize));
	operationCombo_->addItem("Inpaint (Remove)", static_cast<int>(Operation::Inpaint));
	operationCombo_->addItem("AI Vectorize", static_cast<int>(Operation::Vectorize));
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

	mainLayout->addWidget(settingsStack_);

	// Separator
	auto *separator = new QFrame(this);
	separator->setFrameShape(QFrame::HLine);
	separator->setFrameShadow(QFrame::Sunken);
	mainLayout->addWidget(separator);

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
	upForm->addRow("", enhanceDetailsCheck_);

	denoiseFirstCheck_ = new QCheckBox("Denoise before upscaling", this);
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

	auto *group = new QGroupBox("Text Detection (OCR)", textPage_);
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

	convertToVectorCheck_ = new QCheckBox("Convert text to vector paths", this);
	convertToVectorCheck_->setToolTip("Create vector outlines from detected text for laser cutting.");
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

	inpaintInfoLabel_ = new QLabel("Remove unwanted objects from images.\nUse the brush tool to paint over areas to remove.", this);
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

	useBrushMaskCheck_ = new QCheckBox("Use brush tool for mask", this);
	useBrushMaskCheck_->setChecked(true);
	useBrushMaskCheck_->setToolTip("Paint mask interactively with brush tool.");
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

	simplifyCombo_ = new QComboBox(this);
	simplifyCombo_->addItem("None", 0);
	simplifyCombo_->addItem("Light", 1);
	simplifyCombo_->addItem("Medium", 2);
	simplifyCombo_->addItem("Heavy", 3);
	simplifyCombo_->setCurrentIndex(2);
	simplifyCombo_->setToolTip("Path simplification level to reduce node count.");
	form->addRow("Simplify:", simplifyCombo_);

	detectCornersCheck_ = new QCheckBox("Preserve sharp corners", this);
	detectCornersCheck_->setChecked(true);
	detectCornersCheck_->setToolTip("Keep sharp corners during path smoothing.");
	form->addRow("", detectCornersCheck_);

	auto *smoothLayout = new QHBoxLayout();
	smoothnessSlider_ = new QSlider(Qt::Horizontal, this);
	smoothnessSlider_->setRange(0, 100);
	smoothnessSlider_->setValue(50);
	smoothnessSlider_->setToolTip("Curve smoothness. Higher = rounder curves.");
	smoothnessLabel_ = new QLabel("50%", this);
	smoothnessLabel_->setFixedWidth(40);
	smoothLayout->addWidget(smoothnessSlider_);
	smoothLayout->addWidget(smoothnessLabel_);
	form->addRow("Smoothness:", smoothLayout);

	closedPathsCheck_ = new QCheckBox("Output closed paths", this);
	closedPathsCheck_->setChecked(true);
	closedPathsCheck_->setToolTip("Close open path endpoints.");
	form->addRow("", closedPathsCheck_);

	layout->addWidget(group);
	layout->addStretch();

	connect(simplifyCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &AiToolsPanel::onSettingChanged);
	connect(detectCornersCheck_, &QCheckBox::toggled, this, &AiToolsPanel::onSettingChanged);
	connect(smoothnessSlider_, &QSlider::valueChanged, this, [this](int val) {
		smoothnessLabel_->setText(QString("%1%").arg(val));
	});
	connect(smoothnessSlider_, &QSlider::sliderReleased, this, &AiToolsPanel::onSettingChanged);
	connect(closedPathsCheck_, &QCheckBox::toggled, this, &AiToolsPanel::onSettingChanged);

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
	// Auto-preview if enabled
	if (showPreviewCheck_->isChecked() && onPreviewRequested) {
		onPreviewRequested(currentOperation());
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
	return s;
}

void AiToolsPanel::setImageSelected(bool selected) {
	imageSelected_ = selected;
	applyBtn_->setEnabled(selected);
	cancelBtn_->setEnabled(selected);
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
