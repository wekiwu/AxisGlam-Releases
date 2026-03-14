// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include <QWidget>
#include <QComboBox>
#include <QSlider>
#include <QSpinBox>
#include <QDoubleSpinBox>
#include <QCheckBox>
#include <QPushButton>
#include <QLabel>
#include <QGroupBox>
#include <QStackedWidget>
#include <QImage>
#include <QPainterPath>
#include <functional>

#include "ai/ai_model_runner.h"

namespace laserapp::ai {

// Settings for AI background removal
struct BackgroundRemovalSettings {
	double threshold = 0.5;        // Mask cutoff threshold (0.0-1.0)
	double edgeSoftness = 0.0;     // Edge feathering in pixels (0-20)
	bool invertMask = false;       // Invert the mask (remove foreground)
	bool preserveEdges = true;     // Preserve edge detail
	int refinementPasses = 0;      // Post-processing refinement (0-3)
};

// Settings for AI upscaling
struct UpscaleSettings {
	int scaleFactor = 2;           // 2x or 4x (if models available)
	bool enhanceDetails = true;    // Apply detail enhancement
	bool denoiseFirst = false;     // Denoise before upscaling
};

// Settings for AI denoising
struct DenoiseSettings {
	int strength = 50;             // 0-100
	bool preserveDetails = true;
	bool colorDenoise = true;
};

// Settings for style transfer
struct StyleTransferSettings {
	enum class Style { Sketch, Woodcut, Stipple, LineArt, Watercolor, OilPaint, Cartoon, Pencil };
	Style style = Style::Sketch;
	double strength = 0.8;
	bool preserveColors = false;
};

// Settings for depth estimation
struct DepthEstimationSettings {
	enum class Mode {
		Luminance,
		Edges,
		Monocular,
		Relief3D
	};
	Mode mode = Mode::Luminance;
	bool invert = false;
	bool normalize = true;
	double contrast = 1.0;
	bool colorize = false;
};

// Settings for face enhancement
struct FaceEnhanceSettings {
	bool detectOnly = false;
	double enhanceStrength = 0.7;
	bool upscaleFaces = true;
	bool restoreDetails = true;
};

// Settings for OCR
struct OcrSettings {
	bool detectBoxesOnly = false;
	double confidenceThreshold = 0.5;
	bool straightenText = true;
	bool convertToVector = false;
};

// Settings for YOLO object detection
struct ObjectDetectionSettings {
	float confidenceThreshold = 0.5f;
	float nmsThreshold = 0.45f;
	QVector<int> classFilter; // Empty = detect all classes
	bool showLabels = true;
	bool showConfidence = true;
};

// Settings for object segmentation
struct SegmentationSettings {
	int maxObjects = 10;
	double confidenceThreshold = 0.5;
	bool outputMasks = true;
	bool autoSelectLargest = true;
};

// Settings for material classification
struct MaterialClassifySettings {
	int topK = 3;
	bool applySettings = false;    // Auto-apply suggested laser settings
};

// Settings for colorization
struct ColorizeSettings {
	double saturation = 1.0;
	bool autoWhiteBalance = true;
};

// Settings for inpainting
struct InpaintSettings {
	double dilateRadius = 2.0;
	bool useBrushMask = true;      // Use brush tool for mask
};

// Settings for AI vectorization
struct VectorizeSettings {
	int simplifyLevel = 2;
	bool detectCorners = true;
	double smoothness = 0.5;
	bool outputClosedPaths = true;
};

class AiToolsPanel : public QWidget {
	Q_OBJECT

public:
	explicit AiToolsPanel(QWidget *parent = nullptr);
	~AiToolsPanel() override = default;

	// Current operation type
	enum class Operation {
		BackgroundRemoval,
		Upscale,
		Denoise,
		StyleTransfer,
		DepthEstimation,
		FaceEnhance,
		TextDetection,
		ObjectDetection,
		ObjectSegmentation,
		MaterialClassify,
		Colorize,
		Inpaint,
		Vectorize,
	};

