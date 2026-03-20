// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include <QImage>
#include <QPainterPath>
#include <QString>
#include <QRectF>
#include <vector>
#include <mutex>

#ifdef LASERAPP_USE_ONNXRUNTIME
#include <onnxruntime_cxx_api.h>

/// Create an Ort::Session from a QString model path (cross-platform).
/// Windows uses the wchar_t* constructor for correct Unicode path handling;
/// POSIX platforms (Android, Linux, macOS) use the char* (UTF-8) constructor.
inline std::unique_ptr<Ort::Session> createOrtSession(
	Ort::Env& env, const QString& modelPath, const Ort::SessionOptions& options)
{
#ifdef _WIN32
	return std::make_unique<Ort::Session>(env, modelPath.toStdWString().c_str(), options);
#else
	const QByteArray utf8 = modelPath.toUtf8();
	return std::make_unique<Ort::Session>(env, utf8.constData(), options);
#endif
}
#endif

namespace laserapp::ai {

struct VectorizeResult; // Forward declaration: defined in potrace_vectorizer.h

// Settings for background removal
struct BackgroundRemovalParams {
	double threshold = 0.5;        // Mask cutoff threshold (0.0-1.0)
	double edgeSoftness = 0.0;     // Edge feathering in pixels (0-20)
	bool invertMask = false;       // Invert the mask (remove foreground)
	bool preserveEdges = true;     // Preserve edge detail
	int refinementPasses = 0;      // Post-processing refinement (0-3)
};

// Settings for upscaling
struct UpscaleParams {
	int scaleFactor = 2;           // 2x or 4x
	bool enhanceDetails = true;    // Apply detail enhancement
	bool denoiseFirst = false;     // Denoise before upscaling
};

// Settings for AI denoising
struct DenoiseParams {
	int strength = 50;             // Noise reduction strength (0-100)
	bool preserveDetails = true;   // Preserve fine details
	bool colorDenoise = true;      // Denoise color channels (not just luma)
};

// Settings for AI style transfer
struct StyleTransferParams {
	enum class Style {
		Sketch,
		Woodcut,
		Stipple,
		LineArt,
		Watercolor,
		OilPaint,
		Cartoon,
		Pencil
	};
	Style style = Style::Sketch;
	double strength = 0.8;         // Style intensity (0.0-1.0)
	bool preserveColors = false;   // Keep original colors with style texture
};

// Settings for depth estimation
struct DepthEstimationParams {
	enum class Mode {
		Luminance,
		Edges,
		Monocular,
		Relief3D
	};
	Mode mode = Mode::Luminance;
	bool invert = false;           // Invert depth map (swap near/far)
	bool normalize = true;         // Normalize to full 0-255 range
	double contrast = 1.0;         // Depth contrast (0.5-2.0)
	bool colorize = false;         // Apply color gradient to depth
};

// Settings for face detection/enhancement
struct FaceEnhanceParams {
	bool detectOnly = false;       // Only detect, don't enhance
	double enhanceStrength = 0.7;  // Enhancement strength (0.0-1.0)
	bool upscaleFaces = true;      // Upscale detected faces
	bool restoreDetails = true;    // Restore fine details (eyes, skin)
};

// Settings for OCR/text detection
struct OcrParams {
	bool detectBoxesOnly = false;  // Only return bounding boxes
	double confidenceThreshold = 0.5; // Minimum confidence for text
	bool straightenText = true;    // Deskew detected text regions
};

// OCR detection result
struct OcrResult {
	QString text;                  // Recognized text
	QRectF boundingBox;            // Bounding box in image coords
	double confidence;             // Detection confidence (0.0-1.0)
	double angle;                  // Text rotation angle in degrees
};

// Settings for object segmentation
struct SegmentationParams {
	int maxObjects = 10;           // Maximum objects to detect
	double confidenceThreshold = 0.5; // Minimum detection confidence
	bool outputMasks = true;       // Output per-object masks
	bool outputBoxes = true;       // Output bounding boxes
};

// Segmented object result
struct SegmentedObject {
	QString label;                 // Object label
	QRectF boundingBox;            // Bounding box
	double confidence;             // Detection confidence (0.0-1.0)
	QImage mask;                   // Binary mask image
};

// Detected object result
struct DetectedObject {
	QString className;              // Object class (person, car, dog, etc.)
	QRectF boundingBox;            // Bounding box
	float confidence;               // Detection confidence (0.0-1.0)
	int classId;                    // Class ID
};

// Settings for object detection
struct ObjectDetectionParams {
	float confidenceThreshold = 0.5; // Minimum confidence for detections
	float nmsThreshold = 0.45;       // Non-maximum suppression threshold
	QVector<int> classFilter;        // Only detect specific classes (empty = all)
};

// Settings for material classification
struct MaterialClassifyParams {
	int topK = 3;                  // Return top K predictions
};

// Material classification result
struct MaterialResult {
	QString material;              // Material name
	double confidence;             // Classification confidence
	// Suggested laser settings
	int suggestedPowerPercent = 50;
	int suggestedSpeedMmPerMin = 1000;
	int suggestedPasses = 1;
};

// Settings for colorization
struct ColorizeParams {
	double saturation = 1.0;       // Output saturation (0.0-2.0)
	bool autoWhiteBalance = true;  // Apply auto white balance
};

// Settings for inpainting
struct InpaintParams {
	double dilateRadius = 2.0;     // Dilate mask before inpainting
};

// Settings for AI vectorization
struct VectorizeParams {
	int simplifyLevel = 2;         // Path simplification (0=none, 1=light, 2=medium, 3=heavy)
	bool detectCorners = true;     // Preserve sharp corners
	double smoothness = 0.5;       // Curve smoothness (0.0-1.0)
	bool outputClosedPaths = true; // Close open paths
	int threshold = 128;           // Binarization threshold (0-255)
	bool invert = false;           // Invert foreground/background
	double cornerAngle = 55.0;     // Corner detection angle in degrees (30-120)
	int minArea = 4;               // Speckle filter: minimum contour area in px
	bool thinEdges = false;        // Morphological thinning for edge images
};

class AiModelRunner {
public:
	static AiModelRunner &instance();

