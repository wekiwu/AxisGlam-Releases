// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "ai_model_runner.h"

namespace laserapp::ai {

QString AiModelRunner::defaultDenoiseModelPath() const {
	const QString exeDir = QCoreApplication::applicationDirPath();
	const QStringList candidates = {
		exeDir + "/ai_models/dncnn.onnx",
		exeDir + "/resources/ai_models/dncnn.onnx",
		exeDir + "/../resources/ai_models/dncnn.onnx",
		QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/ai_models/dncnn.onnx",
	};
	for (const QString &p : candidates) {
		if (QFileInfo::exists(p)) return QDir::cleanPath(p);
	}
	return QDir::cleanPath(candidates.first());
}

QString AiModelRunner::defaultStyleTransferModelPath(StyleTransferParams::Style style) const {
	const QString exeDir = QCoreApplication::applicationDirPath();
	QString modelName;
	switch (style) {
		case StyleTransferParams::Style::Sketch: modelName = "style_sketch.onnx"; break;
		case StyleTransferParams::Style::Woodcut: modelName = "style_woodcut.onnx"; break;
		case StyleTransferParams::Style::Stipple: modelName = "style_stipple.onnx"; break;
		case StyleTransferParams::Style::LineArt: modelName = "style_lineart.onnx"; break;
		case StyleTransferParams::Style::Watercolor: modelName = "style_watercolor.onnx"; break;
		case StyleTransferParams::Style::OilPaint: modelName = "style_oilpaint.onnx"; break;
		case StyleTransferParams::Style::Cartoon: modelName = "style_cartoon.onnx"; break;
		case StyleTransferParams::Style::Pencil: modelName = "style_pencil.onnx"; break;
		default: modelName = "style_sketch.onnx"; break;
	}
	const QStringList candidates = {
		exeDir + "/ai_models/" + modelName,
		exeDir + "/resources/ai_models/" + modelName,
		exeDir + "/../resources/ai_models/" + modelName,
		QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/ai_models/" + modelName,
	};
	for (const QString &p : candidates) {
		if (QFileInfo::exists(p)) return QDir::cleanPath(p);
	}
	return QDir::cleanPath(candidates.first());
}

QString AiModelRunner::defaultDepthModelPath() const {
	const QString exeDir = QCoreApplication::applicationDirPath();
	const QStringList candidates = {
		exeDir + "/ai_models/midas_small.onnx",
		exeDir + "/ai_models/midas.onnx",
		exeDir + "/resources/ai_models/midas_small.onnx",
		exeDir + "/../resources/ai_models/midas_small.onnx",
		QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/ai_models/midas_small.onnx",
	};
	for (const QString &p : candidates) {
		if (QFileInfo::exists(p)) return QDir::cleanPath(p);
	}
	return QDir::cleanPath(candidates.first());
}

QString AiModelRunner::defaultFaceDetectModelPath() const {
	const QString exeDir = QCoreApplication::applicationDirPath();
	const QStringList candidates = {
		exeDir + "/ai_models/blazeface.onnx",
		exeDir + "/ai_models/retinaface.onnx",
		exeDir + "/resources/ai_models/blazeface.onnx",
		exeDir + "/../resources/ai_models/blazeface.onnx",
		QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/ai_models/blazeface.onnx",
	};
	for (const QString &p : candidates) {
		if (QFileInfo::exists(p)) return QDir::cleanPath(p);
	}
	return QDir::cleanPath(candidates.first());
}

QString AiModelRunner::defaultFaceEnhanceModelPath() const {
	const QString exeDir = QCoreApplication::applicationDirPath();
	const QStringList candidates = {
		exeDir + "/ai_models/gfpgan.onnx",
		exeDir + "/resources/ai_models/gfpgan.onnx",
		exeDir + "/../resources/ai_models/gfpgan.onnx",
		QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/ai_models/gfpgan.onnx",
	};
	for (const QString &p : candidates) {
		if (QFileInfo::exists(p)) return QDir::cleanPath(p);
	}
	return QDir::cleanPath(candidates.first());
}

QString AiModelRunner::defaultOcrDetectModelPath() const {
	const QString exeDir = QCoreApplication::applicationDirPath();
	const QStringList candidates = {
		exeDir + "/ai_models/paddleocr_det.onnx",
		exeDir + "/resources/ai_models/paddleocr_det.onnx",
		exeDir + "/../resources/ai_models/paddleocr_det.onnx",
		QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/ai_models/paddleocr_det.onnx",
	};
	for (const QString &p : candidates) {
		if (QFileInfo::exists(p)) return QDir::cleanPath(p);
	}
	return QDir::cleanPath(candidates.first());
}

QString AiModelRunner::defaultOcrRecognizeModelPath() const {
	const QString exeDir = QCoreApplication::applicationDirPath();
	const QStringList candidates = {
		exeDir + "/ai_models/paddleocr_rec.onnx",
		exeDir + "/resources/ai_models/paddleocr_rec.onnx",
		exeDir + "/../resources/ai_models/paddleocr_rec.onnx",
		QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/ai_models/paddleocr_rec.onnx",
	};
	for (const QString &p : candidates) {
		if (QFileInfo::exists(p)) return QDir::cleanPath(p);
	}
	return QDir::cleanPath(candidates.first());
}

QString AiModelRunner::defaultSegmentModelPath() const {
	const QString exeDir = QCoreApplication::applicationDirPath();
	const QStringList candidates = {
		exeDir + "/ai_models/yolov8_seg.onnx",
		exeDir + "/ai_models/sam_mobile.onnx",
		exeDir + "/resources/ai_models/yolov8_seg.onnx",
		exeDir + "/../resources/ai_models/yolov8_seg.onnx",
		QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/ai_models/yolov8_seg.onnx",
	};
	for (const QString &p : candidates) {
		if (QFileInfo::exists(p)) return QDir::cleanPath(p);
	}
	return QDir::cleanPath(candidates.first());
}

QString AiModelRunner::defaultYOLOModelPath() const {
	const QString exeDir = QCoreApplication::applicationDirPath();
	const QStringList candidates = {
		exeDir + "/ai_models/yolov5n.onnx",
		exeDir + "/resources/ai_models/yolov5n.onnx",
		exeDir + "/../resources/ai_models/yolov5n.onnx",
		QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/ai_models/yolov5n.onnx",
	};
	for (const QString &p : candidates) {
		if (QFileInfo::exists(p)) {
			return QDir::cleanPath(p);
		}
	}
	return QDir::cleanPath(candidates.first());
}

QString AiModelRunner::defaultMaterialModelPath() const {
	const QString exeDir = QCoreApplication::applicationDirPath();
	const QStringList candidates = {
		exeDir + "/ai_models/material_classifier.onnx",
		exeDir + "/resources/ai_models/material_classifier.onnx",
		exeDir + "/../resources/ai_models/material_classifier.onnx",
		QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/ai_models/material_classifier.onnx",
	};
	for (const QString &p : candidates) {
		if (QFileInfo::exists(p)) return QDir::cleanPath(p);
	}
	return QDir::cleanPath(candidates.first());
}

QString AiModelRunner::defaultColorizeModelPath() const {
	const QString exeDir = QCoreApplication::applicationDirPath();
	const QStringList candidates = {
		exeDir + "/ai_models/colorizer.onnx",
		exeDir + "/ai_models/deoldify.onnx",
		exeDir + "/resources/ai_models/colorizer.onnx",
		exeDir + "/../resources/ai_models/colorizer.onnx",
		QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/ai_models/colorizer.onnx",
	};
	for (const QString &p : candidates) {
		if (QFileInfo::exists(p)) return QDir::cleanPath(p);
	}
	return QDir::cleanPath(candidates.first());
}

QString AiModelRunner::defaultInpaintModelPath() const {
	const QString exeDir = QCoreApplication::applicationDirPath();
	const QStringList candidates = {
		exeDir + "/ai_models/lama.onnx",
		exeDir + "/resources/ai_models/lama.onnx",
		exeDir + "/../resources/ai_models/lama.onnx",
		QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/ai_models/lama.onnx",
	};
	for (const QString &p : candidates) {
		if (QFileInfo::exists(p)) return QDir::cleanPath(p);
	}
	return QDir::cleanPath(candidates.first());
}

QString AiModelRunner::defaultEdgeDetectModelPath() const {
	const QString exeDir = QCoreApplication::applicationDirPath();
	const QStringList candidates = {
		exeDir + "/ai_models/hed.onnx",
		exeDir + "/resources/ai_models/hed.onnx",
		exeDir + "/../resources/ai_models/hed.onnx",
		QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/ai_models/hed.onnx",
	};
	for (const QString &p : candidates) {
		if (QFileInfo::exists(p)) return QDir::cleanPath(p);
	}
	return QDir::cleanPath(candidates.first());
}

// ===== Model Loading Helpers =====

bool AiModelRunner::ensureDenoiseLoaded(const QString &modelPath, QString *errorOut) {
#ifndef LASERAPP_USE_ONNXRUNTIME
	Q_UNUSED(modelPath);
	if (errorOut) *errorOut = QStringLiteral("ONNX Runtime not enabled.");
	return false;
#else
	std::lock_guard<std::mutex> lock(mutex_);
	if (denoiseSession_ && denoiseModelPath_ == modelPath) return true;
	if (!QFileInfo::exists(modelPath)) {
		if (errorOut) *errorOut = QStringLiteral("Denoise model not found: %1").arg(modelPath);
		return false;
	}
	try {
		Ort::SessionOptions options;
		options.SetGraphOptimizationLevel(GraphOptimizationLevel::ORT_ENABLE_EXTENDED);
		options.SetIntraOpNumThreads(1);
		std::wstring wpath = modelPath.toStdWString();
		denoiseSession_ = std::make_unique<Ort::Session>(env_, wpath.c_str(), options);
		denoiseModelPath_ = modelPath;
		Ort::AllocatorWithDefaultOptions alloc;
		denoiseInputNames_.clear();
		denoiseOutputNames_.clear();
		for (size_t i = 0; i < denoiseSession_->GetInputCount(); ++i) {
			auto name = denoiseSession_->GetInputNameAllocated(i, alloc);
			denoiseInputNames_.push_back(std::string(name.get()));
		}
		for (size_t i = 0; i < denoiseSession_->GetOutputCount(); ++i) {
			auto name = denoiseSession_->GetOutputNameAllocated(i, alloc);
			denoiseOutputNames_.push_back(std::string(name.get()));
		}
		return true;
	} catch (const std::exception &ex) {
		denoiseSession_.reset();
		if (errorOut) *errorOut = QStringLiteral("Failed to load denoise model: %1").arg(ex.what());
		return false;
	}
#endif
}

bool AiModelRunner::ensureStyleTransferLoaded(const QString &modelPath, QString *errorOut) {
#ifndef LASERAPP_USE_ONNXRUNTIME
	Q_UNUSED(modelPath);
	if (errorOut) *errorOut = QStringLiteral("ONNX Runtime not enabled.");
	return false;
#else
	std::lock_guard<std::mutex> lock(mutex_);
	if (styleSession_ && styleModelPath_ == modelPath) return true;
	if (!QFileInfo::exists(modelPath)) {
		if (errorOut) *errorOut = QStringLiteral("Style model not found: %1").arg(modelPath);
		return false;
	}
	try {
		Ort::SessionOptions options;
		options.SetGraphOptimizationLevel(GraphOptimizationLevel::ORT_ENABLE_EXTENDED);
		options.SetIntraOpNumThreads(1);
		std::wstring wpath = modelPath.toStdWString();
		styleSession_ = std::make_unique<Ort::Session>(env_, wpath.c_str(), options);
		styleModelPath_ = modelPath;
		Ort::AllocatorWithDefaultOptions alloc;
		styleInputNames_.clear();
		styleOutputNames_.clear();
		for (size_t i = 0; i < styleSession_->GetInputCount(); ++i) {
			auto name = styleSession_->GetInputNameAllocated(i, alloc);
			styleInputNames_.push_back(std::string(name.get()));
		}
		for (size_t i = 0; i < styleSession_->GetOutputCount(); ++i) {
			auto name = styleSession_->GetOutputNameAllocated(i, alloc);
			styleOutputNames_.push_back(std::string(name.get()));
		}
		return true;
	} catch (const std::exception &ex) {
		styleSession_.reset();
		if (errorOut) *errorOut = QStringLiteral("Failed to load style model: %1").arg(ex.what());
		return false;
	}
#endif
}

bool AiModelRunner::ensureDepthLoaded(const QString &modelPath, QString *errorOut) {
#ifndef LASERAPP_USE_ONNXRUNTIME
	Q_UNUSED(modelPath);
	if (errorOut) *errorOut = QStringLiteral("ONNX Runtime not enabled.");
	return false;
#else
	std::lock_guard<std::mutex> lock(mutex_);
	if (depthSession_ && depthModelPath_ == modelPath) return true;
	if (!QFileInfo::exists(modelPath)) {
		if (errorOut) *errorOut = QStringLiteral("Depth model not found: %1").arg(modelPath);
		return false;
	}
	try {
		Ort::SessionOptions options;
		options.SetGraphOptimizationLevel(GraphOptimizationLevel::ORT_ENABLE_EXTENDED);
		options.SetIntraOpNumThreads(1);
		std::wstring wpath = modelPath.toStdWString();
		depthSession_ = std::make_unique<Ort::Session>(env_, wpath.c_str(), options);
		depthModelPath_ = modelPath;
		Ort::AllocatorWithDefaultOptions alloc;
		depthInputNames_.clear();
		depthOutputNames_.clear();
		for (size_t i = 0; i < depthSession_->GetInputCount(); ++i) {
			auto name = depthSession_->GetInputNameAllocated(i, alloc);
			depthInputNames_.push_back(std::string(name.get()));
		}
		for (size_t i = 0; i < depthSession_->GetOutputCount(); ++i) {
			auto name = depthSession_->GetOutputNameAllocated(i, alloc);
			depthOutputNames_.push_back(std::string(name.get()));
		}
		return true;
	} catch (const std::exception &ex) {
		depthSession_.reset();
		if (errorOut) *errorOut = QStringLiteral("Failed to load depth model: %1").arg(ex.what());
		return false;
	}
#endif
}

bool AiModelRunner::ensureFaceDetectLoaded(const QString &modelPath, QString *errorOut) {
#ifndef LASERAPP_USE_ONNXRUNTIME
	Q_UNUSED(modelPath);
	if (errorOut) *errorOut = QStringLiteral("ONNX Runtime not enabled.");
	return false;
#else
	std::lock_guard<std::mutex> lock(mutex_);
	if (faceDetectSession_ && faceDetectModelPath_ == modelPath) return true;
	if (!QFileInfo::exists(modelPath)) {
		if (errorOut) *errorOut = QStringLiteral("Face detect model not found: %1").arg(modelPath);
		return false;
	}
	try {
		Ort::SessionOptions options;
		options.SetGraphOptimizationLevel(GraphOptimizationLevel::ORT_ENABLE_EXTENDED);
		options.SetIntraOpNumThreads(1);
		std::wstring wpath = modelPath.toStdWString();
		faceDetectSession_ = std::make_unique<Ort::Session>(env_, wpath.c_str(), options);
		faceDetectModelPath_ = modelPath;
		Ort::AllocatorWithDefaultOptions alloc;
		faceDetectInputNames_.clear();
		faceDetectOutputNames_.clear();
		for (size_t i = 0; i < faceDetectSession_->GetInputCount(); ++i) {
			auto name = faceDetectSession_->GetInputNameAllocated(i, alloc);
			faceDetectInputNames_.push_back(std::string(name.get()));
		}
		for (size_t i = 0; i < faceDetectSession_->GetOutputCount(); ++i) {
			auto name = faceDetectSession_->GetOutputNameAllocated(i, alloc);
			faceDetectOutputNames_.push_back(std::string(name.get()));
		}
		return true;
	} catch (const std::exception &ex) {
		faceDetectSession_.reset();
		if (errorOut) *errorOut = QStringLiteral("Failed to load face detect model: %1").arg(ex.what());
		return false;
	}
#endif
}

bool AiModelRunner::ensureFaceEnhanceLoaded(const QString &modelPath, QString *errorOut) {
#ifndef LASERAPP_USE_ONNXRUNTIME
	Q_UNUSED(modelPath);
	if (errorOut) *errorOut = QStringLiteral("ONNX Runtime not enabled.");
	return false;
#else
	std::lock_guard<std::mutex> lock(mutex_);
	if (faceEnhanceSession_ && faceEnhanceModelPath_ == modelPath) return true;
	if (!QFileInfo::exists(modelPath)) {
		if (errorOut) *errorOut = QStringLiteral("Face enhance model not found: %1").arg(modelPath);
		return false;
	}
	try {
		Ort::SessionOptions options;
		options.SetGraphOptimizationLevel(GraphOptimizationLevel::ORT_ENABLE_EXTENDED);
		options.SetIntraOpNumThreads(1);
		std::wstring wpath = modelPath.toStdWString();
		faceEnhanceSession_ = std::make_unique<Ort::Session>(env_, wpath.c_str(), options);
		faceEnhanceModelPath_ = modelPath;
		Ort::AllocatorWithDefaultOptions alloc;
		faceEnhanceInputNames_.clear();
		faceEnhanceOutputNames_.clear();
		for (size_t i = 0; i < faceEnhanceSession_->GetInputCount(); ++i) {
			auto name = faceEnhanceSession_->GetInputNameAllocated(i, alloc);
			faceEnhanceInputNames_.push_back(std::string(name.get()));
		}
		for (size_t i = 0; i < faceEnhanceSession_->GetOutputCount(); ++i) {
			auto name = faceEnhanceSession_->GetOutputNameAllocated(i, alloc);
			faceEnhanceOutputNames_.push_back(std::string(name.get()));
		}
		return true;
	} catch (const std::exception &ex) {
		faceEnhanceSession_.reset();
		if (errorOut) *errorOut = QStringLiteral("Failed to load face enhance model: %1").arg(ex.what());
		return false;
	}
#endif
}

bool AiModelRunner::ensureOcrDetectLoaded(const QString &modelPath, QString *errorOut) {
#ifndef LASERAPP_USE_ONNXRUNTIME
	Q_UNUSED(modelPath);
	if (errorOut) *errorOut = QStringLiteral("ONNX Runtime not enabled.");
	return false;
#else
	std::lock_guard<std::mutex> lock(mutex_);
	if (ocrDetectSession_ && ocrDetectModelPath_ == modelPath) return true;
	if (!QFileInfo::exists(modelPath)) {
		if (errorOut) *errorOut = QStringLiteral("OCR detect model not found: %1").arg(modelPath);
		return false;
	}
	try {
		Ort::SessionOptions options;
		options.SetGraphOptimizationLevel(GraphOptimizationLevel::ORT_ENABLE_EXTENDED);
		options.SetIntraOpNumThreads(1);
		std::wstring wpath = modelPath.toStdWString();
		ocrDetectSession_ = std::make_unique<Ort::Session>(env_, wpath.c_str(), options);
		ocrDetectModelPath_ = modelPath;
		Ort::AllocatorWithDefaultOptions alloc;
		ocrDetectInputNames_.clear();
		ocrDetectOutputNames_.clear();
		for (size_t i = 0; i < ocrDetectSession_->GetInputCount(); ++i) {
			auto name = ocrDetectSession_->GetInputNameAllocated(i, alloc);
			ocrDetectInputNames_.push_back(std::string(name.get()));
		}
		for (size_t i = 0; i < ocrDetectSession_->GetOutputCount(); ++i) {
			auto name = ocrDetectSession_->GetOutputNameAllocated(i, alloc);
			ocrDetectOutputNames_.push_back(std::string(name.get()));
		}
		return true;
	} catch (const std::exception &ex) {
		ocrDetectSession_.reset();
		if (errorOut) *errorOut = QStringLiteral("Failed to load OCR detect model: %1").arg(ex.what());
		return false;
	}
#endif
}

bool AiModelRunner::ensureOcrRecognizeLoaded(const QString &modelPath, QString *errorOut) {
#ifndef LASERAPP_USE_ONNXRUNTIME
	Q_UNUSED(modelPath);
	if (errorOut) *errorOut = QStringLiteral("ONNX Runtime not enabled.");
	return false;
#else
	std::lock_guard<std::mutex> lock(mutex_);
	if (ocrRecognizeSession_ && ocrRecognizeModelPath_ == modelPath) return true;
	if (!QFileInfo::exists(modelPath)) {
		if (errorOut) *errorOut = QStringLiteral("OCR recognize model not found: %1").arg(modelPath);
		return false;
	}
	try {
		Ort::SessionOptions options;
		options.SetGraphOptimizationLevel(GraphOptimizationLevel::ORT_ENABLE_EXTENDED);
		options.SetIntraOpNumThreads(1);
		std::wstring wpath = modelPath.toStdWString();
		ocrRecognizeSession_ = std::make_unique<Ort::Session>(env_, wpath.c_str(), options);
		ocrRecognizeModelPath_ = modelPath;
		Ort::AllocatorWithDefaultOptions alloc;
		ocrRecognizeInputNames_.clear();
		ocrRecognizeOutputNames_.clear();
		for (size_t i = 0; i < ocrRecognizeSession_->GetInputCount(); ++i) {
			auto name = ocrRecognizeSession_->GetInputNameAllocated(i, alloc);
			ocrRecognizeInputNames_.push_back(std::string(name.get()));
		}
		for (size_t i = 0; i < ocrRecognizeSession_->GetOutputCount(); ++i) {
			auto name = ocrRecognizeSession_->GetOutputNameAllocated(i, alloc);
			ocrRecognizeOutputNames_.push_back(std::string(name.get()));
		}
		return true;
	} catch (const std::exception &ex) {
		ocrRecognizeSession_.reset();
		if (errorOut) *errorOut = QStringLiteral("Failed to load OCR recognize model: %1").arg(ex.what());
		return false;
	}
#endif
}

bool AiModelRunner::ensureSegmentLoaded(const QString &modelPath, QString *errorOut) {
#ifndef LASERAPP_USE_ONNXRUNTIME
	Q_UNUSED(modelPath);
	if (errorOut) *errorOut = QStringLiteral("ONNX Runtime not enabled.");
	return false;
#else
	std::lock_guard<std::mutex> lock(mutex_);
	if (segmentSession_ && segmentModelPath_ == modelPath) return true;
	if (!QFileInfo::exists(modelPath)) {
		if (errorOut) *errorOut = QStringLiteral("Segment model not found: %1").arg(modelPath);
		return false;
	}
	try {
		Ort::SessionOptions options;
		options.SetGraphOptimizationLevel(GraphOptimizationLevel::ORT_ENABLE_EXTENDED);
		options.SetIntraOpNumThreads(1);
		std::wstring wpath = modelPath.toStdWString();
		segmentSession_ = std::make_unique<Ort::Session>(env_, wpath.c_str(), options);
		segmentModelPath_ = modelPath;
		Ort::AllocatorWithDefaultOptions alloc;
		segmentInputNames_.clear();
		segmentOutputNames_.clear();
		for (size_t i = 0; i < segmentSession_->GetInputCount(); ++i) {
			auto name = segmentSession_->GetInputNameAllocated(i, alloc);
			segmentInputNames_.push_back(std::string(name.get()));
		}
		for (size_t i = 0; i < segmentSession_->GetOutputCount(); ++i) {
			auto name = segmentSession_->GetOutputNameAllocated(i, alloc);
			segmentOutputNames_.push_back(std::string(name.get()));
		}
		return true;
	} catch (const std::exception &ex) {
		segmentSession_.reset();
		if (errorOut) *errorOut = QStringLiteral("Failed to load segment model: %1").arg(ex.what());
		return false;
	}
#endif
}

bool AiModelRunner::ensureMaterialLoaded(const QString &modelPath, QString *errorOut) {
#ifndef LASERAPP_USE_ONNXRUNTIME
	Q_UNUSED(modelPath);
	if (errorOut) *errorOut = QStringLiteral("ONNX Runtime not enabled.");
	return false;
#else
	std::lock_guard<std::mutex> lock(mutex_);
	if (materialSession_ && materialModelPath_ == modelPath) return true;
	if (!QFileInfo::exists(modelPath)) {
		if (errorOut) *errorOut = QStringLiteral("Material model not found: %1").arg(modelPath);
		return false;
	}
	try {
		Ort::SessionOptions options;
		options.SetGraphOptimizationLevel(GraphOptimizationLevel::ORT_ENABLE_EXTENDED);
		options.SetIntraOpNumThreads(1);
		std::wstring wpath = modelPath.toStdWString();
		materialSession_ = std::make_unique<Ort::Session>(env_, wpath.c_str(), options);
		materialModelPath_ = modelPath;
		Ort::AllocatorWithDefaultOptions alloc;
		materialInputNames_.clear();
		materialOutputNames_.clear();
		for (size_t i = 0; i < materialSession_->GetInputCount(); ++i) {
			auto name = materialSession_->GetInputNameAllocated(i, alloc);
			materialInputNames_.push_back(std::string(name.get()));
		}
		for (size_t i = 0; i < materialSession_->GetOutputCount(); ++i) {
			auto name = materialSession_->GetOutputNameAllocated(i, alloc);
			materialOutputNames_.push_back(std::string(name.get()));
		}
		return true;
	} catch (const std::exception &ex) {
		materialSession_.reset();
		if (errorOut) *errorOut = QStringLiteral("Failed to load material model: %1").arg(ex.what());
		return false;
	}
#endif
}

bool AiModelRunner::ensureColorizeLoaded(const QString &modelPath, QString *errorOut) {
#ifndef LASERAPP_USE_ONNXRUNTIME
	Q_UNUSED(modelPath);
	if (errorOut) *errorOut = QStringLiteral("ONNX Runtime not enabled.");
	return false;
#else
	std::lock_guard<std::mutex> lock(mutex_);
	if (colorizeSession_ && colorizeModelPath_ == modelPath) return true;
	if (!QFileInfo::exists(modelPath)) {
		if (errorOut) *errorOut = QStringLiteral("Colorize model not found: %1").arg(modelPath);
		return false;
	}
	try {
		Ort::SessionOptions options;
		options.SetGraphOptimizationLevel(GraphOptimizationLevel::ORT_ENABLE_EXTENDED);
		options.SetIntraOpNumThreads(1);
		std::wstring wpath = modelPath.toStdWString();
		colorizeSession_ = std::make_unique<Ort::Session>(env_, wpath.c_str(), options);
		colorizeModelPath_ = modelPath;
		Ort::AllocatorWithDefaultOptions alloc;
		colorizeInputNames_.clear();
		colorizeOutputNames_.clear();
		for (size_t i = 0; i < colorizeSession_->GetInputCount(); ++i) {
			auto name = colorizeSession_->GetInputNameAllocated(i, alloc);
			colorizeInputNames_.push_back(std::string(name.get()));
		}
		for (size_t i = 0; i < colorizeSession_->GetOutputCount(); ++i) {
			auto name = colorizeSession_->GetOutputNameAllocated(i, alloc);
			colorizeOutputNames_.push_back(std::string(name.get()));
		}
		return true;
	} catch (const std::exception &ex) {
		colorizeSession_.reset();
		if (errorOut) *errorOut = QStringLiteral("Failed to load colorize model: %1").arg(ex.what());
		return false;
	}
#endif
}

bool AiModelRunner::ensureInpaintLoaded(const QString &modelPath, QString *errorOut) {
#ifndef LASERAPP_USE_ONNXRUNTIME
	Q_UNUSED(modelPath);
	if (errorOut) *errorOut = QStringLiteral("ONNX Runtime not enabled.");
	return false;
#else
	std::lock_guard<std::mutex> lock(mutex_);
	if (inpaintSession_ && inpaintModelPath_ == modelPath) return true;
	if (!QFileInfo::exists(modelPath)) {
		if (errorOut) *errorOut = QStringLiteral("Inpaint model not found: %1").arg(modelPath);
		return false;
	}
	try {
		Ort::SessionOptions options;
		options.SetGraphOptimizationLevel(GraphOptimizationLevel::ORT_ENABLE_EXTENDED);
		options.SetIntraOpNumThreads(1);
		std::wstring wpath = modelPath.toStdWString();
		inpaintSession_ = std::make_unique<Ort::Session>(env_, wpath.c_str(), options);
		inpaintModelPath_ = modelPath;
		Ort::AllocatorWithDefaultOptions alloc;
		inpaintInputNames_.clear();
		inpaintOutputNames_.clear();
		for (size_t i = 0; i < inpaintSession_->GetInputCount(); ++i) {
			auto name = inpaintSession_->GetInputNameAllocated(i, alloc);
			inpaintInputNames_.push_back(std::string(name.get()));
		}
		for (size_t i = 0; i < inpaintSession_->GetOutputCount(); ++i) {
			auto name = inpaintSession_->GetOutputNameAllocated(i, alloc);
			inpaintOutputNames_.push_back(std::string(name.get()));
		}
		return true;
	} catch (const std::exception &ex) {
		inpaintSession_.reset();
		if (errorOut) *errorOut = QStringLiteral("Failed to load inpaint model: %1").arg(ex.what());
		return false;
	}
#endif
}

bool AiModelRunner::ensureEdgeDetectLoaded(const QString &modelPath, QString *errorOut) {
#ifndef LASERAPP_USE_ONNXRUNTIME
	Q_UNUSED(modelPath);
	if (errorOut) *errorOut = QStringLiteral("ONNX Runtime not enabled.");
	return false;
#else
	std::lock_guard<std::mutex> lock(mutex_);
	if (edgeSession_ && edgeModelPath_ == modelPath) return true;
	if (!QFileInfo::exists(modelPath)) {
		if (errorOut) *errorOut = QStringLiteral("Edge detect model not found: %1").arg(modelPath);
		return false;
	}
	try {
		Ort::SessionOptions options;
		options.SetGraphOptimizationLevel(GraphOptimizationLevel::ORT_ENABLE_EXTENDED);
		options.SetIntraOpNumThreads(1);
		std::wstring wpath = modelPath.toStdWString();
		edgeSession_ = std::make_unique<Ort::Session>(env_, wpath.c_str(), options);
		edgeModelPath_ = modelPath;
		Ort::AllocatorWithDefaultOptions alloc;
		edgeInputNames_.clear();
		edgeOutputNames_.clear();
		for (size_t i = 0; i < edgeSession_->GetInputCount(); ++i) {
			auto name = edgeSession_->GetInputNameAllocated(i, alloc);
			edgeInputNames_.push_back(std::string(name.get()));
		}
		for (size_t i = 0; i < edgeSession_->GetOutputCount(); ++i) {
			auto name = edgeSession_->GetOutputNameAllocated(i, alloc);
			edgeOutputNames_.push_back(std::string(name.get()));
		}
		return true;
	} catch (const std::exception &ex) {
		edgeSession_.reset();
		if (errorOut) *errorOut = QStringLiteral("Failed to load edge detect model: %1").arg(ex.what());
		return false;
	}
#endif
}

bool AiModelRunner::ensureYOLOLoaded(const QString &modelPath, QString *errorOut) {
#ifndef LASERAPP_USE_ONNXRUNTIME
	Q_UNUSED(modelPath);
	if (errorOut) *errorOut = QStringLiteral("ONNX Runtime not enabled.");
	return false;
#else
	std::lock_guard<std::mutex> lock(mutex_);
	if (yoloSession_ && yoloModelPath_ == modelPath) return true;
	if (!QFileInfo::exists(modelPath)) {
		if (errorOut) *errorOut = QStringLiteral("YOLO model not found: %1").arg(modelPath);
		return false;
	}
	try {
		Ort::SessionOptions options;
		options.SetGraphOptimizationLevel(GraphOptimizationLevel::ORT_ENABLE_EXTENDED);
		options.SetIntraOpNumThreads(1);
		std::wstring wpath = modelPath.toStdWString();
		yoloSession_ = std::make_unique<Ort::Session>(env_, wpath.c_str(), options);
		yoloModelPath_ = modelPath;
		Ort::AllocatorWithDefaultOptions alloc;
		yoloInputNames_.clear();
		yoloOutputNames_.clear();
		for (size_t i = 0; i < yoloSession_->GetInputCount(); ++i) {
			auto name = yoloSession_->GetInputNameAllocated(i, alloc);
			yoloInputNames_.push_back(std::string(name.get()));
		}
		for (size_t i = 0; i < yoloSession_->GetOutputCount(); ++i) {
			auto name = yoloSession_->GetOutputNameAllocated(i, alloc);
			yoloOutputNames_.push_back(std::string(name.get()));
		}
		return true;
	} catch (const std::exception &ex) {
		yoloSession_.reset();
		if (errorOut) *errorOut = QStringLiteral("Failed to load YOLO model: %1").arg(ex.what());
		return false;
	}
#endif
}

// ===== Fallback CPU Implementations =====


} // namespace laserapp::ai
