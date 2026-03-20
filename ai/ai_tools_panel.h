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
	int threshold = 128;
	bool autoThreshold = false;    // Otsu auto-threshold (overrides manual threshold)
	bool invert = false;
	double cornerAngle = 55.0;
	int minArea = 4;
	bool thinEdges = false;
};

// ── Tier 1: Laser-Specific AI settings ──

// Auto-nesting / sheet layout optimization
struct AutoNestSettings {
	double bedWidth = 300.0;       // mm
	double bedHeight = 200.0;      // mm
	double partSpacing = 2.0;      // mm gap between parts
	int rotationStep = 90;         // degrees (0 = no rotation, 90, 45, 15, 1)
	bool allowMirror = false;      // Allow mirrored placements
};

// Photo → engrave-ready depth map
struct EngraveDepthSettings {
	double gamma = 1.0;            // 0.2 – 5.0
	double contrast = 1.0;         // 0.0 – 3.0
	double sharpness = 0.5;        // Unsharp mask strength 0.0 – 2.0
	int reliefLevels = 0;          // 0 = off, else 4–32 quantization bands
	bool invert = false;
	int woodType = 0;              // 0 = Light Birch, 1 = Medium Maple, 2 = Dark Walnut
};

// Automatic layer separation (cut / engrave / score)
struct AutoLayerSepSettings {
	int edgeThreshold = 50;        // Sobel edge threshold 0–255
	int erosionPasses = 1;         // Thin/thick line discrimination 0–5
	double minScoreWidth = 0.5;    // mm – thinner = Score, thicker = Cut
	int minEngraveArea = 100;      // Minimum fill region in pixels
};

// ── Tier 2: Creative Tool settings ──

// Portrait engrave optimizer
struct PortraitEngraveSettings {
	enum class DitherMode { FloydSteinberg, Jarvis, Stucki, Ordered4x4 };
	DitherMode ditherMode = DitherMode::FloydSteinberg;
	double faceBoost = 1.5;        // Extra contrast on detected faces 1.0 – 3.0
	double sharpness = 0.5;        // Pre-engrave sharpening 0.0 – 2.0
	double brightness = 0.0;       // –1.0 to 1.0
	double contrast = 1.0;         // 0.0 – 3.0
	bool invert = true;            // Invert for laser (dark = burn)
	int woodType = 0;              // 0 = Light, 1 = Medium, 2 = Dark
};

// Intelligent kerf compensation
struct KerfCompSettings {
	double kerfWidth = 0.15;       // mm (manual override or auto-detected)
	bool autoDetect = true;        // Estimate kerf from power/speed
	double laserPower = 50.0;      // % – used for auto-detect
	double laserSpeed = 1000.0;    // mm/min – used for auto-detect
};

// Photo → lithophane heightmap
struct LithophaneSettings {
	double minThickness = 0.4;     // mm (thinnest = brightest)
	double maxThickness = 3.0;     // mm (thickest = darkest)
	int quantizeLevels = 16;       // 0 = continuous, else 4–64 bands
	int blurRadius = 1;            // Smoothing 0–5
	bool addBorder = true;         // Add a solid frame
	double borderWidth = 2.0;      // mm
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
		// ── Tier 1: Laser-Specific AI ──
		AutoNest,
		EngraveDepthMap,
		AutoLayerSeparation,
		// ── Tier 2: Creative Tools ──
		PortraitEngrave,
		KerfCompensation,
		PhotoLithophane,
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
	AutoNestSettings autoNestSettings() const;
	EngraveDepthSettings engraveDepthSettings() const;
	AutoLayerSepSettings autoLayerSepSettings() const;
	PortraitEngraveSettings portraitEngraveSettings() const;
	KerfCompSettings kerfCompSettings() const;
	LithophaneSettings lithophaneSettings() const;