	// ===== Background Removal =====
	bool ensureU2NetLoaded(const QString &modelPath, QString *errorOut = nullptr);
	QImage removeBackgroundU2Net(const QImage &input, QString *errorOut = nullptr);
	QImage removeBackgroundU2Net(const QImage &input, const BackgroundRemovalParams &params, QString *errorOut = nullptr);

	// ===== Image Upscaling =====
	QImage upscaleImage2x(const QImage &input, QString *errorOut = nullptr);
	QImage upscaleImage(const QImage &input, const UpscaleParams &params, QString *errorOut = nullptr);

	// ===== AI Denoising =====
	// Removes noise from images using deep learning (DnCNN-style model)
	QImage denoiseImage(const QImage &input, QString *errorOut = nullptr);
	QImage denoiseImage(const QImage &input, const DenoiseParams &params, QString *errorOut = nullptr);

	// ===== Style Transfer =====
	// Applies artistic styles for creative engraving effects
	QImage applyStyleTransfer(const QImage &input, StyleTransferParams::Style style, QString *errorOut = nullptr);
	QImage applyStyleTransfer(const QImage &input, const StyleTransferParams &params, QString *errorOut = nullptr);

	// ===== Depth Estimation =====
	// Generates depth maps from 2D images for 3D relief engraving
	QImage estimateDepth(const QImage &input, QString *errorOut = nullptr);
	QImage estimateDepth(const QImage &input, const DepthEstimationParams &params, QString *errorOut = nullptr);

	// ===== Face Detection & Enhancement =====
	// Detects and enhances faces for portrait engraving
	QVector<QRectF> detectFaces(const QImage &input, QString *errorOut = nullptr);
	QImage enhanceFaces(const QImage &input, QString *errorOut = nullptr);
	QImage enhanceFaces(const QImage &input, const FaceEnhanceParams &params, QString *errorOut = nullptr);

	// ===== OCR / Text Detection =====
	// Detects and recognizes text in images
	QVector<OcrResult> detectText(const QImage &input, QString *errorOut = nullptr);
	QVector<OcrResult> detectText(const QImage &input, const OcrParams &params, QString *errorOut = nullptr);
	// Converts detected text to vector paths
	QPainterPath textToVectorPath(const QImage &input, const QRectF &region, QString *errorOut = nullptr);

	// ===== Object Segmentation =====
	// Segments images into individual objects
	QVector<SegmentedObject> segmentObjects(const QImage &input, QString *errorOut = nullptr);
	QVector<SegmentedObject> segmentObjects(const QImage &input, const SegmentationParams &params, QString *errorOut = nullptr);

	// ===== Object Detection (YOLO) =====
	// Detects objects in images using YOLO models
	QVector<DetectedObject> detectObjectsYOLO(const QImage &input, QString *errorOut = nullptr);
	QVector<DetectedObject> detectObjectsYOLO(const QImage &input, const ObjectDetectionParams &params, QString *errorOut = nullptr);