	Operation currentOperation() const;
	void setCurrentOperation(Operation op);

	// Settings getters
	BackgroundRemovalSettings backgroundRemovalSettings() const;
	UpscaleSettings upscaleSettings() const;
	DenoiseSettings denoiseSettings() const;
	StyleTransferSettings styleTransferSettings() const;
	DepthEstimationSettings depthEstimationSettings() const;
	FaceEnhanceSettings faceEnhanceSettings() const;
	OcrSettings ocrSettings() const;
	ObjectDetectionSettings objectDetectionSettings() const;
	SegmentationSettings segmentationSettings() const;
	MaterialClassifySettings materialClassifySettings() const;
	ColorizeSettings colorizeSettings() const;
	InpaintSettings inpaintSettings() const;
	VectorizeSettings vectorizeSettings() const;

	// Enable/disable based on selection
	void setImageSelected(bool selected);
	void setPreviewImage(const QImage &original, const QImage &processed = QImage());
	void setOriginalPreview(const QPixmap &pix);
	void setProcessedPreview(const QPixmap &pix);

	// Check if live preview is enabled
	bool isLivePreviewEnabled() const;
	bool preferFreeLocalAi() const;
	void setPreferFreeLocalAi(bool preferFreeLocal);
	
	// Callbacks
	std::function<void(Operation)> onApplyRequested;
	std::function<void(Operation)> onPreviewRequested;
	std::function<void(Operation)> onOperationChanged;
	std::function<void()> onSettingsChanged;
	std::function<void()> onCancelRequested;

signals:
	void applyRequested();
	void previewRequested();
	void cancelRequested();
	void operationChanged(Operation op);
	void settingsChanged();

private slots:
	void onOperationComboChanged(int index);
	void onSettingChanged();
	void onApplyClicked();
	void onPreviewClicked();
	void onCancelClicked();

private:
	void setupUi();
	void updateSettingsVisibility();
	void updateAiStatus();
	QWidget* createBackgroundRemovalPage();
	QWidget* createUpscalePage();
	QWidget* createDenoisePage();
	QWidget* createStyleTransferPage();
	QWidget* createDepthEstimationPage();
	QWidget* createFaceEnhancePage();
	QWidget* createTextDetectionPage();
	QWidget* createObjectDetectionPage();
	QWidget* createSegmentationPage();
	QWidget* createMaterialClassifyPage();
	QWidget* createColorizePage();
	QWidget* createInpaintPage();
	QWidget* createVectorizePage();

	// Operation selection
	QComboBox *operationCombo_ = nullptr;
	QLabel *statusLabel_ = nullptr;
	QCheckBox *preferFreeLocalAiCheck_ = nullptr;
	QLabel *aiCostHintLabel_ = nullptr;
	QStackedWidget *settingsStack_ = nullptr;

	// Background removal settings
	QWidget *bgRemovalPage_ = nullptr;
	QSlider *thresholdSlider_ = nullptr;
	QLabel *thresholdValueLabel_ = nullptr;
	QSlider *edgeSoftnessSlider_ = nullptr;
	QLabel *edgeSoftnessValueLabel_ = nullptr;
	QCheckBox *invertMaskCheck_ = nullptr;
	QCheckBox *preserveEdgesCheck_ = nullptr;
	QComboBox *refinementCombo_ = nullptr;

	// Upscale settings
	QWidget *upscalePage_ = nullptr;
	QComboBox *scaleFactorCombo_ = nullptr;
	QCheckBox *enhanceDetailsCheck_ = nullptr;
	QCheckBox *denoiseFirstCheck_ = nullptr;

	// Denoise settings
	QWidget *denoisePage_ = nullptr;
	QSlider *denoiseStrengthSlider_ = nullptr;
	QLabel *denoiseStrengthLabel_ = nullptr;
	QCheckBox *preserveDetailsCheck_ = nullptr;
	QCheckBox *colorDenoiseCheck_ = nullptr;