	// Enable/disable based on selection
	void setImageSelected(bool selected);
	void setPreviewImage(const QImage &original, const QImage &processed = QImage());
	void setOriginalPreview(const QPixmap &pix);
	void setProcessedPreview(const QPixmap &pix);
	void setVectorizeStats(int contours, int nodes, bool fallback);
	void setMaterialResult(const QString &result);
	void setProcessingMode(const QString &mode);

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
	QWidget* createAutoNestPage();
	QWidget* createEngraveDepthPage();
	QWidget* createAutoLayerSepPage();
	QWidget* createPortraitEngravePage();
	QWidget* createKerfCompPage();
	QWidget* createLithophanePage();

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
	QSlider *vecThresholdSlider_ = nullptr;
	QLabel *vecThresholdLabel_ = nullptr;
	QCheckBox *autoThresholdCheck_ = nullptr;
	QCheckBox *invertCheck_ = nullptr;
	QSlider *cornerAngleSlider_ = nullptr;
	QLabel *cornerAngleLabel_ = nullptr;
	QSlider *speckleSlider_ = nullptr;
	QLabel *speckleLabel_ = nullptr;
	QCheckBox *thinEdgesCheck_ = nullptr;
	QLabel *vecStatsLabel_ = nullptr;

	// Auto-nest settings
	QWidget *autoNestPage_ = nullptr;
	QDoubleSpinBox *bedWidthSpin_ = nullptr;
	QDoubleSpinBox *bedHeightSpin_ = nullptr;
	QDoubleSpinBox *partSpacingSpin_ = nullptr;
	QComboBox *rotationStepCombo_ = nullptr;
	QCheckBox *allowMirrorCheck_ = nullptr;

	// Engrave depth settings
	QWidget *engraveDepthPage_ = nullptr;
	QSlider *edGammaSlider_ = nullptr;
	QLabel *edGammaLabel_ = nullptr;
	QSlider *edContrastSlider_ = nullptr;
	QLabel *edContrastLabel_ = nullptr;
	QSlider *edSharpnessSlider_ = nullptr;
	QLabel *edSharpnessLabel_ = nullptr;
	QComboBox *edReliefCombo_ = nullptr;
	QCheckBox *edInvertCheck_ = nullptr;
	QComboBox *edWoodTypeCombo_ = nullptr;

	// Auto layer separation settings
	QWidget *autoLayerSepPage_ = nullptr;
	QSlider *alEdgeThreshSlider_ = nullptr;
	QLabel *alEdgeThreshLabel_ = nullptr;
	QComboBox *alErosionCombo_ = nullptr;
	QDoubleSpinBox *alMinScoreWidthSpin_ = nullptr;
	QSpinBox *alMinEngraveAreaSpin_ = nullptr;

	// Portrait engrave settings
	QWidget *portraitEngravePage_ = nullptr;
	QComboBox *peAlgorithmCombo_ = nullptr;
	QSlider *peFaceBoostSlider_ = nullptr;
	QLabel *peFaceBoostLabel_ = nullptr;
	QSlider *peSharpnessSlider_ = nullptr;
	QLabel *peSharpnessLabel_ = nullptr;
	QSlider *peBrightnessSlider_ = nullptr;
	QLabel *peBrightnessLabel_ = nullptr;
	QSlider *peContrastSlider_ = nullptr;
	QLabel *peContrastLabel_ = nullptr;
	QCheckBox *peInvertCheck_ = nullptr;
	QComboBox *peWoodTypeCombo_ = nullptr;

	// Kerf compensation settings
	QWidget *kerfCompPage_ = nullptr;
	QDoubleSpinBox *kcKerfWidthSpin_ = nullptr;
	QCheckBox *kcAutoDetectCheck_ = nullptr;
	QDoubleSpinBox *kcPowerSpin_ = nullptr;
	QDoubleSpinBox *kcSpeedSpin_ = nullptr;

	// Lithophane settings
	QWidget *lithophanePage_ = nullptr;
	QDoubleSpinBox *ltMinThickSpin_ = nullptr;
	QDoubleSpinBox *ltMaxThickSpin_ = nullptr;
	QComboBox *ltQuantizeCombo_ = nullptr;
	QComboBox *ltBlurCombo_ = nullptr;
	QCheckBox *ltBorderCheck_ = nullptr;
	QDoubleSpinBox *ltBorderWidthSpin_ = nullptr;

	// Processing mode indicator
	QLabel *processingModeLabel_ = nullptr;

	// Preview
	QCheckBox *showPreviewCheck_ = nullptr;

	// Actions
	QPushButton *applyBtn_ = nullptr;
	QPushButton *cancelBtn_ = nullptr;

	// State
	bool imageSelected_ = false;
};

} // namespace laserapp::ai