	// ===== Material Classification =====
	// Classifies material from image and suggests laser settings
	QVector<MaterialResult> classifyMaterial(const QImage &input, QString *errorOut = nullptr);
	QVector<MaterialResult> classifyMaterial(const QImage &input, const MaterialClassifyParams &params, QString *errorOut = nullptr);

	// ===== Image Colorization =====
	// Colorizes grayscale/old photos
	QImage colorizeImage(const QImage &input, QString *errorOut = nullptr);
	QImage colorizeImage(const QImage &input, const ColorizeParams &params, QString *errorOut = nullptr);

	// ===== Inpainting / Content Removal =====
	// Removes unwanted content and fills with plausible pixels
	QImage inpaintImage(const QImage &input, const QImage &mask, QString *errorOut = nullptr);
	QImage inpaintImage(const QImage &input, const QImage &mask, const InpaintParams &params, QString *errorOut = nullptr);

	// ===== AI Vectorization =====
	// Converts raster images to clean vector paths using edge detection
	QPainterPath vectorizeImage(const QImage &input, QString *errorOut = nullptr);
	QPainterPath vectorizeImage(const QImage &input, const VectorizeParams &params, QString *errorOut = nullptr);
	// Full result with individual contours + statistics
	VectorizeResult vectorizeImageFull(const QImage &input, const VectorizeParams &params, QString *errorOut = nullptr);
	// Returns edges as a grayscale image (for preview)
	QImage detectEdges(const QImage &input, QString *errorOut = nullptr);

	// ===== Model Paths =====
	QString defaultU2NetModelPath() const;
	QString defaultUpscale2xModelPath() const;
	QString defaultDenoiseModelPath() const;
	QString defaultStyleTransferModelPath(StyleTransferParams::Style style) const;
	QString defaultDepthModelPath() const;
	QString defaultFaceDetectModelPath() const;
	QString defaultFaceEnhanceModelPath() const;
	QString defaultOcrDetectModelPath() const;
	QString defaultOcrRecognizeModelPath() const;
	QString defaultSegmentModelPath() const;
	QString defaultMaterialModelPath() const;
	QString defaultColorizeModelPath() const;
	QString defaultInpaintModelPath() const;
	QString defaultEdgeDetectModelPath() const;
	QString defaultYOLOModelPath() const;

private:
	AiModelRunner();

	// Model loading helpers
	bool ensureUpscaleLoaded(const QString &modelPath, QString *errorOut = nullptr);
	bool ensureDenoiseLoaded(const QString &modelPath, QString *errorOut = nullptr);
	bool ensureStyleTransferLoaded(const QString &modelPath, QString *errorOut = nullptr);
	bool ensureDepthLoaded(const QString &modelPath, QString *errorOut = nullptr);
	bool ensureFaceDetectLoaded(const QString &modelPath, QString *errorOut = nullptr);
	bool ensureFaceEnhanceLoaded(const QString &modelPath, QString *errorOut = nullptr);
	bool ensureOcrDetectLoaded(const QString &modelPath, QString *errorOut = nullptr);
	bool ensureOcrRecognizeLoaded(const QString &modelPath, QString *errorOut = nullptr);
	bool ensureSegmentLoaded(const QString &modelPath, QString *errorOut = nullptr);
	bool ensureMaterialLoaded(const QString &modelPath, QString *errorOut = nullptr);
	bool ensureColorizeLoaded(const QString &modelPath, QString *errorOut = nullptr);
	bool ensureInpaintLoaded(const QString &modelPath, QString *errorOut = nullptr);
	bool ensureEdgeDetectLoaded(const QString &modelPath, QString *errorOut = nullptr);
	bool ensureYOLOLoaded(const QString &modelPath, QString *errorOut = nullptr);

	// Fallback CPU implementations when ONNX models unavailable
	QImage denoiseFallback(const QImage &input, const DenoiseParams &params);
	QImage styleFallback(const QImage &input, const StyleTransferParams &params);
	QImage depthFallback(const QImage &input, const DepthEstimationParams &params);
	QImage colorizeFallback(const QImage &input, const ColorizeParams &params);
	QImage inpaintFallback(const QImage &input, const QImage &mask, const InpaintParams &params);
	QImage edgesFallback(const QImage &input);
	QPainterPath vectorizeFallback(const QImage &input, const VectorizeParams &params);
	VectorizeResult vectorizeFallbackFull(const QImage &input, const VectorizeParams &params);