	// Style transfer settings
	QWidget *stylePage_ = nullptr;
	QComboBox *styleCombo_ = nullptr;
	QSlider *styleStrengthSlider_ = nullptr;
	QLabel *styleStrengthLabel_ = nullptr;
	QCheckBox *preserveColorsCheck_ = nullptr;

	// Depth estimation settings
	QWidget *depthPage_ = nullptr;
	QComboBox *depthModeCombo_ = nullptr;
	QCheckBox *invertDepthCheck_ = nullptr;
	QCheckBox *normalizeDepthCheck_ = nullptr;
	QSlider *depthContrastSlider_ = nullptr;
	QLabel *depthContrastLabel_ = nullptr;
	QCheckBox *colorizeDepthCheck_ = nullptr;

	// Face enhance settings
	QWidget *facePage_ = nullptr;
	QCheckBox *detectOnlyCheck_ = nullptr;
	QSlider *faceEnhanceSlider_ = nullptr;
	QLabel *faceEnhanceLabel_ = nullptr;
	QCheckBox *upscaleFacesCheck_ = nullptr;
	QCheckBox *restoreDetailsCheck_ = nullptr;

	// OCR/Text settings
	QWidget *textPage_ = nullptr;
	QCheckBox *detectBoxesOnlyCheck_ = nullptr;
	QSlider *ocrConfidenceSlider_ = nullptr;
	QLabel *ocrConfidenceLabel_ = nullptr;
	QCheckBox *straightenTextCheck_ = nullptr;
	QCheckBox *convertToVectorCheck_ = nullptr;

	// Segmentation settings
	QWidget *segmentPage_ = nullptr;
	QSpinBox *maxObjectsSpin_ = nullptr;
	QSlider *segConfidenceSlider_ = nullptr;
	QLabel *segConfidenceLabel_ = nullptr;
	QCheckBox *outputMasksCheck_ = nullptr;
	QCheckBox *autoSelectLargestCheck_ = nullptr;

	// Object detection settings
	QWidget *objectDetectionPage_ = nullptr;
	QSlider *objConfidenceSlider_ = nullptr;
	QLabel *objConfidenceLabel_ = nullptr;
	QSlider *objNmsSlider_ = nullptr;
	QLabel *objNmsLabel_ = nullptr;
	QCheckBox *showLabelsCheck_ = nullptr;
	QCheckBox *showConfidenceCheck_ = nullptr;

	// Material classify settings
	QWidget *materialPage_ = nullptr;
	QSpinBox *topKSpin_ = nullptr;
	QCheckBox *applySettingsCheck_ = nullptr;
	QLabel *materialResultLabel_ = nullptr;

	// Colorize settings
	QWidget *colorizePage_ = nullptr;
	QSlider *saturationSlider_ = nullptr;
	QLabel *saturationLabel_ = nullptr;
	QCheckBox *autoWhiteBalanceCheck_ = nullptr;

	// Inpaint settings
	QWidget *inpaintPage_ = nullptr;
	QSlider *dilateRadiusSlider_ = nullptr;
	QLabel *dilateRadiusLabel_ = nullptr;
	QCheckBox *useBrushMaskCheck_ = nullptr;
	QLabel *inpaintInfoLabel_ = nullptr;

	// Vectorize settings
	QWidget *vectorizePage_ = nullptr;
	QComboBox *simplifyCombo_ = nullptr;
	QCheckBox *detectCornersCheck_ = nullptr;
	QSlider *smoothnessSlider_ = nullptr;
	QLabel *smoothnessLabel_ = nullptr;
	QCheckBox *closedPathsCheck_ = nullptr;

	// Preview
	QCheckBox *showPreviewCheck_ = nullptr;

	// Actions
	QPushButton *applyBtn_ = nullptr;
	QPushButton *cancelBtn_ = nullptr;

	// State
	bool imageSelected_ = false;
};

} // namespace laserapp::ai