	// YOLO helper functions
	QString yoloClassName(int classId) const;
	QVector<DetectedObject> applyNMS(const QVector<DetectedObject> &detections, float nmsThreshold);
	float calculateIoU(const QRectF &a, const QRectF &b);
	int processYOLODetections(float* outputData, int numPredictions, const ObjectDetectionParams &params, QVector<DetectedObject> &detections, const QImage &input);
#ifdef LASERAPP_USE_ONNXRUNTIME
	int processYOLODetectionsFloat16(Ort::Float16_t* outputData, int numPredictions, const ObjectDetectionParams &params, QVector<DetectedObject> &detections, const QImage &input);
#endif

#ifdef LASERAPP_USE_ONNXRUNTIME
	Ort::Env env_;
	
	// U2Net (background removal)
	std::unique_ptr<Ort::Session> u2netSession_;
	QString u2netModelPath_;
	std::vector<std::string> u2netInputNames_;
	std::vector<std::string> u2netOutputNames_;
	
	// Upscale (Real-ESRGAN)
	std::unique_ptr<Ort::Session> upscaleSession_;
	QString upscaleModelPath_;
	std::vector<std::string> upscaleInputNames_;
	std::vector<std::string> upscaleOutputNames_;
	
	// Denoise (DnCNN)
	std::unique_ptr<Ort::Session> denoiseSession_;
	QString denoiseModelPath_;
	std::vector<std::string> denoiseInputNames_;
	std::vector<std::string> denoiseOutputNames_;
	
	// Style Transfer
	std::unique_ptr<Ort::Session> styleSession_;
	QString styleModelPath_;
	std::vector<std::string> styleInputNames_;
	std::vector<std::string> styleOutputNames_;
	
	// Depth Estimation (MiDaS)
	std::unique_ptr<Ort::Session> depthSession_;
	QString depthModelPath_;
	std::vector<std::string> depthInputNames_;
	std::vector<std::string> depthOutputNames_;
	
	// Face Detection
	std::unique_ptr<Ort::Session> faceDetectSession_;
	QString faceDetectModelPath_;
	std::vector<std::string> faceDetectInputNames_;
	std::vector<std::string> faceDetectOutputNames_;
	
	// Face Enhancement (GFPGAN)
	std::unique_ptr<Ort::Session> faceEnhanceSession_;
	QString faceEnhanceModelPath_;
	std::vector<std::string> faceEnhanceInputNames_;
	std::vector<std::string> faceEnhanceOutputNames_;
	
	// OCR Detection
	std::unique_ptr<Ort::Session> ocrDetectSession_;
	QString ocrDetectModelPath_;
	std::vector<std::string> ocrDetectInputNames_;
	std::vector<std::string> ocrDetectOutputNames_;
	
	// OCR Recognition
	std::unique_ptr<Ort::Session> ocrRecognizeSession_;
	QString ocrRecognizeModelPath_;
	std::vector<std::string> ocrRecognizeInputNames_;
	std::vector<std::string> ocrRecognizeOutputNames_;
	
	// Image Segmentation
	std::unique_ptr<Ort::Session> segmentSession_;
	QString segmentModelPath_;
	std::vector<std::string> segmentInputNames_;
	std::vector<std::string> segmentOutputNames_;
	
	// YOLO Object Detection
	std::unique_ptr<Ort::Session> yoloSession_;
	QString yoloModelPath_;
	std::vector<std::string> yoloInputNames_;
	std::vector<std::string> yoloOutputNames_;
	
	// Material Classification
	std::unique_ptr<Ort::Session> materialSession_;
	QString materialModelPath_;
	std::vector<std::string> materialInputNames_;
	std::vector<std::string> materialOutputNames_;
	
	// Colorization
	std::unique_ptr<Ort::Session> colorizeSession_;
	QString colorizeModelPath_;
	std::vector<std::string> colorizeInputNames_;
	std::vector<std::string> colorizeOutputNames_;
	
	// Inpainting (LaMa)
	std::unique_ptr<Ort::Session> inpaintSession_;
	QString inpaintModelPath_;
	std::vector<std::string> inpaintInputNames_;
	std::vector<std::string> inpaintOutputNames_;
	
	// Edge Detection (HED)
	std::unique_ptr<Ort::Session> edgeSession_;
	QString edgeModelPath_;
	std::vector<std::string> edgeInputNames_;
	std::vector<std::string> edgeOutputNames_;
	
	std::mutex mutex_;
#endif
};

} // namespace laserapp::ai
