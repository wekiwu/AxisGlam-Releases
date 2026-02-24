#include "ai/ai_model_runner.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QPainter>
#include <QPainterPath>
#include <QStandardPaths>
#include <QtMath>
#include <QFont>
#include <QFontMetrics>

#include <algorithm>
#include <array>
#include <limits>
#include <cstring>
#include <cmath>
#include <random>

namespace laserapp::ai {

AiModelRunner &AiModelRunner::instance() {
	static AiModelRunner inst;
	return inst;
}

AiModelRunner::AiModelRunner()
#ifdef LASERAPP_USE_ONNXRUNTIME
	: env_(ORT_LOGGING_LEVEL_WARNING, "AxisGlam-AI")
#endif
{
}

QString AiModelRunner::defaultU2NetModelPath() const {
	const QString exeDir = QCoreApplication::applicationDirPath();
	const QStringList candidates = {
		exeDir + "/ai_models/u2netp.onnx",
		exeDir + "/ai_models/u2net.onnx",
		exeDir + "/resources/ai_models/u2netp.onnx",
		exeDir + "/resources/ai_models/u2net.onnx",
		exeDir + "/../resources/ai_models/u2netp.onnx",
		exeDir + "/../resources/ai_models/u2net.onnx",
		QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/ai_models/u2netp.onnx",
		QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/ai_models/u2net.onnx",
	};
	for (const QString &p : candidates) {
		if (QFileInfo::exists(p)) {
			return QDir::cleanPath(p);
		}
	}
	return QDir::cleanPath(candidates.first());
}

QString AiModelRunner::defaultUpscale2xModelPath() const {
	const QString exeDir = QCoreApplication::applicationDirPath();
	const QStringList candidates = {
		exeDir + "/ai_models/realesrgan-x2.onnx",
		exeDir + "/resources/ai_models/realesrgan-x2.onnx",
		exeDir + "/../resources/ai_models/realesrgan-x2.onnx",
		QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/ai_models/realesrgan-x2.onnx",
	};
	for (const QString &p : candidates) {
		if (QFileInfo::exists(p)) {
			return QDir::cleanPath(p);
		}
	}
	return QDir::cleanPath(candidates.first());
}

bool AiModelRunner::ensureUpscaleLoaded(const QString &modelPath, QString *errorOut) {
#ifndef LASERAPP_USE_ONNXRUNTIME
	Q_UNUSED(modelPath);
	if (errorOut) {
		*errorOut = QStringLiteral("ONNX Runtime not enabled in this build.");
	}
	return false;
#else
	std::lock_guard<std::mutex> lock(mutex_);
	if (upscaleSession_ && upscaleModelPath_ == modelPath) {
		return true;
	}
	QFileInfo fi(modelPath);
	if (!fi.exists()) {
		if (errorOut) {
			*errorOut = QStringLiteral("Upscale model not found: %1").arg(modelPath);
		}
		return false;
	}

	try {
		Ort::SessionOptions options;
		options.SetGraphOptimizationLevel(GraphOptimizationLevel::ORT_ENABLE_EXTENDED);
		options.SetExecutionMode(ExecutionMode::ORT_SEQUENTIAL);
		options.SetIntraOpNumThreads(1);
		options.SetInterOpNumThreads(1);

		std::wstring wpath = modelPath.toStdWString();
		upscaleSession_ = std::make_unique<Ort::Session>(env_, wpath.c_str(), options);
		upscaleModelPath_ = modelPath;

		upscaleInputNames_.clear();
		upscaleOutputNames_.clear();
		Ort::AllocatorWithDefaultOptions alloc;
		const size_t inCount = upscaleSession_->GetInputCount();
		for (size_t i = 0; i < inCount; ++i) {
			auto name = upscaleSession_->GetInputNameAllocated(i, alloc);
			upscaleInputNames_.push_back(std::string(name.get()));
		}
		const size_t outCount = upscaleSession_->GetOutputCount();
		for (size_t i = 0; i < outCount; ++i) {
			auto name = upscaleSession_->GetOutputNameAllocated(i, alloc);
			upscaleOutputNames_.push_back(std::string(name.get()));
		}
		return true;
	} catch (const std::exception &ex) {
		upscaleSession_.reset();
		upscaleModelPath_.clear();
		if (errorOut) {
			*errorOut = QStringLiteral("Failed to load upscale model: %1").arg(ex.what());
		}
		return false;
	}
#endif
}

bool AiModelRunner::ensureU2NetLoaded(const QString &modelPath, QString *errorOut) {
#ifndef LASERAPP_USE_ONNXRUNTIME
	Q_UNUSED(modelPath);
	if (errorOut) {
		*errorOut = QStringLiteral("ONNX Runtime not enabled in this build.");
	}
	return false;
#else
	std::lock_guard<std::mutex> lock(mutex_);
	if (u2netSession_ && u2netModelPath_ == modelPath) {
		return true;
	}
	QFileInfo fi(modelPath);
	if (!fi.exists()) {
		if (errorOut) {
			*errorOut = QStringLiteral("U2Net model not found: %1").arg(modelPath);
		}
		return false;
	}

	try {
		Ort::SessionOptions options;
		options.SetGraphOptimizationLevel(GraphOptimizationLevel::ORT_ENABLE_EXTENDED);
		options.SetIntraOpNumThreads(1);
		options.SetInterOpNumThreads(1);

		std::wstring wpath = modelPath.toStdWString();
		u2netSession_ = std::make_unique<Ort::Session>(env_, wpath.c_str(), options);
		u2netModelPath_ = modelPath;

		u2netInputNames_.clear();
		u2netOutputNames_.clear();
		Ort::AllocatorWithDefaultOptions alloc;
		const size_t inCount = u2netSession_->GetInputCount();
		for (size_t i = 0; i < inCount; ++i) {
			auto name = u2netSession_->GetInputNameAllocated(i, alloc);
			u2netInputNames_.push_back(std::string(name.get()));
		}
		const size_t outCount = u2netSession_->GetOutputCount();
		for (size_t i = 0; i < outCount; ++i) {
			auto name = u2netSession_->GetOutputNameAllocated(i, alloc);
			u2netOutputNames_.push_back(std::string(name.get()));
		}
		return true;
	} catch (const std::exception &ex) {
		u2netSession_.reset();
		u2netModelPath_.clear();
		if (errorOut) {
			*errorOut = QStringLiteral("Failed to load U2Net model: %1").arg(ex.what());
		}
		return false;
	}
#endif
}

QImage AiModelRunner::removeBackgroundU2Net(const QImage &input, QString *errorOut) {
#ifndef LASERAPP_USE_ONNXRUNTIME
	Q_UNUSED(input);
	if (errorOut) {
		*errorOut = QStringLiteral("ONNX Runtime not enabled in this build.");
	}
	return QImage();
#else
	const QString modelPath = defaultU2NetModelPath();
	if (!ensureU2NetLoaded(modelPath, errorOut)) {
		return QImage();
	}
	if (input.isNull() || input.width() <= 1 || input.height() <= 1) {
		if (errorOut) {
			*errorOut = QStringLiteral("Input image is empty.");
		}
		return QImage();
	}

	constexpr int kTarget = 320;
	QImage rgb = input.convertToFormat(QImage::Format_RGB888);
	QImage resized = rgb;
	if (rgb.width() != kTarget || rgb.height() != kTarget) {
		resized = rgb.scaled(kTarget, kTarget, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
	}
	if (resized.isNull()) {
		if (errorOut) {
			*errorOut = QStringLiteral("Failed to resize input image.");
		}
		return QImage();
	}

	std::vector<float> inputTensorValues(1 * 3 * kTarget * kTarget);
	const float mean[3] = {0.485f, 0.456f, 0.406f};
	const float stdv[3] = {0.229f, 0.224f, 0.225f};
	for (int y = 0; y < kTarget; ++y) {
		const uchar *row = resized.constScanLine(y);
		for (int x = 0; x < kTarget; ++x) {
			const int idx = x * 3;
			const float r = row[idx + 0] / 255.0f;
			const float g = row[idx + 1] / 255.0f;
			const float b = row[idx + 2] / 255.0f;
			const int base = y * kTarget + x;
			inputTensorValues[0 * kTarget * kTarget + base] = (r - mean[0]) / stdv[0];
			inputTensorValues[1 * kTarget * kTarget + base] = (g - mean[1]) / stdv[1];
			inputTensorValues[2 * kTarget * kTarget + base] = (b - mean[2]) / stdv[2];
		}
	}

	std::array<int64_t, 4> inputShape{1, 3, kTarget, kTarget};
	Ort::MemoryInfo memInfo = Ort::MemoryInfo::CreateCpu(OrtDeviceAllocator, OrtMemTypeCPU);
	Ort::Value inputTensor = Ort::Value::CreateTensor<float>(memInfo, inputTensorValues.data(), inputTensorValues.size(), inputShape.data(), inputShape.size());

	std::vector<const char *> inputNames;
	std::vector<const char *> outputNames;
	{
		std::lock_guard<std::mutex> lock(mutex_);
		inputNames.reserve(u2netInputNames_.size());
		for (const auto &s : u2netInputNames_) inputNames.push_back(s.c_str());
		if (!u2netOutputNames_.empty()) {
			outputNames.push_back(u2netOutputNames_.front().c_str());
		}
	}
	if (outputNames.empty()) {
		if (errorOut) {
			*errorOut = QStringLiteral("U2Net has no output names.");
		}
		return QImage();
	}

	std::vector<Ort::Value> outputTensors;
	try {
		std::lock_guard<std::mutex> lock(mutex_);
		outputTensors = u2netSession_->Run(Ort::RunOptions{nullptr}, inputNames.data(), &inputTensor, 1, outputNames.data(), outputNames.size());
	} catch (const std::exception &ex) {
		if (errorOut) {
			*errorOut = QStringLiteral("U2Net inference failed: %1").arg(ex.what());
		}
		return QImage();
	}

	if (outputTensors.empty()) {
		if (errorOut) {
			*errorOut = QStringLiteral("U2Net produced no outputs.");
		}
		return QImage();
	}

	Ort::Value &out = outputTensors[0];
	auto outInfo = out.GetTensorTypeAndShapeInfo();
	const auto elemType = outInfo.GetElementType();
	const bool isF32 = (elemType == ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT);
	const bool isF16 = (elemType == ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT16);
	if (!isF32 && !isF16) {
		if (errorOut) {
			*errorOut = QStringLiteral("U2Net output tensor type not supported.");
		}
		return QImage();
	}

	auto f16ToF32 = [](uint16_t h) -> float {
		const uint16_t h_exp = (h & 0x7C00u);
		const uint16_t h_sig = (h & 0x03FFu);
		const uint32_t sign = (uint32_t)(h & 0x8000u) << 16;
		if (h_exp == 0x7C00u) {
			uint32_t f = sign | 0x7F800000u | (uint32_t(h_sig) << 13);
			float out;
			std::memcpy(&out, &f, sizeof(out));
			return out;
		}
		if (h_exp == 0) {
			if (h_sig == 0) {
				uint32_t f = sign;
				float out;
				std::memcpy(&out, &f, sizeof(out));
				return out;
			}
			int exp = -14;
			uint32_t sig = h_sig;
			while ((sig & 0x0400u) == 0) {
				sig <<= 1;
				exp -= 1;
			}
			sig &= 0x03FFu;
			uint32_t f = sign | uint32_t(exp + 127) << 23 | (sig << 13);
			float out;
			std::memcpy(&out, &f, sizeof(out));
			return out;
		}
		uint32_t f = sign | uint32_t(((h_exp >> 10) - 15 + 127)) << 23 | (uint32_t(h_sig) << 13);
		float out;
		std::memcpy(&out, &f, sizeof(out));
		return out;
	};

	auto readVal = [&](size_t idx) -> float {
		if (isF32) {
			const float *data = out.GetTensorData<float>();
			return data[idx];
		}
		const uint16_t *data = reinterpret_cast<const uint16_t *>(out.GetTensorData<void>());
		return f16ToF32(data[idx]);
	};
	const std::vector<int64_t> outShape = outInfo.GetShape();
	if (outShape.size() < 2) {
		if (errorOut) {
			*errorOut = QStringLiteral("U2Net output shape is invalid.");
		}
		return QImage();
	}
	for (int64_t d : outShape) {
		if (d <= 0) {
			if (errorOut) {
				*errorOut = QStringLiteral("U2Net output shape has non-positive dimension.");
			}
			return QImage();
		}
	}
	const int outH = static_cast<int>(outShape[outShape.size() - 2]);
	const int outW = static_cast<int>(outShape[outShape.size() - 1]);
	if (outW <= 0 || outH <= 0) {
		if (errorOut) {
			*errorOut = QStringLiteral("U2Net output size is invalid.");
		}
		return QImage();
	}
	if (outW > 4096 || outH > 4096) {
		if (errorOut) {
			*errorOut = QStringLiteral("U2Net output size too large (%1x%2).").arg(outW).arg(outH);
		}
		return QImage();
	}
	size_t outCount = 1;
	for (int64_t d : outShape) {
		if (d > 0 && outCount > (std::numeric_limits<size_t>::max() / static_cast<size_t>(d))) {
			if (errorOut) {
				*errorOut = QStringLiteral("U2Net output tensor size overflow.");
			}
			return QImage();
		}
		outCount *= static_cast<size_t>(d);
	}
	if (outCount < static_cast<size_t>(outW) * static_cast<size_t>(outH)) {
		if (errorOut) {
			*errorOut = QStringLiteral("U2Net output tensor is smaller than expected.");
		}
		return QImage();
	}

	QImage mask(outW, outH, QImage::Format_Grayscale8);
	if (mask.isNull()) {
		if (errorOut) {
			*errorOut = QStringLiteral("Failed to allocate mask image.");
		}
		return QImage();
	}

	// Normalize output into 0..255.
	float minV = readVal(0);
	float maxV = readVal(0);
	const size_t count = static_cast<size_t>(outW) * static_cast<size_t>(outH);
	for (size_t i = 0; i < count; ++i) {
		const float v = readVal(i);
		minV = std::min(minV, v);
		maxV = std::max(maxV, v);
	}
	const float range = (maxV - minV) > 1e-6f ? (maxV - minV) : 1.0f;
	for (int y = 0; y < outH; ++y) {
		uchar *row = mask.scanLine(y);
		for (int x = 0; x < outW; ++x) {
			const size_t idx = static_cast<size_t>(y) * outW + x;
			float v = (readVal(idx) - minV) / range;
			v = std::clamp(v, 0.0f, 1.0f);
			row[x] = static_cast<uchar>(std::lround(v * 255.0f));
		}
	}

	QImage maskScaled = mask.scaled(input.width(), input.height(), Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
	QImage outImg = input.convertToFormat(QImage::Format_ARGB32);
	for (int y = 0; y < outImg.height(); ++y) {
		QRgb *row = reinterpret_cast<QRgb *>(outImg.scanLine(y));
		const uchar *mrow = maskScaled.constScanLine(y);
		for (int x = 0; x < outImg.width(); ++x) {
			// Slightly boost alpha to avoid overly aggressive cutouts.
			float af = float(mrow[x]) / 255.0f;
			af = std::pow(std::clamp(af, 0.0f, 1.0f), 0.70f);
			const int a = int(std::lround(std::clamp(af, 0.0f, 1.0f) * 255.0f));
			const QRgb px = row[x];
			row[x] = qRgba(qRed(px), qGreen(px), qBlue(px), a);
		}
	}
	return outImg;
#endif
}

QImage AiModelRunner::removeBackgroundU2Net(const QImage &input, const BackgroundRemovalParams &params, QString *errorOut) {
#ifndef LASERAPP_USE_ONNXRUNTIME
	Q_UNUSED(input);
	Q_UNUSED(params);
	if (errorOut) {
		*errorOut = QStringLiteral("ONNX Runtime not enabled in this build.");
	}
	return QImage();
#else
	const QString modelPath = defaultU2NetModelPath();
	if (!ensureU2NetLoaded(modelPath, errorOut)) {
		return QImage();
	}
	if (input.isNull() || input.width() <= 1 || input.height() <= 1) {
		if (errorOut) {
			*errorOut = QStringLiteral("Input image is empty.");
		}
		return QImage();
	}

	constexpr int kTarget = 320;
	QImage rgb = input.convertToFormat(QImage::Format_RGB888);
	QImage resized = rgb;
	if (rgb.width() != kTarget || rgb.height() != kTarget) {
		resized = rgb.scaled(kTarget, kTarget, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
	}
	if (resized.isNull()) {
		if (errorOut) {
			*errorOut = QStringLiteral("Failed to resize input image.");
		}
		return QImage();
	}

	std::vector<float> inputTensorValues(1 * 3 * kTarget * kTarget);
	const float mean[3] = {0.485f, 0.456f, 0.406f};
	const float stdv[3] = {0.229f, 0.224f, 0.225f};
	for (int y = 0; y < kTarget; ++y) {
		const uchar *row = resized.constScanLine(y);
		for (int x = 0; x < kTarget; ++x) {
			const int idx = x * 3;
			const float r = row[idx + 0] / 255.0f;
			const float g = row[idx + 1] / 255.0f;
			const float b = row[idx + 2] / 255.0f;
			const int base = y * kTarget + x;
			inputTensorValues[0 * kTarget * kTarget + base] = (r - mean[0]) / stdv[0];
			inputTensorValues[1 * kTarget * kTarget + base] = (g - mean[1]) / stdv[1];
			inputTensorValues[2 * kTarget * kTarget + base] = (b - mean[2]) / stdv[2];
		}
	}

	std::array<int64_t, 4> inputShape{1, 3, kTarget, kTarget};
	Ort::MemoryInfo memInfo = Ort::MemoryInfo::CreateCpu(OrtDeviceAllocator, OrtMemTypeCPU);
	Ort::Value inputTensor = Ort::Value::CreateTensor<float>(memInfo, inputTensorValues.data(), inputTensorValues.size(), inputShape.data(), inputShape.size());

	std::vector<const char *> inputNames;
	std::vector<const char *> outputNames;
	{
		std::lock_guard<std::mutex> lock(mutex_);
		inputNames.reserve(u2netInputNames_.size());
		for (const auto &s : u2netInputNames_) inputNames.push_back(s.c_str());
		if (!u2netOutputNames_.empty()) {
			outputNames.push_back(u2netOutputNames_.front().c_str());
		}
	}
	if (outputNames.empty()) {
		if (errorOut) {
			*errorOut = QStringLiteral("U2Net has no output names.");
		}
		return QImage();
	}

	std::vector<Ort::Value> outputTensors;
	try {
		std::lock_guard<std::mutex> lock(mutex_);
		outputTensors = u2netSession_->Run(Ort::RunOptions{nullptr}, inputNames.data(), &inputTensor, 1, outputNames.data(), outputNames.size());
	} catch (const std::exception &ex) {
		if (errorOut) {
			*errorOut = QStringLiteral("U2Net inference failed: %1").arg(ex.what());
		}
		return QImage();
	}

	if (outputTensors.empty()) {
		if (errorOut) {
			*errorOut = QStringLiteral("U2Net produced no outputs.");
		}
		return QImage();
	}

	Ort::Value &out = outputTensors[0];
	auto outInfo = out.GetTensorTypeAndShapeInfo();
	const auto elemType = outInfo.GetElementType();
	const bool isF32 = (elemType == ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT);
	const bool isF16 = (elemType == ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT16);
	if (!isF32 && !isF16) {
		if (errorOut) {
			*errorOut = QStringLiteral("U2Net output tensor type not supported.");
		}
		return QImage();
	}

	auto f16ToF32 = [](uint16_t h) -> float {
		const uint16_t h_exp = (h & 0x7C00u);
		const uint16_t h_sig = (h & 0x03FFu);
		const uint32_t sign = (uint32_t)(h & 0x8000u) << 16;
		if (h_exp == 0x7C00u) {
			uint32_t f = sign | 0x7F800000u | (uint32_t(h_sig) << 13);
			float out;
			std::memcpy(&out, &f, sizeof(out));
			return out;
		}
		if (h_exp == 0) {
			if (h_sig == 0) {
				uint32_t f = sign;
				float out;
				std::memcpy(&out, &f, sizeof(out));
				return out;
			}
			int exp = -14;
			uint32_t sig = h_sig;
			while ((sig & 0x0400u) == 0) {
				sig <<= 1;
				exp -= 1;
			}
			sig &= 0x03FFu;
			uint32_t f = sign | uint32_t(exp + 127) << 23 | (sig << 13);
			float out;
			std::memcpy(&out, &f, sizeof(out));
			return out;
		}
		uint32_t f = sign | uint32_t(((h_exp >> 10) - 15 + 127)) << 23 | (uint32_t(h_sig) << 13);
		float out;
		std::memcpy(&out, &f, sizeof(out));
		return out;
	};

	auto readVal = [&](size_t idx) -> float {
		if (isF32) {
			const float *data = out.GetTensorData<float>();
			return data[idx];
		}
		const uint16_t *data = reinterpret_cast<const uint16_t *>(out.GetTensorData<void>());
		return f16ToF32(data[idx]);
	};

	const std::vector<int64_t> outShape = outInfo.GetShape();
	if (outShape.size() < 2) {
		if (errorOut) {
			*errorOut = QStringLiteral("U2Net output shape is invalid.");
		}
		return QImage();
	}
	const int outH = static_cast<int>(outShape[outShape.size() - 2]);
	const int outW = static_cast<int>(outShape[outShape.size() - 1]);
	if (outW <= 0 || outH <= 0 || outW > 4096 || outH > 4096) {
		if (errorOut) {
			*errorOut = QStringLiteral("U2Net output size is invalid.");
		}
		return QImage();
	}

	// Create mask from output
	QImage mask(outW, outH, QImage::Format_Grayscale8);
	if (mask.isNull()) {
		if (errorOut) {
			*errorOut = QStringLiteral("Failed to allocate mask image.");
		}
		return QImage();
	}

	// Normalize output into 0..255
	float minV = readVal(0);
	float maxV = readVal(0);
	const size_t count = static_cast<size_t>(outW) * static_cast<size_t>(outH);
	for (size_t i = 0; i < count; ++i) {
		const float v = readVal(i);
		minV = std::min(minV, v);
		maxV = std::max(maxV, v);
	}
	const float range = (maxV - minV) > 1e-6f ? (maxV - minV) : 1.0f;
	for (int y = 0; y < outH; ++y) {
		uchar *row = mask.scanLine(y);
		for (int x = 0; x < outW; ++x) {
			const size_t idx = static_cast<size_t>(y) * outW + x;
			float v = (readVal(idx) - minV) / range;
			v = std::clamp(v, 0.0f, 1.0f);
			row[x] = static_cast<uchar>(std::lround(v * 255.0f));
		}
	}

	// Scale mask to original size
	QImage maskScaled = mask.scaled(input.width(), input.height(), Qt::IgnoreAspectRatio, Qt::SmoothTransformation);

	// Apply threshold-based curve to control aggressiveness
	// threshold 0.0 = aggressive (removes more), 1.0 = conservative (keeps more)
	const float thresholdAdjust = static_cast<float>(params.threshold);
	// Compute exponent: threshold 0.5 -> exponent ~0.7 (default), 0.0 -> ~0.3, 1.0 -> ~1.5
	const float exponent = 0.3f + thresholdAdjust * 1.2f;

	// Apply edge softness via blur if requested
	if (params.edgeSoftness > 0.5) {
		// Simple box blur approximation for edge softening
		const int radius = static_cast<int>(params.edgeSoftness);
		QImage blurred(maskScaled.size(), QImage::Format_Grayscale8);
		for (int y = 0; y < maskScaled.height(); ++y) {
			uchar *outRow = blurred.scanLine(y);
			for (int x = 0; x < maskScaled.width(); ++x) {
				int sum = 0;
				int count = 0;
				for (int dy = -radius; dy <= radius; ++dy) {
					for (int dx = -radius; dx <= radius; ++dx) {
						int nx = x + dx;
						int ny = y + dy;
						if (nx >= 0 && nx < maskScaled.width() && ny >= 0 && ny < maskScaled.height()) {
							sum += maskScaled.constScanLine(ny)[nx];
							++count;
						}
					}
				}
				outRow[x] = static_cast<uchar>(count > 0 ? sum / count : 0);
			}
		}
		maskScaled = blurred;
	}

	// Apply refinement passes (morphological operations)
	for (int pass = 0; pass < params.refinementPasses; ++pass) {
		// Erode then dilate (opening) to remove small artifacts
		QImage refined(maskScaled.size(), QImage::Format_Grayscale8);
		// Erode
		for (int y = 0; y < maskScaled.height(); ++y) {
			uchar *outRow = refined.scanLine(y);
			for (int x = 0; x < maskScaled.width(); ++x) {
				uchar minVal = 255;
				for (int dy = -1; dy <= 1; ++dy) {
					for (int dx = -1; dx <= 1; ++dx) {
						int nx = std::clamp(x + dx, 0, maskScaled.width() - 1);
						int ny = std::clamp(y + dy, 0, maskScaled.height() - 1);
						minVal = std::min(minVal, maskScaled.constScanLine(ny)[nx]);
					}
				}
				outRow[x] = minVal;
			}
		}
		// Dilate
		QImage dilated(refined.size(), QImage::Format_Grayscale8);
		for (int y = 0; y < refined.height(); ++y) {
			uchar *outRow = dilated.scanLine(y);
			for (int x = 0; x < refined.width(); ++x) {
				uchar maxVal = 0;
				for (int dy = -1; dy <= 1; ++dy) {
					for (int dx = -1; dx <= 1; ++dx) {
						int nx = std::clamp(x + dx, 0, refined.width() - 1);
						int ny = std::clamp(y + dy, 0, refined.height() - 1);
						maxVal = std::max(maxVal, refined.constScanLine(ny)[nx]);
					}
				}
				outRow[x] = maxVal;
			}
		}
		maskScaled = dilated;
	}

	// Create output image with alpha
	QImage outImg = input.convertToFormat(QImage::Format_ARGB32);
	for (int y = 0; y < outImg.height(); ++y) {
		QRgb *row = reinterpret_cast<QRgb *>(outImg.scanLine(y));
		const uchar *mrow = maskScaled.constScanLine(y);
		for (int x = 0; x < outImg.width(); ++x) {
			float af = float(mrow[x]) / 255.0f;
			// Apply threshold curve
			af = std::pow(std::clamp(af, 0.0f, 1.0f), exponent);
			// Invert if requested
			if (params.invertMask) {
				af = 1.0f - af;
			}
			const int a = int(std::lround(std::clamp(af, 0.0f, 1.0f) * 255.0f));
			const QRgb px = row[x];
			row[x] = qRgba(qRed(px), qGreen(px), qBlue(px), a);
		}
	}
	return outImg;
#endif
}

QImage AiModelRunner::upscaleImage(const QImage &input, const UpscaleParams &params, QString *errorOut) {
	// For now, just call upscaleImage2x. When we have more models, this can branch.
	Q_UNUSED(params);
	return upscaleImage2x(input, errorOut);
}

QImage AiModelRunner::upscaleImage2x(const QImage &input, QString *errorOut) {
#ifndef LASERAPP_USE_ONNXRUNTIME
	Q_UNUSED(input);
	if (errorOut) {
		*errorOut = QStringLiteral("ONNX Runtime not enabled in this build.");
	}
	return QImage();
#else
	const QString modelPath = defaultUpscale2xModelPath();
	if (!ensureUpscaleLoaded(modelPath, errorOut)) {
		return QImage();
	}
	if (input.isNull() || input.width() <= 1 || input.height() <= 1) {
		if (errorOut) {
			*errorOut = QStringLiteral("Input image is empty.");
		}
		return QImage();
	}

	QImage rgb = input.convertToFormat(QImage::Format_RGB888);
	const QSize origSize = rgb.size();
	constexpr int kMaxModelDim = 512;
	if (rgb.width() > kMaxModelDim || rgb.height() > kMaxModelDim) {
		rgb = rgb.scaled(kMaxModelDim, kMaxModelDim, Qt::KeepAspectRatio, Qt::SmoothTransformation);
	}
	// Ensure dimensions are divisible by 2 (required by pixel shuffle in upscaling models)
	int w = rgb.width();
	int h = rgb.height();
	const int padW = (w % 2 == 0) ? 0 : 1;
	const int padH = (h % 2 == 0) ? 0 : 1;
	if (padW > 0 || padH > 0) {
		QImage padded(w + padW, h + padH, rgb.format());
		padded.fill(Qt::black);
		QPainter painter(&padded);
		painter.drawImage(0, 0, rgb);
		painter.end();
		rgb = padded;
		w = rgb.width();
		h = rgb.height();
	}
	std::vector<float> inputTensorValues(1 * 3 * w * h);
	for (int y = 0; y < h; ++y) {
		const uchar *row = rgb.constScanLine(y);
		for (int x = 0; x < w; ++x) {
			const int idx = x * 3;
			const float r = row[idx + 0] / 255.0f;
			const float g = row[idx + 1] / 255.0f;
			const float b = row[idx + 2] / 255.0f;
			const int base = y * w + x;
			inputTensorValues[0 * w * h + base] = r;
			inputTensorValues[1 * w * h + base] = g;
			inputTensorValues[2 * w * h + base] = b;
		}
	}

	std::array<int64_t, 4> inputShape{1, 3, h, w};
	Ort::MemoryInfo memInfo = Ort::MemoryInfo::CreateCpu(OrtDeviceAllocator, OrtMemTypeCPU);
	Ort::Value inputTensor = Ort::Value::CreateTensor<float>(memInfo, inputTensorValues.data(), inputTensorValues.size(), inputShape.data(), inputShape.size());

	std::vector<const char *> inputNames;
	std::vector<const char *> outputNames;
	{
		std::lock_guard<std::mutex> lock(mutex_);
		inputNames.reserve(upscaleInputNames_.size());
		for (const auto &s : upscaleInputNames_) inputNames.push_back(s.c_str());
		outputNames.reserve(upscaleOutputNames_.size());
		for (const auto &s : upscaleOutputNames_) outputNames.push_back(s.c_str());
	}

	std::vector<Ort::Value> outputTensors;
	try {
		std::lock_guard<std::mutex> lock(mutex_);
		outputTensors = upscaleSession_->Run(Ort::RunOptions{nullptr}, inputNames.data(), &inputTensor, 1, outputNames.data(), outputNames.size());
	} catch (const std::exception &ex) {
		if (errorOut) {
			*errorOut = QStringLiteral("Upscale inference failed: %1").arg(ex.what());
		}
		return QImage();
	}

	if (outputTensors.empty()) {
		if (errorOut) {
			*errorOut = QStringLiteral("Upscale model produced no outputs.");
		}
		return QImage();
	}

	Ort::Value &out = outputTensors[0];
	auto shapeInfo = out.GetTensorTypeAndShapeInfo();
	const auto elemType = shapeInfo.GetElementType();
	const bool isF32 = (elemType == ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT);
	const bool isF16 = (elemType == ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT16);
	if (!isF32 && !isF16) {
		if (errorOut) {
			*errorOut = QStringLiteral("Upscale output type not supported (expected float32/float16).");
		}
		return QImage();
	}

	const std::vector<int64_t> outShape = shapeInfo.GetShape();
	if (outShape.size() != 4) {
		if (errorOut) {
			*errorOut = QStringLiteral("Unexpected upscale output shape.");
		}
		return QImage();
	}
	for (int64_t d : outShape) {
		if (d <= 0) {
			if (errorOut) {
				*errorOut = QStringLiteral("Upscale output has non-positive dimension.");
			}
			return QImage();
		}
	}

	bool channelLast = false;
	int outC = static_cast<int>(outShape[1]);
	int outH = static_cast<int>(outShape[2]);
	int outW = static_cast<int>(outShape[3]);
	if (outC == 3) {
		channelLast = false;
	} else if (outShape[3] == 3) {
		channelLast = true;
		outH = static_cast<int>(outShape[1]);
		outW = static_cast<int>(outShape[2]);
		outC = 3;
	} else {
		if (errorOut) {
			*errorOut = QStringLiteral("Upscale output channel layout not recognized.");
		}
		return QImage();
	}
	if (outW <= 1 || outH <= 1 || outC != 3) {
		if (errorOut) {
			*errorOut = QStringLiteral("Upscale output size invalid.");
		}
		return QImage();
	}

	size_t outCount = 1;
	for (int64_t d : outShape) {
		if (d > 0 && outCount > (std::numeric_limits<size_t>::max() / static_cast<size_t>(d))) {
			if (errorOut) {
				*errorOut = QStringLiteral("Upscale output tensor size overflow.");
			}
			return QImage();
		}
		outCount *= static_cast<size_t>(d);
	}
	const size_t expected = static_cast<size_t>(outW) * static_cast<size_t>(outH) * 3u;
	if (outCount < expected) {
		if (errorOut) {
			*errorOut = QStringLiteral("Upscale output tensor is smaller than expected.");
		}
		return QImage();
	}

	auto f16ToF32 = [](uint16_t h) -> float {
		const uint16_t h_exp = (h & 0x7C00u);
		const uint16_t h_sig = (h & 0x03FFu);
		const uint32_t sign = (uint32_t)(h & 0x8000u) << 16;
		if (h_exp == 0x7C00u) {
			uint32_t f = sign | 0x7F800000u | (uint32_t(h_sig) << 13);
			float out;
			std::memcpy(&out, &f, sizeof(out));
			return out;
		}
		if (h_exp == 0) {
			if (h_sig == 0) {
				uint32_t f = sign;
				float out;
				std::memcpy(&out, &f, sizeof(out));
				return out;
			}
			int exp = -14;
			uint32_t sig = h_sig;
			while ((sig & 0x0400u) == 0) {
				sig <<= 1;
				exp -= 1;
			}
			sig &= 0x03FFu;
			uint32_t f = sign | uint32_t(exp + 127) << 23 | (sig << 13);
			float out;
			std::memcpy(&out, &f, sizeof(out));
			return out;
		}
		uint32_t f = sign | uint32_t(((h_exp >> 10) - 15 + 127)) << 23 | (uint32_t(h_sig) << 13);
		float out;
		std::memcpy(&out, &f, sizeof(out));
		return out;
	};

	auto readVal = [&](size_t idx) -> float {
		if (isF32) {
			const float *outData = out.GetTensorData<float>();
			return outData[idx];
		}
		const uint16_t *outData = reinterpret_cast<const uint16_t *>(out.GetTensorData<void>());
		return f16ToF32(outData[idx]);
	};

	QImage outImg(outW, outH, QImage::Format_ARGB32);
	if (outImg.isNull()) {
		if (errorOut) {
			*errorOut = QStringLiteral("Failed to allocate output image.");
		}
		return QImage();
	}

	const size_t planeSize = static_cast<size_t>(outW) * static_cast<size_t>(outH);
	for (int y = 0; y < outH; ++y) {
		QRgb *row = reinterpret_cast<QRgb *>(outImg.scanLine(y));
		for (int x = 0; x < outW; ++x) {
			const size_t idx = static_cast<size_t>(y) * outW + x;
			float r = 0.0f, g = 0.0f, b = 0.0f;
			if (channelLast) {
				const size_t base = (idx * 3u);
				r = readVal(base + 0u);
				g = readVal(base + 1u);
				b = readVal(base + 2u);
			} else {
				r = readVal(idx);
				g = readVal(planeSize + idx);
				b = readVal(2u * planeSize + idx);
			}
			r = std::clamp(r, 0.0f, 1.0f);
			g = std::clamp(g, 0.0f, 1.0f);
			b = std::clamp(b, 0.0f, 1.0f);
			row[x] = qRgba(int(std::lround(r * 255.0f)), int(std::lround(g * 255.0f)), int(std::lround(b * 255.0f)), 255);
		}
	}

	// If we scaled down for inference, scale back up to 2x of original.
	QImage finalImg = outImg;
	const QSize targetSize(origSize.width() * 2, origSize.height() * 2);
	if (finalImg.size() != targetSize) {
		finalImg = outImg.scaled(targetSize, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
	}

	// Preserve alpha channel (if any) by scaling it to output size.
	if (input.hasAlphaChannel()) {
		QImage alpha = input.convertToFormat(QImage::Format_Alpha8);
		QImage alphaScaled = alpha.scaled(finalImg.size(), Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
		for (int y = 0; y < finalImg.height(); ++y) {
			QRgb *row = reinterpret_cast<QRgb *>(finalImg.scanLine(y));
			const uchar *arow = alphaScaled.constScanLine(y);
			for (int x = 0; x < finalImg.width(); ++x) {
				const QRgb px = row[x];
				row[x] = qRgba(qRed(px), qGreen(px), qBlue(px), arow[x]);
			}
		}
	}

	return finalImg;
#endif
}

// ===== New Model Path Functions =====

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

QImage AiModelRunner::denoiseFallback(const QImage &input, const DenoiseParams &params) {
	// Simple bilateral filter approximation for denoising
	QImage img = input.convertToFormat(QImage::Format_ARGB32);
	if (img.isNull()) {
		return input.copy();
	}
	const int w = img.width();
	const int h = img.height();
	if (w < 3 || h < 3) return img;

	const int strength = std::clamp(params.strength, 0, 100);
	const int radius = 1 + (strength / 25); // 1-5 based on strength
	const double sigmaColor = 10.0 + strength * 0.5;
	const double sigmaSpace = double(radius);

	QImage result(w, h, QImage::Format_ARGB32);
	for (int y = 0; y < h; ++y) {
		QRgb *outRow = reinterpret_cast<QRgb *>(result.scanLine(y));
		const auto *imgRow = reinterpret_cast<const QRgb *>(img.constScanLine(y));
		for (int x = 0; x < w; ++x) {
			double sumR = 0, sumG = 0, sumB = 0, sumW = 0;
			const QRgb centerPx = imgRow[x];
			const int cR = qRed(centerPx), cG = qGreen(centerPx), cB = qBlue(centerPx);
			
			for (int dy = -radius; dy <= radius; ++dy) {
				int ny = std::clamp(y + dy, 0, h - 1);
				const auto *nRow = reinterpret_cast<const QRgb *>(img.constScanLine(ny));
				for (int dx = -radius; dx <= radius; ++dx) {
					int nx = std::clamp(x + dx, 0, w - 1);
					const QRgb px = nRow[nx];
					const int pR = qRed(px), pG = qGreen(px), pB = qBlue(px);
					
					// Spatial weight
					double spatialDist = std::sqrt(double(dx*dx + dy*dy));
					double spatialW = std::exp(-spatialDist * spatialDist / (2.0 * sigmaSpace * sigmaSpace));
					
					// Color weight
					double colorDist = std::sqrt(double((pR-cR)*(pR-cR) + (pG-cG)*(pG-cG) + (pB-cB)*(pB-cB)));
					double colorW = std::exp(-colorDist * colorDist / (2.0 * sigmaColor * sigmaColor));
					
					double w = spatialW * colorW;
					sumR += pR * w;
					sumG += pG * w;
					sumB += pB * w;
					sumW += w;
				}
			}
			
			if (sumW > 0) {
				outRow[x] = qRgba(
					std::clamp(int(sumR / sumW), 0, 255),
					std::clamp(int(sumG / sumW), 0, 255),
					std::clamp(int(sumB / sumW), 0, 255),
					qAlpha(centerPx)
				);
			} else {
				outRow[x] = centerPx;
			}
		}
	}
	return result;
}

QImage AiModelRunner::styleFallback(const QImage &input, const StyleTransferParams &params) {
	try {
		QImage img = input.convertToFormat(QImage::Format_ARGB32);
		if (img.isNull()) {
			return input.copy();
		}
		const int w = img.width();
		const int h = img.height();
		if (w < 3 || h < 3) return img;

		const double strength = std::clamp(params.strength, 0.0, 1.0);

		QImage result = img.copy(); // start from original to ensure all pixels are initialized
		if (result.isNull()) {
			return img;
		}

		switch (params.style) {
		case StyleTransferParams::Style::Sketch:
		case StyleTransferParams::Style::Pencil: {
			// Sobel edge detection for sketch effect
			const double multiplier = (params.style == StyleTransferParams::Style::Pencil) ? 1.5 : 1.0;
			for (int y = 1; y < h - 1; ++y) {
				QRgb *outRow = reinterpret_cast<QRgb *>(result.scanLine(y));
				const auto *rowPrev = reinterpret_cast<const QRgb *>(img.constScanLine(y - 1));
				const auto *rowCurr = reinterpret_cast<const QRgb *>(img.constScanLine(y));
				const auto *rowNext = reinterpret_cast<const QRgb *>(img.constScanLine(y + 1));
				for (int x = 1; x < w - 1; ++x) {
					// Get 3x3 neighborhood grayscale values
					int p[3][3];
					const QRgb *rows[3] = {rowPrev, rowCurr, rowNext};
					for (int dy = -1; dy <= 1; ++dy) {
						for (int dx = -1; dx <= 1; ++dx) {
							p[dy+1][dx+1] = qGray(rows[dy+1][x+dx]);
						}
					}
					// Sobel kernels
					int gx = -p[0][0] + p[0][2] - 2*p[1][0] + 2*p[1][2] - p[2][0] + p[2][2];
					int gy = -p[0][0] - 2*p[0][1] - p[0][2] + p[2][0] + 2*p[2][1] + p[2][2];
					int edge = std::min(255, int(std::sqrt(gx*gx + gy*gy)));
					int val = 255 - int(edge * strength * multiplier);
					val = std::clamp(val, 0, 255);
					outRow[x] = qRgba(val, val, val, qAlpha(rowCurr[x]));
				}
			}
			// Handle borders
			for (int y = 0; y < h; ++y) {
				const auto *imgRow = reinterpret_cast<const QRgb *>(img.constScanLine(y));
				if (y == 0 || y == h-1) {
					QRgb *row = reinterpret_cast<QRgb *>(result.scanLine(y));
					for (int x = 0; x < w; ++x) {
						int g = qGray(imgRow[x]);
						row[x] = qRgba(g, g, g, qAlpha(imgRow[x]));
					}
				} else {
					QRgb *row = reinterpret_cast<QRgb *>(result.scanLine(y));
					int g0 = qGray(imgRow[0]);
					row[0] = qRgba(g0, g0, g0, qAlpha(imgRow[0]));
					int g1 = qGray(imgRow[w-1]);
					row[w-1] = qRgba(g1, g1, g1, qAlpha(imgRow[w-1]));
				}
			}
			break;
		}
		case StyleTransferParams::Style::LineArt: {
			// Canny-like edge detection
			for (int y = 1; y < h - 1; ++y) {
				QRgb *outRow = reinterpret_cast<QRgb *>(result.scanLine(y));
				const auto *rowPrev = reinterpret_cast<const QRgb *>(img.constScanLine(y - 1));
				const auto *rowCurr = reinterpret_cast<const QRgb *>(img.constScanLine(y));
				const auto *rowNext = reinterpret_cast<const QRgb *>(img.constScanLine(y + 1));
				for (int x = 1; x < w - 1; ++x) {
					int gx = qGray(rowCurr[x+1]) - qGray(rowCurr[x-1]);
					int gy = qGray(rowNext[x]) - qGray(rowPrev[x]);
					int edge = std::min(255, int(std::sqrt(gx*gx + gy*gy) * 2));
					int threshold = int(128 * (1.0 - strength));
					int val = (edge > threshold) ? 0 : 255;
					outRow[x] = qRgba(val, val, val, qAlpha(rowCurr[x]));
				}
			}
			for (int y = 0; y < h; ++y) {
				QRgb *row = reinterpret_cast<QRgb *>(result.scanLine(y));
				const auto *imgRow = reinterpret_cast<const QRgb *>(img.constScanLine(y));
				if (y == 0 || y == h-1) {
					for (int x = 0; x < w; ++x) row[x] = qRgba(255, 255, 255, qAlpha(imgRow[x]));
				} else {
					row[0] = qRgba(255, 255, 255, qAlpha(imgRow[0]));
					row[w-1] = qRgba(255, 255, 255, qAlpha(imgRow[w-1]));
				}
			}
			break;
		}
		case StyleTransferParams::Style::Stipple: {
			// Stipple effect using dithering
			for (int y = 0; y < h; ++y) {
				QRgb *outRow = reinterpret_cast<QRgb *>(result.scanLine(y));
				const auto *imgRow = reinterpret_cast<const QRgb *>(img.constScanLine(y));
				for (int x = 0; x < w; ++x) {
					int g = qGray(imgRow[x]);
					// Bayer 4x4 dithering
					static const int bayer[4][4] = {
						{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}
					};
					double threshold = (bayer[y % 4][x % 4] + 0.5) / 16.0;
					double lum = g / 255.0;
					int val = (lum > threshold * (1.0 + (1.0 - strength))) ? 255 : 0;
					outRow[x] = qRgba(val, val, val, qAlpha(imgRow[x]));
				}
			}
			break;
		}
		case StyleTransferParams::Style::Woodcut: {
			// High contrast posterization with edge enhancement
			for (int y = 0; y < h; ++y) {
				QRgb *outRow = reinterpret_cast<QRgb *>(result.scanLine(y));
				const auto *imgRow = reinterpret_cast<const QRgb *>(img.constScanLine(y));
				for (int x = 0; x < w; ++x) {
					int g = qGray(imgRow[x]);
					int levels = 3 + int((1.0 - strength) * 4);
					int level = (g * levels) / 256;
					int val = (level * 255) / (levels - 1);
					outRow[x] = qRgba(val, val, val, qAlpha(imgRow[x]));
				}
			}
			break;
		}
		case StyleTransferParams::Style::Cartoon: {
			// Posterization with edge overlay
			// First pass: posterize
			for (int y = 0; y < h; ++y) {
				QRgb *outRow = reinterpret_cast<QRgb *>(result.scanLine(y));
				const auto *imgRow = reinterpret_cast<const QRgb *>(img.constScanLine(y));
				for (int x = 0; x < w; ++x) {
					QRgb px = imgRow[x];
					int levels = 6;
					int r = ((qRed(px) * levels) / 256) * 255 / (levels - 1);
					int g = ((qGreen(px) * levels) / 256) * 255 / (levels - 1);
					int b = ((qBlue(px) * levels) / 256) * 255 / (levels - 1);
					outRow[x] = qRgba(r, g, b, qAlpha(px));
				}
			}
			// Second pass: add edges
			QImage edged = result.copy();
			if (edged.isNull()) {
				return result;
			}
			for (int y = 1; y < h - 1; ++y) {
				QRgb *outRow = reinterpret_cast<QRgb *>(result.scanLine(y));
				const auto *edgePrev = reinterpret_cast<const QRgb *>(edged.constScanLine(y - 1));
				const auto *edgeCurr = reinterpret_cast<const QRgb *>(edged.constScanLine(y));
				const auto *edgeNext = reinterpret_cast<const QRgb *>(edged.constScanLine(y + 1));
				for (int x = 1; x < w - 1; ++x) {
					int gx = qGray(edgeCurr[x+1]) - qGray(edgeCurr[x-1]);
					int gy = qGray(edgeNext[x]) - qGray(edgePrev[x]);
					int edge = std::min(255, int(std::sqrt(gx*gx + gy*gy) * 2));
					if (edge > 30) {
						outRow[x] = qRgba(0, 0, 0, qAlpha(edgeCurr[x]));
					}
				}
			}
			break;
		}
		case StyleTransferParams::Style::Watercolor:
		case StyleTransferParams::Style::OilPaint: {
			// Simple kuwahara-like filter for paint effect
			const int maxRadius = std::min(w, h) / 4;
			const int radius = std::clamp(3 + int(strength * 10.0), 3, maxRadius);
			for (int y = radius; y < h - radius; ++y) {
				QRgb *outRow = reinterpret_cast<QRgb *>(result.scanLine(y));
				const auto *imgRow = reinterpret_cast<const QRgb *>(img.constScanLine(y));
				for (int x = radius; x < w - radius; ++x) {
					// Sample 4 quadrants and pick the one with lowest variance
					struct Region { double sumR, sumG, sumB, sumSqR, sumSqG, sumSqB; int count; };
					Region regions[4] = {};
					int offsets[4][2] = {{-1,-1}, {1,-1}, {-1,1}, {1,1}};
					for (int q = 0; q < 4; ++q) {
						for (int dy = 0; dy <= radius; ++dy) {
							int ny = std::clamp(y + offsets[q][1] * dy, 0, h - 1);
							const auto *nRow = reinterpret_cast<const QRgb *>(img.constScanLine(ny));
							for (int dx = 0; dx <= radius; ++dx) {
								int nx = std::clamp(x + offsets[q][0] * dx, 0, w - 1);
								QRgb px = nRow[nx];
								regions[q].sumR += qRed(px);
								regions[q].sumG += qGreen(px);
								regions[q].sumB += qBlue(px);
								regions[q].sumSqR += qRed(px) * qRed(px);
								regions[q].sumSqG += qGreen(px) * qGreen(px);
								regions[q].sumSqB += qBlue(px) * qBlue(px);
								regions[q].count++;
							}
						}
					}
					// Average all regions for smoothing effect
					double totalR = 0, totalG = 0, totalB = 0;
					int totalCount = 0;
					for (int q = 0; q < 4; ++q) {
						totalR += regions[q].sumR;
						totalG += regions[q].sumG;
						totalB += regions[q].sumB;
						totalCount += regions[q].count;
					}
					int r = std::clamp(int(totalR / totalCount), 0, 255);
					int g = std::clamp(int(totalG / totalCount), 0, 255);
					int b = std::clamp(int(totalB / totalCount), 0, 255);
					outRow[x] = qRgba(r, g, b, qAlpha(imgRow[x]));
				}
			}
			// Fill borders
			for (int y = 0; y < radius; ++y) {
				auto *dstRow = reinterpret_cast<QRgb *>(result.scanLine(y));
				const auto *srcRow = reinterpret_cast<const QRgb *>(img.constScanLine(y));
				std::memcpy(dstRow, srcRow, w * sizeof(QRgb));
			}
			for (int y = h - radius; y < h; ++y) {
				auto *dstRow = reinterpret_cast<QRgb *>(result.scanLine(y));
				const auto *srcRow = reinterpret_cast<const QRgb *>(img.constScanLine(y));
				std::memcpy(dstRow, srcRow, w * sizeof(QRgb));
			}
			for (int y = radius; y < h - radius; ++y) {
				auto *dstRow = reinterpret_cast<QRgb *>(result.scanLine(y));
				const auto *srcRow = reinterpret_cast<const QRgb *>(img.constScanLine(y));
				for (int x = 0; x < radius; ++x)
					dstRow[x] = srcRow[x];
				for (int x = w - radius; x < w; ++x)
					dstRow[x] = srcRow[x];
			}
			break;
		}
		default:
			break;
		}

		// Blend with original if preserveColors
		if (params.preserveColors && params.style != StyleTransferParams::Style::Cartoon) {
			for (int y = 0; y < h; ++y) {
				QRgb *row = reinterpret_cast<QRgb *>(result.scanLine(y));
				const auto *imgRow = reinterpret_cast<const QRgb *>(img.constScanLine(y));
				for (int x = 0; x < w; ++x) {
					QRgb orig = imgRow[x];
					int gray = qGray(row[x]);
					// Use original color with style luminance
					double factor = gray / 255.0;
					int r = std::clamp(int(qRed(orig) * factor), 0, 255);
					int g = std::clamp(int(qGreen(orig) * factor), 0, 255);
					int b = std::clamp(int(qBlue(orig) * factor), 0, 255);
					row[x] = qRgba(r, g, b, qAlpha(orig));
				}
			}
		}

		return result;
	} catch (...) {
		return input.convertToFormat(QImage::Format_ARGB32);
	}
}

QImage AiModelRunner::depthFallback(const QImage &input, const DepthEstimationParams &params) {
	try {
		if (input.isNull()) {
			return QImage(1, 1, QImage::Format_Grayscale8);
		}

		QImage rgb = input.convertToFormat(QImage::Format_RGB32);
		if (rgb.isNull()) {
			return QImage();
		}

		const int w = rgb.width();
		const int h = rgb.height();

		QImage depth;

		switch (params.mode) {
		case DepthEstimationParams::Mode::Luminance: {
			// Smooth luminance-based height map
			depth = QImage(w, h, QImage::Format_Grayscale8);
			for (int y = 0; y < h; ++y) {
				uchar *drow = depth.scanLine(y);
				const QRgb *srow = reinterpret_cast<const QRgb*>(rgb.constScanLine(y));
				for (int x = 0; x < w; ++x) {
					drow[x] = static_cast<uchar>(qGray(srow[x]));
				}
			}
			// Optional gentle blur (3x3 box) to smooth banding
			QImage blurred = depth.copy();
			if (blurred.isNull()) return QImage();
			for (int y = 1; y < h - 1; ++y) {
				uchar *brow = blurred.scanLine(y);
				for (int x = 1; x < w - 1; ++x) {
					int sum = 0;
					for (int ky = -1; ky <= 1; ++ky) {
						const uchar *src = depth.constScanLine(y + ky);
						sum += src[x - 1] + src[x] + src[x + 1];
					}
					brow[x] = static_cast<uchar>(sum / 9);
				}
			}
			depth = blurred;
			break;
		}
		case DepthEstimationParams::Mode::Edges: {
			// Sobel edge-based relief
			depth = QImage(w, h, QImage::Format_Grayscale8);
			depth.fill(0);
			for (int y = 1; y < h - 1; ++y) {
				uchar *drow = depth.scanLine(y);
				const auto *rowPrev = reinterpret_cast<const QRgb *>(rgb.constScanLine(y - 1));
				const auto *rowCurr = reinterpret_cast<const QRgb *>(rgb.constScanLine(y));
				const auto *rowNext = reinterpret_cast<const QRgb *>(rgb.constScanLine(y + 1));
				for (int x = 1; x < w - 1; ++x) {
					int gx = 0, gy = 0;
					gx += -1 * qGray(rowPrev[x-1]);
					gx += -2 * qGray(rowCurr[x-1]);
					gx += -1 * qGray(rowNext[x-1]);
					gx +=  1 * qGray(rowPrev[x+1]);
					gx +=  2 * qGray(rowCurr[x+1]);
					gx +=  1 * qGray(rowNext[x+1]);
					gy += -1 * qGray(rowPrev[x-1]);
					gy += -2 * qGray(rowPrev[x]);
					gy += -1 * qGray(rowPrev[x+1]);
					gy +=  1 * qGray(rowNext[x-1]);
					gy +=  2 * qGray(rowNext[x]);
					gy +=  1 * qGray(rowNext[x+1]);
					double mag = std::sqrt(gx*gx + gy*gy);
					int val = static_cast<int>(std::min(255.0, mag / 2.0));
					drow[x] = static_cast<uchar>(val);
				}
			}
			break;
		}
		case DepthEstimationParams::Mode::Monocular: {
			// Heuristic monocular: smoothed luminance + edge shaping
			QImage luma(w, h, QImage::Format_Grayscale8);
			for (int y = 0; y < h; ++y) {
				uchar *lrow = luma.scanLine(y);
				const QRgb *srow = reinterpret_cast<const QRgb*>(rgb.constScanLine(y));
				for (int x = 0; x < w; ++x) {
					lrow[x] = static_cast<uchar>(qGray(srow[x]));
				}
			}
			// Blur luminance
			QImage blurred = luma.copy();
			if (blurred.isNull()) return QImage();
			for (int y = 1; y < h - 1; ++y) {
				uchar *brow = blurred.scanLine(y);
				for (int x = 1; x < w - 1; ++x) {
					int sum = 0;
					for (int ky = -1; ky <= 1; ++ky) {
						const uchar *src = luma.constScanLine(y + ky);
						sum += src[x - 1] + src[x] + src[x + 1];
					}
					brow[x] = static_cast<uchar>(sum / 9);
				}
			}
			// Edges from luma
			QImage edge(w, h, QImage::Format_Grayscale8);
			edge.fill(0);
			for (int y = 1; y < h - 1; ++y) {
				uchar *erow = edge.scanLine(y);
				for (int x = 1; x < w - 1; ++x) {
					int gx = 0, gy = 0;
					const uchar *r0 = luma.constScanLine(y - 1);
					const uchar *r1 = luma.constScanLine(y);
					const uchar *r2 = luma.constScanLine(y + 1);
					gx += -1 * r0[x-1] + -2 * r1[x-1] + -1 * r2[x-1];
					gx +=  1 * r0[x+1] +  2 * r1[x+1] +  1 * r2[x+1];
					gy += -1 * r0[x-1] + -2 * r0[x] + -1 * r0[x+1];
					gy +=  1 * r2[x-1] +  2 * r2[x] +  1 * r2[x+1];
					double mag = std::sqrt(gx*gx + gy*gy);
					int val = static_cast<int>(std::min(255.0, mag / 2.0));
					erow[x] = static_cast<uchar>(val);
				}
			}
			// Combine blurred luminance with edge shaping
			depth = QImage(w, h, QImage::Format_Grayscale8);
			for (int y = 0; y < h; ++y) {
				const uchar *brow = blurred.constScanLine(y);
				const uchar *erow = edge.constScanLine(y);
				uchar *drow = depth.scanLine(y);
				for (int x = 0; x < w; ++x) {
					int base = brow[x];
					int e = erow[x];
					int v = base - static_cast<int>(e * 0.25);
					drow[x] = static_cast<uchar>(std::max(0, std::min(255, v)));
				}
			}
			break;
		}
		case DepthEstimationParams::Mode::Relief3D: {
			// Sculpted relief: heavy smoothing + edge carving and gentle gamma shaping
			QImage gray(w, h, QImage::Format_Grayscale8);
			for (int y = 0; y < h; ++y) {
				uchar *grow = gray.scanLine(y);
				const QRgb *srow = reinterpret_cast<const QRgb*>(rgb.constScanLine(y));
				for (int x = 0; x < w; ++x) {
					grow[x] = static_cast<uchar>(qGray(srow[x]));
				}
			}

			auto blur3x3 = [&](const QImage &src) {
				QImage dst(src.size(), src.format());
				dst.fill(0);
				const int sw = src.width();
				const int sh = src.height();
				for (int y = 1; y < sh - 1; ++y) {
					uchar *drow = dst.scanLine(y);
					const uchar *r0 = src.constScanLine(y - 1);
					const uchar *r1 = src.constScanLine(y);
					const uchar *r2 = src.constScanLine(y + 1);
					for (int x = 1; x < sw - 1; ++x) {
						int sum = r0[x-1] + r0[x] + r0[x+1]
							+ r1[x-1] + r1[x] + r1[x+1]
							+ r2[x-1] + r2[x] + r2[x+1];
						drow[x] = static_cast<uchar>(sum / 9);
					}
				}
				// Preserve borders
				for (int x = 0; x < sw; ++x) {
					dst.scanLine(0)[x] = src.constScanLine(0)[x];
					dst.scanLine(sh - 1)[x] = src.constScanLine(sh - 1)[x];
				}
				for (int y = 0; y < sh; ++y) {
					dst.scanLine(y)[0] = src.constScanLine(y)[0];
					dst.scanLine(y)[sw - 1] = src.constScanLine(y)[sw - 1];
				}
				return dst;
			};

			QImage smoothSmall = blur3x3(gray);
			if (smoothSmall.isNull()) return QImage();
			smoothSmall = blur3x3(smoothSmall);
			if (smoothSmall.isNull()) return QImage();
			QImage smoothLarge = smoothSmall;
			smoothLarge = blur3x3(smoothLarge);
			if (smoothLarge.isNull()) return QImage();
			smoothLarge = blur3x3(smoothLarge);
			if (smoothLarge.isNull()) return QImage();

			QImage edge = QImage(w, h, QImage::Format_Grayscale8);
			edge.fill(0);
			for (int y = 1; y < h - 1; ++y) {
				uchar *erow = edge.scanLine(y);
				const uchar *r0 = smoothSmall.constScanLine(y - 1);
				const uchar *r1 = smoothSmall.constScanLine(y);
				const uchar *r2 = smoothSmall.constScanLine(y + 1);
				for (int x = 1; x < w - 1; ++x) {
					int gx = -r0[x-1] - 2 * r1[x-1] - r2[x-1] + r0[x+1] + 2 * r1[x+1] + r2[x+1];
					int gy = -r0[x-1] - 2 * r0[x] - r0[x+1] + r2[x-1] + 2 * r2[x] + r2[x+1];
					double mag = std::sqrt(gx * gx + gy * gy);
					int val = static_cast<int>(std::min(255.0, mag * 0.6));
					erow[x] = static_cast<uchar>(val);
				}
			}

			depth = QImage(w, h, QImage::Format_Grayscale8);
			for (int y = 0; y < h; ++y) {
				const uchar *srow = smoothSmall.constScanLine(y);
				const uchar *lrow = smoothLarge.constScanLine(y);
				const uchar *erow = edge.constScanLine(y);
				uchar *drow = depth.scanLine(y);
				for (int x = 0; x < w; ++x) {
					int base = (2 * static_cast<int>(srow[x]) + static_cast<int>(lrow[x])) / 3;
					int carved = base - static_cast<int>(erow[x] * 0.35) + 8; // carve with edges, slight lift
					carved = std::clamp(carved, 0, 255);
					double t = carved / 255.0;
					double gamma = 0.9;
					int shaped = static_cast<int>(std::pow(t, gamma) * 255.0 + 0.5);
					drow[x] = static_cast<uchar>(std::clamp(shaped, 0, 255));
				}
			}
			break;
		}
		}

		// Invert if requested
		if (params.invert) {
			for (int y = 0; y < h; ++y) {
				uchar *drow = depth.scanLine(y);
				for (int x = 0; x < w; ++x) {
					drow[x] = 255 - drow[x];
				}
			}
		}

		// Normalize if requested
		if (params.normalize) {
			uchar minVal = 255, maxVal = 0;
			for (int y = 0; y < h; ++y) {
				const uchar *drow = depth.constScanLine(y);
				for (int x = 0; x < w; ++x) {
					minVal = std::min(minVal, drow[x]);
					maxVal = std::max(maxVal, drow[x]);
				}
			}
			if (maxVal > minVal) {
				for (int y = 0; y < h; ++y) {
					uchar *drow = depth.scanLine(y);
					for (int x = 0; x < w; ++x) {
						int normalized = static_cast<int>(255.0 * (drow[x] - minVal) / (maxVal - minVal));
						drow[x] = static_cast<uchar>(std::max(0, std::min(255, normalized)));
					}
				}
			}
		}

		// Contrast adjustment
		if (params.contrast != 1.0f && params.contrast > 0.01f) {
			for (int y = 0; y < h; ++y) {
				uchar *drow = depth.scanLine(y);
				for (int x = 0; x < w; ++x) {
					int val = drow[x];
					int centered = val - 128;
					int adjusted = static_cast<int>(centered * params.contrast) + 128;
					drow[x] = static_cast<uchar>(std::max(0, std::min(255, adjusted)));
				}
			}
		}

		// Colorize if requested
		QImage result = depth.copy();
		if (params.colorize) {
			result = QImage(w, h, QImage::Format_RGB32);
			for (int y = 0; y < h; ++y) {
				const uchar *drow = depth.constScanLine(y);
				QRgb *rrow = reinterpret_cast<QRgb*>(result.scanLine(y));
				for (int x = 0; x < w; ++x) {
					uchar val = drow[x];
					double t = val / 255.0;
					int r = static_cast<int>(255 * std::max(0.0, (t - 0.33) * 1.5));
					int g = static_cast<int>(255 * (1.0 - std::abs(t - 0.5) * 2.0));
					int b = static_cast<int>(255 * (1.0 - t));
					rrow[x] = qRgb(r, g, b);
				}
			}
		}

		return result;
	} catch (...) {
		return input.copy();
	}
}

QImage AiModelRunner::colorizeFallback(const QImage &input, const ColorizeParams &params) {
	// Simple sepia-tone colorization for grayscale images
	QImage img = input.convertToFormat(QImage::Format_ARGB32);
	if (img.isNull()) {
		return input.copy();
	}
	const int w = img.width();
	const int h = img.height();
	
	if (w > 4096 || h > 4096) {
		return input.copy(); // Too large for CPU processing
	}
	
	// Check if already color
	bool isGray = true;
	for (int y = 0; y < std::min(h, 10) && isGray; ++y) {
		const auto *row = reinterpret_cast<const QRgb *>(img.constScanLine(y));
		for (int x = 0; x < std::min(w, 10) && isGray; ++x) {
			QRgb px = row[x];
			if (std::abs(qRed(px) - qGreen(px)) > 5 || std::abs(qGreen(px) - qBlue(px)) > 5) {
				isGray = false;
			}
		}
	}
	
	if (!isGray) {
		// Already color, just adjust saturation
		for (int y = 0; y < h; ++y) {
			QRgb *row = reinterpret_cast<QRgb *>(img.scanLine(y));
			for (int x = 0; x < w; ++x) {
				QRgb px = row[x];
				int r = qRed(px), g = qGreen(px), b = qBlue(px);
				int gray = (r + g + b) / 3;
				r = std::clamp(int(gray + (r - gray) * params.saturation), 0, 255);
				g = std::clamp(int(gray + (g - gray) * params.saturation), 0, 255);
				b = std::clamp(int(gray + (b - gray) * params.saturation), 0, 255);
				row[x] = qRgba(r, g, b, qAlpha(px));
			}
		}
		return img;
	}
	
	// Apply sepia toning
	for (int y = 0; y < h; ++y) {
		QRgb *row = reinterpret_cast<QRgb *>(img.scanLine(y));
		for (int x = 0; x < w; ++x) {
			int gray = qGray(row[x]);
			// Sepia formula
			int r = std::clamp(int(gray * 1.1), 0, 255);
			int g = std::clamp(int(gray * 0.9), 0, 255);
			int b = std::clamp(int(gray * 0.7), 0, 255);
			// Apply saturation
			r = std::clamp(int(gray + (r - gray) * params.saturation), 0, 255);
			g = std::clamp(int(gray + (g - gray) * params.saturation), 0, 255);
			b = std::clamp(int(gray + (b - gray) * params.saturation), 0, 255);
			row[x] = qRgba(r, g, b, qAlpha(row[x]));
		}
	}
	
	return img;
}

QImage AiModelRunner::inpaintFallback(const QImage &input, const QImage &mask, const InpaintParams &params) {
	// Simple Navier-Stokes inspired inpainting
	QImage img = input.convertToFormat(QImage::Format_ARGB32);
	if (img.isNull()) {
		return input.copy();
	}
	const int w = img.width();
	const int h = img.height();
	if (w < 3 || h < 3) return img;
	
	// Handle empty or null mask - use alpha channel or return unchanged
	QImage maskImg;
	if (mask.isNull() || mask.width() == 0 || mask.height() == 0) {
		// Try to use alpha channel as mask (transparent = inpaint)
		maskImg = QImage(w, h, QImage::Format_Grayscale8);
		for (int y = 0; y < h; ++y) {
			const QRgb *srcRow = reinterpret_cast<const QRgb *>(img.constScanLine(y));
			uchar *mrow = maskImg.scanLine(y);
			for (int x = 0; x < w; ++x) {
				// Inpaint where alpha < 128
				mrow[x] = (qAlpha(srcRow[x]) < 128) ? 255 : 0;
			}
		}
		// Check if mask is all zeros (no transparent pixels) - return unchanged
		bool hasMask = false;
		for (int y = 0; y < h && !hasMask; ++y) {
			const uchar *mrow = maskImg.constScanLine(y);
			for (int x = 0; x < w && !hasMask; ++x) {
				if (mrow[x] > 0) hasMask = true;
			}
		}
		if (!hasMask) return img;
	} else {
		maskImg = mask.convertToFormat(QImage::Format_Grayscale8);
		if (maskImg.size() != img.size()) {
			maskImg = maskImg.scaled(w, h, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
		}
	}
	
	// Dilate mask if requested
	if (params.dilateRadius > 0.5) {
		QImage dilated(w, h, QImage::Format_Grayscale8);
		int radius = int(params.dilateRadius);
		for (int y = 0; y < h; ++y) {
			uchar *outRow = dilated.scanLine(y);
			for (int x = 0; x < w; ++x) {
				uchar maxVal = 0;
				for (int dy = -radius; dy <= radius; ++dy) {
					for (int dx = -radius; dx <= radius; ++dx) {
						int nx = std::clamp(x + dx, 0, w - 1);
						int ny = std::clamp(y + dy, 0, h - 1);
						maxVal = std::max(maxVal, maskImg.constScanLine(ny)[nx]);
					}
				}
				outRow[x] = maxVal;
			}
		}
		maskImg = dilated;
	}
	
	// Iterative diffusion inpainting
	QImage result = img.copy();
	if (result.isNull()) return QImage();
	const int iterations = 30; // Reduced for speed
	
	for (int iter = 0; iter < iterations; ++iter) {
		QImage next = result.copy();
		if (next.isNull()) return QImage();
		for (int y = 1; y < h - 1; ++y) {
			QRgb *outRow = reinterpret_cast<QRgb *>(next.scanLine(y));
			const QRgb *prevRow = reinterpret_cast<const QRgb *>(result.constScanLine(y - 1));
			const QRgb *curRow = reinterpret_cast<const QRgb *>(result.constScanLine(y));
			const QRgb *nextRow = reinterpret_cast<const QRgb *>(result.constScanLine(y + 1));
			const uchar *mrow = maskImg.constScanLine(y);
			for (int x = 1; x < w - 1; ++x) {
				if (mrow[x] < 128) continue; // Not in mask
				
				// Average of 4-connected neighbors using scanLine
				int sumR = 0, sumG = 0, sumB = 0;
				
				// Up
				sumR += qRed(prevRow[x]);
				sumG += qGreen(prevRow[x]);
				sumB += qBlue(prevRow[x]);
				// Down
				sumR += qRed(nextRow[x]);
				sumG += qGreen(nextRow[x]);
				sumB += qBlue(nextRow[x]);
				// Left
				sumR += qRed(curRow[x - 1]);
				sumG += qGreen(curRow[x - 1]);
				sumB += qBlue(curRow[x - 1]);
				// Right
				sumR += qRed(curRow[x + 1]);
				sumG += qGreen(curRow[x + 1]);
				sumB += qBlue(curRow[x + 1]);
				
				outRow[x] = qRgba(sumR / 4, sumG / 4, sumB / 4, qAlpha(curRow[x]));
			}
		}
		result = next;
	}
	
	return result;
}

QImage AiModelRunner::edgesFallback(const QImage &input) {
	// HED-like holistically-nested edge detection (simplified to Sobel + multi-scale)
	QImage gray = input.convertToFormat(QImage::Format_Grayscale8);
	if (gray.isNull()) {
		return input.copy();
	}
	const int w = gray.width();
	const int h = gray.height();
	if (w < 3 || h < 3) return gray;

	QImage edges(w, h, QImage::Format_Grayscale8);
	edges.fill(0);
	
	// Multi-scale edge detection
	for (int scale = 1; scale <= 3; ++scale) {
		for (int y = scale; y < h - scale; ++y) {
			uchar *outRow = edges.scanLine(y);
			for (int x = scale; x < w - scale; ++x) {
				int gx = gray.constScanLine(y)[x + scale] - gray.constScanLine(y)[x - scale];
				int gy = gray.constScanLine(y + scale)[x] - gray.constScanLine(y - scale)[x];
				int mag = std::min(255, int(std::sqrt(gx*gx + gy*gy)));
				outRow[x] = std::max(outRow[x], static_cast<uchar>(mag));
			}
		}
	}
	
	return edges;
}

QPainterPath AiModelRunner::vectorizeFallback(const QImage &input, const VectorizeParams &params) {
#ifdef QT_DEBUG
	qDebug() << "VectorizeFallback: Starting with image size" << input.size() << "params simplify:" << params.simplifyLevel;
#endif
	// Edge detection followed by contour tracing
	QImage edges = edgesFallback(input);
	const int w = edges.width();
	const int h = edges.height();
	
	if (w > 8192 || h > 8192 || w * 1LL * h > 8 * 1024 * 1024) {
		qDebug() << "VectorizeFallback: Image too large" << w << "x" << h << "=" << (w * 1LL * h) << "pixels";
		return QPainterPath(); // Too large for CPU vectorization
	}
	
	// Threshold edges to binary
	const int threshold = 25;
	for (int y = 0; y < h; ++y) {
		uchar *row = edges.scanLine(y);
		for (int x = 0; x < w; ++x) {
			row[x] = (row[x] > threshold) ? 255 : 0;
		}
	}
	
	// Simple contour tracing using marching squares
	QPainterPath path;
	std::vector<std::vector<bool>> visited(h, std::vector<bool>(w, false));
	
	// Safety limits to prevent app lockup
	const int maxContours = 500;  // Limit number of contours
	const int maxTotalPoints = 50000;  // Limit total points across all contours
	int totalPoints = 0;
	int contourCount = 0;
	
	auto traceContour = [&](int startX, int startY) {
		if (visited[startY][startX] || contourCount >= maxContours) return;
		if (edges.constScanLine(startY)[startX] == 0) return;
		
		std::vector<QPointF> points;
		int x = startX, y = startY;
		int dir = 0; // 0=right, 1=down, 2=left, 3=up
		int dx[] = {1, 0, -1, 0};
		int dy[] = {0, 1, 0, -1};
		
		do {
			points.push_back(QPointF(x, y));
			visited[y][x] = true;
			
			// Try to turn left, then straight, then right
			for (int turn = -1; turn <= 2; ++turn) {
				int newDir = (dir + turn + 4) % 4;
				int nx = x + dx[newDir];
				int ny = y + dy[newDir];
				if (nx >= 0 && nx < w && ny >= 0 && ny < h && 
					edges.constScanLine(ny)[nx] != 0 && !visited[ny][nx]) {
					x = nx;
					y = ny;
					dir = newDir;
					break;
				}
			}
		} while ((x != startX || y != startY) && points.size() < 10000 && totalPoints + (int)points.size() < maxTotalPoints);
		
		if (points.size() >= 3) {
			contourCount++;
			totalPoints += points.size();
			// Simplify path
			std::vector<QPointF> simplified;
			double epsilon = 0.5 + params.simplifyLevel * 1.0;
			std::function<void(int, int)> douglasPeucker = [&](int start, int end) {
				if (end - start < 2) {
					simplified.push_back(points[start]);
					return;
				}
				double maxDist = 0;
				int maxIdx = start;
				QPointF lineStart = points[start];
				QPointF lineEnd = points[end];
				QPointF lineVec = lineEnd - lineStart;
				double lineLen = std::sqrt(lineVec.x()*lineVec.x() + lineVec.y()*lineVec.y());
				if (lineLen < 0.0001) lineLen = 0.0001;
				
				for (int i = start + 1; i < end; ++i) {
					QPointF p = points[i] - lineStart;
					double cross = std::abs(p.x() * lineVec.y() - p.y() * lineVec.x()) / lineLen;
					if (cross > maxDist) {
						maxDist = cross;
						maxIdx = i;
					}
				}
				
				if (maxDist > epsilon) {
					douglasPeucker(start, maxIdx);
					douglasPeucker(maxIdx, end);
				} else {
					simplified.push_back(points[start]);
				}
			};
			
			douglasPeucker(0, int(points.size()) - 1);
			simplified.push_back(points.back());
			
			// Create path
			if (!simplified.empty()) {
				path.moveTo(simplified[0]);
				if (params.smoothness > 0.1 && simplified.size() >= 3) {
					// Bezier smoothing
					for (size_t i = 1; i < simplified.size() - 1; ++i) {
						QPointF p0 = simplified[i - 1];
						QPointF p1 = simplified[i];
						QPointF p2 = simplified[i + 1];
						double t = params.smoothness;
						QPointF c1(p0.x() + t * (p1.x() - p0.x()), p0.y() + t * (p1.y() - p0.y()));
						QPointF c2(p2.x() + t * (p1.x() - p2.x()), p2.y() + t * (p1.y() - p2.y()));
						path.quadTo(p1, (c1 + c2) * 0.5);
					}
					path.lineTo(simplified.back());
				} else {
					for (size_t i = 1; i < simplified.size(); ++i) {
						path.lineTo(simplified[i]);
					}
				}
				if (params.outputClosedPaths) {
					path.closeSubpath();
				}
			}
		}
	};
	
	for (int y = 0; y < h; ++y) {
		for (int x = 0; x < w; ++x) {
			traceContour(x, y);
			if (contourCount >= maxContours || totalPoints >= maxTotalPoints) {
				qDebug() << "VectorizeFallback: Hit safety limit - contours:" << contourCount << "points:" << totalPoints;
				break;
			}
		}
		if (contourCount >= maxContours || totalPoints >= maxTotalPoints) {
			break;
		}
	}
	
#ifdef QT_DEBUG
	qDebug() << "VectorizeFallback: Returning path with" << path.elementCount() << "elements";
#endif
	return path;
}

// ===== Public API Implementations =====

QImage AiModelRunner::denoiseImage(const QImage &input, QString *errorOut) {
	return denoiseImage(input, DenoiseParams(), errorOut);
}

QImage AiModelRunner::denoiseImage(const QImage &input, const DenoiseParams &params, QString *errorOut) {
#ifndef LASERAPP_USE_ONNXRUNTIME
	Q_UNUSED(input);
	Q_UNUSED(params);
	if (errorOut) {
		*errorOut = QStringLiteral("ONNX Runtime not enabled in this build.");
	}
	return QImage();
#else
	try {
		if (input.isNull()) {
			if (errorOut) *errorOut = QStringLiteral("Input image is empty.");
			return QImage();
		}
		
		// Try ONNX model first
		const QString modelPath = defaultDenoiseModelPath();
		if (!ensureDenoiseLoaded(modelPath, errorOut)) {
			// Fall back to CPU implementation
			return denoiseFallback(input, params);
		}
		if (input.width() <= 1 || input.height() <= 1) {
			if (errorOut) {
				*errorOut = QStringLiteral("Input image is too small.");
			}
			return QImage();
		}

		// DnCNN expects input divisible by some factor, typically 8 or 16
		QImage rgb = input.convertToFormat(QImage::Format_RGB888);
		const int origW = rgb.width();
		const int origH = rgb.height();
		
		// Pad to make dimensions divisible by 8
		const int padW = (origW % 8 == 0) ? 0 : (8 - origW % 8);
		const int padH = (origH % 8 == 0) ? 0 : (8 - origH % 8);
		const int paddedW = origW + padW;
		const int paddedH = origH + padH;
		
		QImage padded(paddedW, paddedH, rgb.format());
		padded.fill(Qt::black);
		QPainter painter(&padded);
		painter.drawImage(0, 0, rgb);
		painter.end();
		rgb = padded;

		std::vector<float> inputTensorValues(1 * 3 * paddedW * paddedH);
		for (int y = 0; y < paddedH; ++y) {
			const uchar *row = rgb.constScanLine(y);
			for (int x = 0; x < paddedW; ++x) {
				const int idx = x * 3;
				const float r = row[idx + 0] / 255.0f;
				const float g = row[idx + 1] / 255.0f;
				const float b = row[idx + 2] / 255.0f;
				const int base = y * paddedW + x;
				inputTensorValues[0 * paddedW * paddedH + base] = r;
				inputTensorValues[1 * paddedW * paddedH + base] = g;
				inputTensorValues[2 * paddedW * paddedH + base] = b;
			}
		}

		std::array<int64_t, 4> inputShape{1, 3, paddedH, paddedW};
		Ort::MemoryInfo memInfo = Ort::MemoryInfo::CreateCpu(OrtDeviceAllocator, OrtMemTypeCPU);
		Ort::Value inputTensor = Ort::Value::CreateTensor<float>(memInfo, inputTensorValues.data(), inputTensorValues.size(), inputShape.data(), inputShape.size());

		std::vector<const char *> inputNames;
		std::vector<const char *> outputNames;
		{
			std::lock_guard<std::mutex> lock(mutex_);
			inputNames.reserve(denoiseInputNames_.size());
			for (const auto &s : denoiseInputNames_) inputNames.push_back(s.c_str());
			if (!denoiseOutputNames_.empty()) {
				outputNames.push_back(denoiseOutputNames_.front().c_str());
			}
		}
		if (outputNames.empty()) {
			if (errorOut) {
				*errorOut = QStringLiteral("Denoise model has no output names.");
			}
			return QImage();
		}

		std::vector<Ort::Value> outputTensors;
		try {
			std::lock_guard<std::mutex> lock(mutex_);
			outputTensors = denoiseSession_->Run(Ort::RunOptions{nullptr}, inputNames.data(), &inputTensor, 1, outputNames.data(), outputNames.size());
		} catch (const std::exception &ex) {
			if (errorOut) {
				*errorOut = QStringLiteral("Denoise inference failed: %1").arg(ex.what());
			}
			return QImage();
		}

		if (outputTensors.empty()) {
			if (errorOut) {
				*errorOut = QStringLiteral("Denoise produced no outputs.");
			}
			return QImage();
		}

		Ort::Value &out = outputTensors[0];
		auto outInfo = out.GetTensorTypeAndShapeInfo();
		const auto elemType = outInfo.GetElementType();
		const bool isF32 = (elemType == ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT);
		const bool isF16 = (elemType == ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT16);
		if (!isF32 && !isF16) {
			if (errorOut) {
				*errorOut = QStringLiteral("Denoise output tensor type not supported.");
			}
			return QImage();
		}

		auto f16ToF32 = [](uint16_t h) -> float {
			const uint16_t h_exp = (h & 0x7C00u);
			const uint16_t h_sig = (h & 0x03FFu);
			const uint32_t sign = (uint32_t)(h & 0x8000u) << 16;
			if (h_exp == 0x7C00u) {
				uint32_t f = sign | 0x7F800000u | (uint32_t(h_sig) << 13);
				float out;
				std::memcpy(&out, &f, sizeof(out));
				return out;
			}
			if (h_exp == 0) {
				if (h_sig == 0) {
					uint32_t f = sign;
					float out;
					std::memcpy(&out, &f, sizeof(out));
					return out;
				}
				int exp = -14;
				uint32_t sig = h_sig;
				while ((sig & 0x0400u) == 0) {
					sig <<= 1;
					exp -= 1;
				}
				sig &= 0x03FFu;
				uint32_t f = sign | uint32_t(exp + 127) << 23 | (sig << 13);
				float out;
				std::memcpy(&out, &f, sizeof(out));
				return out;
			}
			uint32_t f = sign | uint32_t(((h_exp >> 10) - 15 + 127)) << 23 | (uint32_t(h_sig) << 13);
			float out;
			std::memcpy(&out, &f, sizeof(out));
			return out;
		};

		auto readVal = [&](size_t idx) -> float {
			if (isF32) {
				const float *data = out.GetTensorData<float>();
				return data[idx];
			}
			const uint16_t *data = reinterpret_cast<const uint16_t *>(out.GetTensorData<void>());
			return f16ToF32(data[idx]);
		};

		const std::vector<int64_t> outShape = outInfo.GetShape();
		if (outShape.size() != 4 || outShape[0] != 1 || outShape[1] != 3) {
			if (errorOut) {
				*errorOut = QStringLiteral("Unexpected denoise output shape.");
			}
			return QImage();
		}
		const int outH = static_cast<int>(outShape[2]);
		const int outW = static_cast<int>(outShape[3]);

		QImage denoised(outW, outH, QImage::Format_RGB888);
		if (denoised.isNull()) {
			if (errorOut) {
				*errorOut = QStringLiteral("Failed to allocate denoise output image.");
			}
			return QImage();
		}

		const size_t planeSize = static_cast<size_t>(outW) * static_cast<size_t>(outH);
		for (int y = 0; y < outH; ++y) {
			uchar *row = denoised.scanLine(y);
			for (int x = 0; x < outW; ++x) {
				const size_t idx = y * outW + x;
				const size_t rIdx = idx;
				const size_t gIdx = planeSize + idx;
				const size_t bIdx = 2 * planeSize + idx;
				
				float r = readVal(rIdx);
				float g = readVal(gIdx);
				float b = readVal(bIdx);
				
				// Clamp and convert to 0-255
				r = std::max(0.0f, std::min(1.0f, r));
				g = std::max(0.0f, std::min(1.0f, g));
				b = std::max(0.0f, std::min(1.0f, b));
				
				row[x * 3 + 0] = static_cast<uchar>(r * 255.0f);
				row[x * 3 + 1] = static_cast<uchar>(g * 255.0f);
				row[x * 3 + 2] = static_cast<uchar>(b * 255.0f);
			}
		}

		// Crop back to original size if padded
		if (padW > 0 || padH > 0) {
			denoised = denoised.copy(0, 0, origW, origH);
		}

		return denoised;
	} catch (const std::exception &e) {
		if (errorOut) *errorOut = QString("Denoise failed: %1").arg(e.what());
		return input.copy();
	} catch (...) {
		if (errorOut) *errorOut = QStringLiteral("Denoise failed unexpectedly.");
		return input.copy();
	}
#endif
}

QImage AiModelRunner::applyStyleTransfer(const QImage &input, StyleTransferParams::Style style, QString *errorOut) {
	StyleTransferParams params;
	params.style = style;
	return applyStyleTransfer(input, params, errorOut);
}

QImage AiModelRunner::applyStyleTransfer(const QImage &input, const StyleTransferParams &params, QString *errorOut) {
#ifndef LASERAPP_USE_ONNXRUNTIME
	Q_UNUSED(input);
	Q_UNUSED(params);
	if (errorOut) {
		*errorOut = QStringLiteral("ONNX Runtime not enabled in this build.");
	}
	return QImage();
#else
	try {
		if (input.isNull()) {
			if (errorOut) *errorOut = QStringLiteral("Input image is empty.");
			return QImage();
		}

		// Try ONNX model first
		const QString modelPath = defaultStyleTransferModelPath(params.style);
		if (!ensureStyleTransferLoaded(modelPath, errorOut)) {
			// Fall back to CPU implementation
			return styleFallback(input, params);
		}
		if (input.width() <= 1 || input.height() <= 1) {
			if (errorOut) {
				*errorOut = QStringLiteral("Input image is too small.");
			}
			return QImage();
		}

		// Style transfer models typically expect 256x256 or 512x512 input
		constexpr int kTarget = 256;
		QImage rgb = input.convertToFormat(QImage::Format_RGB888);
		QImage resized = rgb;
		if (rgb.width() != kTarget || rgb.height() != kTarget) {
			resized = rgb.scaled(kTarget, kTarget, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
		}
		if (resized.isNull()) {
			if (errorOut) {
				*errorOut = QStringLiteral("Failed to resize input image.");
			}
			return QImage();
		}

		std::vector<float> inputTensorValues(1 * 3 * kTarget * kTarget);
		for (int y = 0; y < kTarget; ++y) {
			const uchar *row = resized.constScanLine(y);
			for (int x = 0; x < kTarget; ++x) {
				const int idx = x * 3;
				const float r = row[idx + 0] / 255.0f;
				const float g = row[idx + 1] / 255.0f;
				const float b = row[idx + 2] / 255.0f;
				const int base = y * kTarget + x;
				inputTensorValues[0 * kTarget * kTarget + base] = r;
				inputTensorValues[1 * kTarget * kTarget + base] = g;
				inputTensorValues[2 * kTarget * kTarget + base] = b;
			}
		}

		std::array<int64_t, 4> inputShape{1, 3, kTarget, kTarget};
		Ort::MemoryInfo memInfo = Ort::MemoryInfo::CreateCpu(OrtDeviceAllocator, OrtMemTypeCPU);
		Ort::Value inputTensor = Ort::Value::CreateTensor<float>(memInfo, inputTensorValues.data(), inputTensorValues.size(), inputShape.data(), inputShape.size());

		std::vector<const char *> inputNames;
		std::vector<const char *> outputNames;
		{
			std::lock_guard<std::mutex> lock(mutex_);
			inputNames.reserve(styleInputNames_.size());
			for (const auto &s : styleInputNames_) inputNames.push_back(s.c_str());
			if (!styleOutputNames_.empty()) {
				outputNames.push_back(styleOutputNames_.front().c_str());
			}
		}
		if (outputNames.empty()) {
			if (errorOut) {
				*errorOut = QStringLiteral("Style transfer model has no output names.");
			}
			return QImage();
		}

		std::vector<Ort::Value> outputTensors;
		try {
			std::lock_guard<std::mutex> lock(mutex_);
			outputTensors = styleSession_->Run(Ort::RunOptions{nullptr}, inputNames.data(), &inputTensor, 1, outputNames.data(), outputNames.size());
		} catch (const std::exception &ex) {
			if (errorOut) {
				*errorOut = QStringLiteral("Style transfer inference failed: %1").arg(ex.what());
			}
			return QImage();
		}

		if (outputTensors.empty()) {
			if (errorOut) {
				*errorOut = QStringLiteral("Style transfer produced no outputs.");
			}
			return QImage();
		}

		Ort::Value &out = outputTensors[0];
		auto outInfo = out.GetTensorTypeAndShapeInfo();
		const auto elemType = outInfo.GetElementType();
		const bool isF32 = (elemType == ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT);
		const bool isF16 = (elemType == ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT16);
		if (!isF32 && !isF16) {
			if (errorOut) {
				*errorOut = QStringLiteral("Style transfer output tensor type not supported.");
			}
			return QImage();
		}

		auto f16ToF32 = [](uint16_t h) -> float {
			const uint16_t h_exp = (h & 0x7C00u);
			const uint16_t h_sig = (h & 0x03FFu);
			const uint32_t sign = (uint32_t)(h & 0x8000u) << 16;
			if (h_exp == 0x7C00u) {
				uint32_t f = sign | 0x7F800000u | (uint32_t(h_sig) << 13);
				float out;
				std::memcpy(&out, &f, sizeof(out));
				return out;
			}
			if (h_exp == 0) {
				if (h_sig == 0) {
					uint32_t f = sign;
					float out;
					std::memcpy(&out, &f, sizeof(out));
					return out;
				}
				int exp = -14;
				uint32_t sig = h_sig;
				while ((sig & 0x0400u) == 0) {
					sig <<= 1;
					exp -= 1;
				}
				sig &= 0x03FFu;
				uint32_t f = sign | uint32_t(exp + 127) << 23 | (sig << 13);
				float out;
				std::memcpy(&out, &f, sizeof(out));
				return out;
			}
			uint32_t f = sign | uint32_t(((h_exp >> 10) - 15 + 127)) << 23 | (uint32_t(h_sig) << 13);
			float out;
			std::memcpy(&out, &f, sizeof(out));
			return out;
		};

		auto readVal = [&](size_t idx) -> float {
			if (isF32) {
				const float *data = out.GetTensorData<float>();
				return data[idx];
			}
			const uint16_t *data = reinterpret_cast<const uint16_t *>(out.GetTensorData<void>());
			return f16ToF32(data[idx]);
		};

		const std::vector<int64_t> outShape = outInfo.GetShape();
		if (outShape.size() != 4 || outShape[0] != 1 || outShape[1] != 3) {
			if (errorOut) {
				*errorOut = QStringLiteral("Unexpected style transfer output shape.");
			}
			return QImage();
		}
		const int outH = static_cast<int>(outShape[2]);
		const int outW = static_cast<int>(outShape[3]);

		QImage styled(outW, outH, QImage::Format_RGB888);
		if (styled.isNull()) {
			if (errorOut) {
				*errorOut = QStringLiteral("Failed to allocate style transfer output image.");
			}
			return QImage();
		}

		const size_t planeSize = static_cast<size_t>(outW) * static_cast<size_t>(outH);
		for (int y = 0; y < outH; ++y) {
			uchar *row = styled.scanLine(y);
			for (int x = 0; x < outW; ++x) {
				const size_t idx = y * outW + x;
				const size_t rIdx = idx;
				const size_t gIdx = planeSize + idx;
				const size_t bIdx = 2 * planeSize + idx;
				
				float r = readVal(rIdx);
				float g = readVal(gIdx);
				float b = readVal(bIdx);
				
				// Clamp and convert to 0-255
				r = std::max(0.0f, std::min(1.0f, r));
				g = std::max(0.0f, std::min(1.0f, g));
				b = std::max(0.0f, std::min(1.0f, b));
				
				row[x * 3 + 0] = static_cast<uchar>(r * 255.0f);
				row[x * 3 + 1] = static_cast<uchar>(g * 255.0f);
				row[x * 3 + 2] = static_cast<uchar>(b * 255.0f);
			}
		}

		return styled;
	} catch (const std::exception &e) {
		if (errorOut) *errorOut = QString("Style transfer failed: %1").arg(e.what());
		return input.copy();
	} catch (...) {
		if (errorOut) *errorOut = QStringLiteral("Style transfer failed unexpectedly.");
		return input.copy();
	}
#endif
}

QImage AiModelRunner::estimateDepth(const QImage &input, QString *errorOut) {
	return estimateDepth(input, DepthEstimationParams(), errorOut);
}

QImage AiModelRunner::estimateDepth(const QImage &input, const DepthEstimationParams &params, QString *errorOut) {
#ifndef LASERAPP_USE_ONNXRUNTIME
	Q_UNUSED(input);
	Q_UNUSED(params);
	if (errorOut) {
		*errorOut = QStringLiteral("ONNX Runtime not enabled in this build.");
	}
	return QImage();
#else
	// Wrap everything in try-catch for maximum safety
	try {
		if (input.isNull()) {
			if (errorOut) *errorOut = QStringLiteral("Input image is empty.");
			return QImage();
		}
		
		// Try ONNX model first
		const QString modelPath = defaultDepthModelPath();
		if (!ensureDepthLoaded(modelPath, errorOut)) {
			// Fall back to CPU implementation
			return depthFallback(input, params);
		}
		if (input.width() <= 1 || input.height() <= 1) {
			if (errorOut) {
				*errorOut = QStringLiteral("Input image is too small.");
			}
			return QImage();
		}

		// MiDaS expects 256x256 input (or 384x384 for larger model)
		constexpr int kTarget = 256;
		QImage rgb = input.convertToFormat(QImage::Format_RGB888);
		QImage resized = rgb;
		if (rgb.width() != kTarget || rgb.height() != kTarget) {
			resized = rgb.scaled(kTarget, kTarget, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
		}
		if (resized.isNull()) {
			if (errorOut) {
				*errorOut = QStringLiteral("Failed to resize input image.");
			}
			return QImage();
		}

		std::vector<float> inputTensorValues(1 * 3 * kTarget * kTarget);
		for (int y = 0; y < kTarget; ++y) {
			const uchar *row = resized.constScanLine(y);
			for (int x = 0; x < kTarget; ++x) {
				const int idx = x * 3;
				const float r = row[idx + 0] / 255.0f;
				const float g = row[idx + 1] / 255.0f;
				const float b = row[idx + 2] / 255.0f;
				const int base = y * kTarget + x;
				inputTensorValues[0 * kTarget * kTarget + base] = r;
				inputTensorValues[1 * kTarget * kTarget + base] = g;
				inputTensorValues[2 * kTarget * kTarget + base] = b;
			}
		}

		std::array<int64_t, 4> inputShape{1, 3, kTarget, kTarget};
		Ort::MemoryInfo memInfo = Ort::MemoryInfo::CreateCpu(OrtDeviceAllocator, OrtMemTypeCPU);
		Ort::Value inputTensor = Ort::Value::CreateTensor<float>(memInfo, inputTensorValues.data(), inputTensorValues.size(), inputShape.data(), inputShape.size());

		std::vector<const char *> inputNames;
		std::vector<const char *> outputNames;
		{
			std::lock_guard<std::mutex> lock(mutex_);
			inputNames.reserve(depthInputNames_.size());
			for (const auto &s : depthInputNames_) inputNames.push_back(s.c_str());
			if (!depthOutputNames_.empty()) {
				outputNames.push_back(depthOutputNames_.front().c_str());
			}
		}
		if (outputNames.empty()) {
			if (errorOut) {
				*errorOut = QStringLiteral("Depth model has no output names.");
			}
			return QImage();
		}

		std::vector<Ort::Value> outputTensors;
		try {
			std::lock_guard<std::mutex> lock(mutex_);
			outputTensors = depthSession_->Run(Ort::RunOptions{nullptr}, inputNames.data(), &inputTensor, 1, outputNames.data(), outputNames.size());
		} catch (const std::exception &ex) {
			if (errorOut) {
				*errorOut = QStringLiteral("Depth estimation inference failed: %1").arg(ex.what());
			}
			return QImage();
		}

		if (outputTensors.empty()) {
			if (errorOut) {
				*errorOut = QStringLiteral("Depth estimation produced no outputs.");
			}
			return QImage();
		}

		Ort::Value &out = outputTensors[0];
		auto outInfo = out.GetTensorTypeAndShapeInfo();
		const auto elemType = outInfo.GetElementType();
		const bool isF32 = (elemType == ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT);
		const bool isF16 = (elemType == ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT16);
		if (!isF32 && !isF16) {
			if (errorOut) {
				*errorOut = QStringLiteral("Depth output tensor type not supported.");
			}
			return QImage();
		}

		auto f16ToF32 = [](uint16_t h) -> float {
			const uint16_t h_exp = (h & 0x7C00u);
			const uint16_t h_sig = (h & 0x03FFu);
			const uint32_t sign = (uint32_t)(h & 0x8000u) << 16;
			if (h_exp == 0x7C00u) {
				uint32_t f = sign | 0x7F800000u | (uint32_t(h_sig) << 13);
				float out;
				std::memcpy(&out, &f, sizeof(out));
				return out;
			}
			if (h_exp == 0) {
				if (h_sig == 0) {
					uint32_t f = sign;
					float out;
					std::memcpy(&out, &f, sizeof(out));
					return out;
				}
				int exp = -14;
				uint32_t sig = h_sig;
				while ((sig & 0x0400u) == 0) {
					sig <<= 1;
					exp -= 1;
				}
				sig &= 0x03FFu;
				uint32_t f = sign | uint32_t(exp + 127) << 23 | (sig << 13);
				float out;
				std::memcpy(&out, &f, sizeof(out));
				return out;
			}
			uint32_t f = sign | uint32_t(((h_exp >> 10) - 15 + 127)) << 23 | (uint32_t(h_sig) << 13);
			float out;
			std::memcpy(&out, &f, sizeof(out));
			return out;
		};

		auto readVal = [&](size_t idx) -> float {
			if (isF32) {
				const float *data = out.GetTensorData<float>();
				return data[idx];
			}
			const uint16_t *data = reinterpret_cast<const uint16_t *>(out.GetTensorData<void>());
			return f16ToF32(data[idx]);
		};

		const std::vector<int64_t> outShape = outInfo.GetShape();
		if (outShape.size() != 4 || outShape[0] != 1 || outShape[1] != 1) {
			if (errorOut) {
				*errorOut = QStringLiteral("Unexpected depth output shape.");
			}
			return QImage();
		}
		const int outH = static_cast<int>(outShape[2]);
		const int outW = static_cast<int>(outShape[3]);

		QImage depth(outW, outH, QImage::Format_Grayscale8);
		if (depth.isNull()) {
			if (errorOut) {
				*errorOut = QStringLiteral("Failed to allocate depth output image.");
			}
			return QImage();
		}

		// Find min/max for normalization
		float minVal = std::numeric_limits<float>::max();
		float maxVal = std::numeric_limits<float>::lowest();
		for (int y = 0; y < outH; ++y) {
			for (int x = 0; x < outW; ++x) {
				const size_t idx = y * outW + x;
				float val = readVal(idx);
				minVal = std::min(minVal, val);
				maxVal = std::max(maxVal, val);
			}
		}

		const float range = maxVal - minVal;
		if (range <= 0.0f) {
			depth.fill(128); // Neutral gray
		} else {
			for (int y = 0; y < outH; ++y) {
				uchar *row = depth.scanLine(y);
				for (int x = 0; x < outW; ++x) {
					const size_t idx = y * outW + x;
					float val = readVal(idx);
					float normalized = (val - minVal) / range;
					row[x] = static_cast<uchar>(normalized * 255.0f);
				}
			}
		}

		return depth;
	} catch (const std::exception &e) {
		if (errorOut) *errorOut = QString("Depth estimation failed: %1").arg(e.what());
		return QImage();
	} catch (...) {
		if (errorOut) *errorOut = QStringLiteral("Depth estimation failed unexpectedly.");
		return QImage();
	}
#endif
}

QVector<QRectF> AiModelRunner::detectFaces(const QImage &input, QString *errorOut) {
#ifndef LASERAPP_USE_ONNXRUNTIME
	QVector<QRectF> faces;
	if (input.isNull()) {
		if (errorOut) *errorOut = QStringLiteral("Input image is empty.");
		return faces;
	}
	
	// Simple skin-color based face detection as fallback
	// In production, use BlazeFace or RetinaFace ONNX model
	const int w = input.width();
	const int h = input.height();
	
	// Scan for skin-colored regions
	QImage skin(w, h, QImage::Format_Grayscale8);
	skin.fill(0);
	
	const QImage input32 = input.format() == QImage::Format_ARGB32
	                            ? input
	                            : input.convertToFormat(QImage::Format_ARGB32);
	for (int y = 0; y < h; ++y) {
		uchar *srow = skin.scanLine(y);
		const auto *inRow = reinterpret_cast<const QRgb *>(input32.constScanLine(y));
		for (int x = 0; x < w; ++x) {
			QRgb px = inRow[x];
			int r = qRed(px), g = qGreen(px), b = qBlue(px);
			// Simple skin color detection in RGB space
			bool isSkin = (r > 95 && g > 40 && b > 20 &&
						   r > g && r > b &&
						   (r - g) > 15 && (r - b) > 15 &&
						   std::abs(r - g) <= 100);
			srow[x] = isSkin ? 255 : 0;
		}
	}
	
	// Find connected components (simplified)
	std::vector<QRect> regions;
	std::vector<std::vector<bool>> visited(h, std::vector<bool>(w, false));
	
	for (int y = 0; y < h; ++y) {
		for (int x = 0; x < w; ++x) {
			if (visited[y][x] || skin.constScanLine(y)[x] == 0) continue;
			
			int minX = x, maxX = x, minY = y, maxY = y;
			std::vector<std::pair<int,int>> stack;
			stack.push_back({x, y});
			
			while (!stack.empty()) {
				auto [cx, cy] = stack.back();
				stack.pop_back();
				if (cx < 0 || cx >= w || cy < 0 || cy >= h) continue;
				if (visited[cy][cx] || skin.constScanLine(cy)[cx] == 0) continue;
				visited[cy][cx] = true;
				minX = std::min(minX, cx);
				maxX = std::max(maxX, cx);
				minY = std::min(minY, cy);
				maxY = std::max(maxY, cy);
				stack.push_back({cx+1, cy});
				stack.push_back({cx-1, cy});
				stack.push_back({cx, cy+1});
				stack.push_back({cx, cy-1});
			}
			
			int rw = maxX - minX + 1;
			int rh = maxY - minY + 1;
			double aspect = double(rw) / double(rh);
			// Face-like aspect ratio filter
			if (rw > 20 && rh > 20 && aspect > 0.5 && aspect < 1.5) {
				regions.push_back(QRect(minX, minY, rw, rh));
			}
		}
	}
	
	for (const QRect &r : regions) {
		faces.append(QRectF(r));
	}
	
	return faces;
#else
	try {
		if (input.isNull()) {
			if (errorOut) *errorOut = QStringLiteral("Input image is empty.");
			return QVector<QRectF>();
		}
		
		// Try ONNX model first
		const QString modelPath = defaultFaceDetectModelPath();
		if (!ensureFaceDetectLoaded(modelPath, errorOut)) {
			return QVector<QRectF>();
		}
		if (input.width() <= 1 || input.height() <= 1) {
			if (errorOut) {
				*errorOut = QStringLiteral("Input image is too small.");
			}
			return QVector<QRectF>();
		}

		// BlazeFace expects 128x128 input
		constexpr int kTarget = 128;
		QImage rgb = input.convertToFormat(QImage::Format_RGB888);
		QImage resized = rgb;
		if (rgb.width() != kTarget || rgb.height() != kTarget) {
			resized = rgb.scaled(kTarget, kTarget, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
		}
		if (resized.isNull()) {
			if (errorOut) {
				*errorOut = QStringLiteral("Failed to resize input image.");
			}
			return QVector<QRectF>();
		}

		std::vector<float> inputTensorValues(1 * 3 * kTarget * kTarget);
		for (int y = 0; y < kTarget; ++y) {
			const uchar *row = resized.constScanLine(y);
			for (int x = 0; x < kTarget; ++x) {
				const int idx = x * 3;
				const float r = row[idx + 0] / 255.0f;
				const float g = row[idx + 1] / 255.0f;
				const float b = row[idx + 2] / 255.0f;
				const int base = y * kTarget + x;
				inputTensorValues[0 * kTarget * kTarget + base] = r;
				inputTensorValues[1 * kTarget * kTarget + base] = g;
				inputTensorValues[2 * kTarget * kTarget + base] = b;
			}
		}

		std::array<int64_t, 4> inputShape{1, 3, kTarget, kTarget};
		Ort::MemoryInfo memInfo = Ort::MemoryInfo::CreateCpu(OrtDeviceAllocator, OrtMemTypeCPU);
		Ort::Value inputTensor = Ort::Value::CreateTensor<float>(memInfo, inputTensorValues.data(), inputTensorValues.size(), inputShape.data(), inputShape.size());

		std::vector<const char *> inputNames;
		std::vector<const char *> outputNames;
		{
			std::lock_guard<std::mutex> lock(mutex_);
			inputNames.reserve(faceDetectInputNames_.size());
			for (const auto &s : faceDetectInputNames_) inputNames.push_back(s.c_str());
			outputNames.reserve(faceDetectOutputNames_.size());
			for (const auto &s : faceDetectOutputNames_) outputNames.push_back(s.c_str());
		}
		if (outputNames.empty()) {
			if (errorOut) {
				*errorOut = QStringLiteral("Face detect model has no output names.");
			}
			return QVector<QRectF>();
		}

		std::vector<Ort::Value> outputTensors;
		try {
			std::lock_guard<std::mutex> lock(mutex_);
			outputTensors = faceDetectSession_->Run(Ort::RunOptions{nullptr}, inputNames.data(), &inputTensor, 1, outputNames.data(), outputNames.size());
		} catch (const std::exception &ex) {
			if (errorOut) {
				*errorOut = QStringLiteral("Face detection inference failed: %1").arg(ex.what());
			}
			return QVector<QRectF>();
		}

		if (outputTensors.empty()) {
			if (errorOut) {
				*errorOut = QStringLiteral("Face detection produced no outputs.");
			}
			return QVector<QRectF>();
		}

		// Process detections (simplified - assuming BlazeFace-like output)
		QVector<QRectF> faces;
		if (outputTensors.size() >= 1) {
			Ort::Value &out = outputTensors[0];
			auto outInfo = out.GetTensorTypeAndShapeInfo();
			const auto elemType = outInfo.GetElementType();
			const bool isF32 = (elemType == ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT);
			const bool isF16 = (elemType == ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT16);
			if (!isF32 && !isF16) {
				if (errorOut) {
					*errorOut = QStringLiteral("Face detect output tensor type not supported.");
				}
				return QVector<QRectF>();
			}

			auto f16ToF32 = [](uint16_t h) -> float {
				const uint16_t h_exp = (h & 0x7C00u);
				const uint16_t h_sig = (h & 0x03FFu);
				const uint32_t sign = (uint32_t)(h & 0x8000u) << 16;
				if (h_exp == 0x7C00u) {
					uint32_t f = sign | 0x7F800000u | (uint32_t(h_sig) << 13);
					float out;
					std::memcpy(&out, &f, sizeof(out));
					return out;
				}
				if (h_exp == 0) {
					if (h_sig == 0) {
						uint32_t f = sign;
						float out;
						std::memcpy(&out, &f, sizeof(out));
						return out;
					}
					int exp = -14;
					uint32_t sig = h_sig;
					while ((sig & 0x0400u) == 0) {
						sig <<= 1;
						exp -= 1;
					}
					sig &= 0x03FFu;
					uint32_t f = sign | uint32_t(exp + 127) << 23 | (sig << 13);
					float out;
					std::memcpy(&out, &f, sizeof(out));
					return out;
				}
				uint32_t f = sign | uint32_t(((h_exp >> 10) - 15 + 127)) << 23 | (uint32_t(h_sig) << 13);
				float out;
				std::memcpy(&out, &f, sizeof(out));
				return out;
			};

			auto readVal = [&](size_t idx) -> float {
				if (isF32) {
					const float *data = out.GetTensorData<float>();
					return data[idx];
				}
				const uint16_t *data = reinterpret_cast<const uint16_t *>(out.GetTensorData<void>());
				return f16ToF32(data[idx]);
			};

			const std::vector<int64_t> outShape = outInfo.GetShape();
			if (outShape.size() >= 2) {
				const int numDetections = static_cast<int>(outShape[0]);
				const int featuresPerDetection = static_cast<int>(outShape[1]);
				
				for (int i = 0; i < numDetections; ++i) {
					if (featuresPerDetection >= 5) { // x, y, w, h, confidence
						const size_t baseIdx = i * featuresPerDetection;
						float confidence = readVal(baseIdx + 4);
						if (confidence > 0.5f) { // Confidence threshold
							float x = readVal(baseIdx + 0) * input.width();
							float y = readVal(baseIdx + 1) * input.height();
							float w = readVal(baseIdx + 2) * input.width();
							float h = readVal(baseIdx + 3) * input.height();
							
							QRectF faceRect(x - w/2, y - h/2, w, h);
							faces.append(faceRect);
						}
					}
				}
			}
		}

		return faces;
	} catch (const std::exception &e) {
		if (errorOut) *errorOut = QString("Face detection failed: %1").arg(e.what());
		return QVector<QRectF>();
	} catch (...) {
		if (errorOut) *errorOut = QStringLiteral("Face detection failed unexpectedly.");
		return QVector<QRectF>();
	}
#endif
}

QImage AiModelRunner::enhanceFaces(const QImage &input, QString *errorOut) {
	return enhanceFaces(input, FaceEnhanceParams(), errorOut);
}

QImage AiModelRunner::enhanceFaces(const QImage &input, const FaceEnhanceParams &params, QString *errorOut) {
	if (input.isNull()) {
		if (errorOut) *errorOut = QStringLiteral("Input image is empty.");
		return QImage();
	}
	
	if (params.detectOnly) {
		// Just detect, return input
		return input;
	}
	
	// Detect faces
	QVector<QRectF> faces = detectFaces(input, nullptr);
	if (faces.isEmpty()) {
		return input; // No faces to enhance
	}
	
	// Simple sharpening enhancement for face regions
	QImage result = input.convertToFormat(QImage::Format_ARGB32);
	const int w = result.width();
	const int h = result.height();
	
	for (const QRectF &face : faces) {
		int fx = std::max(0, int(face.left()));
		int fy = std::max(0, int(face.top()));
		int fw = std::min(w - fx, int(face.width()));
		int fh = std::min(h - fy, int(face.height()));
		
		// Apply unsharp mask to face region
		for (int y = fy + 1; y < fy + fh - 1; ++y) {
			QRgb *row = reinterpret_cast<QRgb *>(result.scanLine(y));
			const auto *rowPrev = reinterpret_cast<const QRgb *>(result.constScanLine(y - 1));
			const auto *rowNext = reinterpret_cast<const QRgb *>(result.constScanLine(y + 1));
			for (int x = fx + 1; x < fx + fw - 1; ++x) {
				// 3x3 Laplacian — only center row and top/bottom center
				// weights: center=5, N/S/E/W=-1, diagonals=0
				int sumR = 5 * qRed(row[x])   - qRed(row[x-1])   - qRed(row[x+1])   - qRed(rowPrev[x])   - qRed(rowNext[x]);
				int sumG = 5 * qGreen(row[x]) - qGreen(row[x-1]) - qGreen(row[x+1]) - qGreen(rowPrev[x]) - qGreen(rowNext[x]);
				int sumB = 5 * qBlue(row[x])  - qBlue(row[x-1])  - qBlue(row[x+1])  - qBlue(rowPrev[x])  - qBlue(rowNext[x]);
				QRgb center = row[x];
				double strength = params.enhanceStrength * 0.5;
				int r = std::clamp(qRed(center) + int(sumR * strength), 0, 255);
				int g = std::clamp(qGreen(center) + int(sumG * strength), 0, 255);
				int b = std::clamp(qBlue(center) + int(sumB * strength), 0, 255);
				row[x] = qRgba(r, g, b, qAlpha(center));
			}
		}
	}
	
	return result;
}

QVector<OcrResult> AiModelRunner::detectText(const QImage &input, QString *errorOut) {
	return detectText(input, OcrParams(), errorOut);
}

QVector<OcrResult> AiModelRunner::detectText(const QImage &input, const OcrParams &params, QString *errorOut) {
	QVector<OcrResult> results;
	if (input.isNull()) {
		if (errorOut) *errorOut = QStringLiteral("Input image is empty.");
		return results;
	}
	
	// Simple MSER-like text region detection as fallback
	// In production, use PaddleOCR or EAST ONNX models
	const int w = input.width();
	const int h = input.height();
	QImage gray = input.convertToFormat(QImage::Format_Grayscale8);
	
	// Find regions with high variance (text-like)
	const int blockSize = 32;
	for (int by = 0; by < h - blockSize; by += blockSize / 2) {
		for (int bx = 0; bx < w - blockSize; bx += blockSize / 2) {
			double sum = 0, sumSq = 0;
			int count = 0;
			for (int y = by; y < by + blockSize && y < h; ++y) {
				for (int x = bx; x < bx + blockSize && x < w; ++x) {
					int val = gray.constScanLine(y)[x];
					sum += val;
					sumSq += val * val;
					count++;
				}
			}
			if (count == 0) continue;
			double mean = sum / count;
			double variance = (sumSq / count) - (mean * mean);
			
			// High variance suggests text
			if (variance > 500 && variance < 5000) {
				OcrResult result;
				result.boundingBox = QRectF(bx, by, blockSize, blockSize);
				result.confidence = std::min(1.0, variance / 3000.0);
				result.text = params.detectBoxesOnly ? QString() : QStringLiteral("[text region]");
				result.angle = 0;
				if (result.confidence >= params.confidenceThreshold) {
					results.append(result);
				}
			}
		}
	}
	
	return results;
}

QPainterPath AiModelRunner::textToVectorPath(const QImage &input, const QRectF &region, QString *errorOut) {
	QPainterPath path;
	if (input.isNull()) {
		if (errorOut) *errorOut = QStringLiteral("Input image is empty.");
		return path;
	}
	
	// Extract region and vectorize edges
	QImage regionImg = input.copy(region.toRect()).convertToFormat(QImage::Format_Grayscale8);
	
	// Threshold
	for (int y = 0; y < regionImg.height(); ++y) {
		uchar *row = regionImg.scanLine(y);
		for (int x = 0; x < regionImg.width(); ++x) {
			row[x] = row[x] < 128 ? 255 : 0;
		}
	}
	
	// Use existing vectorize
	VectorizeParams params;
	params.simplifyLevel = 1;
	path = vectorizeFallback(regionImg, params);
	
	// Translate to original position
	path.translate(region.topLeft());
	
	return path;
}

QVector<SegmentedObject> AiModelRunner::segmentObjects(const QImage &input, QString *errorOut) {
	return segmentObjects(input, SegmentationParams(), errorOut);
}

QVector<SegmentedObject> AiModelRunner::segmentObjects(const QImage &input, const SegmentationParams &params, QString *errorOut) {
	try {
		QVector<SegmentedObject> objects;
		if (input.isNull()) {
			if (errorOut) *errorOut = QStringLiteral("Input image is empty.");
			return objects;
		}
		
		const int w = input.width();
		const int h = input.height();
		if (w > 4096 || h > 4096 || w * 1LL * h > 8*1024*1024) {
			if (errorOut) *errorOut = QStringLiteral("Image too large for segmentation.");
			return objects;
		}
		
		// Simple color-based segmentation as fallback
		// In production, use YOLO or SAM ONNX models
		
		// K-means clustering for segmentation
		const int k = std::max(1, std::min(params.maxObjects, 5));
		std::vector<QRgb> centroids;
	
	// Initialize centroids from random samples
	const QImage input32 = input.format() == QImage::Format_ARGB32
	                            ? input
	                            : input.convertToFormat(QImage::Format_ARGB32);
	std::mt19937 rng(std::random_device{}());
	std::uniform_int_distribution<int> distX(0, w - 1);
	std::uniform_int_distribution<int> distY(0, h - 1);
	for (int i = 0; i < k; ++i) {
		int x = distX(rng);
		int y = distY(rng);
		const auto *row = reinterpret_cast<const QRgb *>(input32.constScanLine(y));
		centroids.push_back(row[x]);
	}
	
	// Assign pixels to clusters
	std::vector<std::vector<int>> labels(h, std::vector<int>(w, 0));
	for (int iter = 0; iter < 10; ++iter) {
		// Assign
		for (int y = 0; y < h; ++y) {
			const auto *inRow = reinterpret_cast<const QRgb *>(input32.constScanLine(y));
			for (int x = 0; x < w; ++x) {
				QRgb px = inRow[x];
				int bestC = 0;
				double bestDist = std::numeric_limits<double>::max();
				for (int c = 0; c < k; ++c) {
					double dr = qRed(px) - qRed(centroids[c]);
					double dg = qGreen(px) - qGreen(centroids[c]);
					double db = qBlue(px) - qBlue(centroids[c]);
					double dist = dr*dr + dg*dg + db*db;
					if (dist < bestDist) {
						bestDist = dist;
						bestC = c;
					}
				}
				labels[y][x] = bestC;
			}
		}
		
		// Update centroids
		std::vector<long long> sumR(k, 0), sumG(k, 0), sumB(k, 0);
		std::vector<int> counts(k, 0);
		for (int y = 0; y < h; ++y) {
			const auto *inRow = reinterpret_cast<const QRgb *>(input32.constScanLine(y));
			for (int x = 0; x < w; ++x) {
				int c = labels[y][x];
				QRgb px = inRow[x];
				sumR[c] += qRed(px);
				sumG[c] += qGreen(px);
				sumB[c] += qBlue(px);
				counts[c]++;
			}
		}
		for (int c = 0; c < k; ++c) {
			if (counts[c] > 0) {
				centroids[c] = qRgb(int(sumR[c] / counts[c]), int(sumG[c] / counts[c]), int(sumB[c] / counts[c]));
			}
		}
	}
	
	// Create objects from clusters
	for (int c = 0; c < k; ++c) {
		int minX = w, maxX = 0, minY = h, maxY = 0;
		int count = 0;
		for (int y = 0; y < h; ++y) {
			for (int x = 0; x < w; ++x) {
				if (labels[y][x] == c) {
					minX = std::min(minX, x);
					maxX = std::max(maxX, x);
					minY = std::min(minY, y);
					maxY = std::max(maxY, y);
					count++;
				}
			}
		}
		
		if (count < 10) continue; // Skip tiny regions
		
		SegmentedObject obj;
		obj.label = QStringLiteral("Object %1").arg(c + 1);
		obj.boundingBox = QRectF(minX, minY, maxX - minX + 1, maxY - minY + 1);
		obj.confidence = double(count) / (w * h);
		
		if (params.outputMasks) {
			obj.mask = QImage(w, h, QImage::Format_Grayscale8);
			obj.mask.fill(0);
			for (int y = 0; y < h; ++y) {
				uchar *row = obj.mask.scanLine(y);
				for (int x = 0; x < w; ++x) {
					if (labels[y][x] == c) row[x] = 255;
				}
			}
		}
		
		if (obj.confidence >= params.confidenceThreshold || count >= 100) {
			objects.append(obj);
		}
	}
	
	return objects;
	} catch (const std::exception &e) {
		if (errorOut) *errorOut = QString("Segmentation failed: %1").arg(e.what());
		return QVector<SegmentedObject>();
	} catch (...) {
		if (errorOut) *errorOut = QStringLiteral("Segmentation failed unexpectedly.");
		return QVector<SegmentedObject>();
	}
}

QVector<MaterialResult> AiModelRunner::classifyMaterial(const QImage &input, QString *errorOut) {
	return classifyMaterial(input, MaterialClassifyParams(), errorOut);
}

QVector<MaterialResult> AiModelRunner::classifyMaterial(const QImage &input, const MaterialClassifyParams &params, QString *errorOut) {
	QVector<MaterialResult> results;
	if (input.isNull()) {
		if (errorOut) *errorOut = QStringLiteral("Input image is empty.");
		return results;
	}
	
	// Simple heuristic material classification based on color/texture
	// In production, use a trained material classifier model
	const int w = input.width();
	const int h = input.height();
	
	// Analyze color distribution
	double avgR = 0, avgG = 0, avgB = 0;
	double variance = 0;
	int count = 0;
	
	const QImage mat32 = input.format() == QImage::Format_ARGB32
	                         ? input
	                         : input.convertToFormat(QImage::Format_ARGB32);
	for (int y = 0; y < h; y += 4) {
		const auto *row = reinterpret_cast<const QRgb *>(mat32.constScanLine(y));
		for (int x = 0; x < w; x += 4) {
			QRgb px = row[x];
			avgR += qRed(px);
			avgG += qGreen(px);
			avgB += qBlue(px);
			count++;
		}
	}
	avgR /= count;
	avgG /= count;
	avgB /= count;
	
	for (int y = 0; y < h; y += 4) {
		const auto *row = reinterpret_cast<const QRgb *>(mat32.constScanLine(y));
		for (int x = 0; x < w; x += 4) {
			int g = qGray(row[x]);
			double avgGray = (avgR + avgG + avgB) / 3.0;
			variance += (g - avgGray) * (g - avgGray);
		}
	}
	variance /= count;
	
	// Classify based on color and texture
	struct MaterialHeuristic {
		QString name;
		double rRange[2], gRange[2], bRange[2];
		double varRange[2];
		int power, speed, passes;
	};
	
	std::vector<MaterialHeuristic> materials = {
		{"Plywood (3mm)", {150, 255}, {100, 200}, {50, 150}, {200, 2000}, 80, 800, 1},
		{"MDF (3mm)", {120, 180}, {80, 140}, {60, 120}, {100, 800}, 85, 600, 1},
		{"Acrylic (3mm)", {100, 255}, {100, 255}, {100, 255}, {50, 500}, 70, 300, 1},
		{"Leather", {80, 180}, {40, 120}, {20, 80}, {300, 2000}, 40, 1500, 1},
		{"Paper/Cardboard", {200, 255}, {180, 255}, {150, 255}, {100, 1000}, 20, 2000, 1},
		{"Cork", {150, 220}, {100, 160}, {60, 120}, {500, 3000}, 35, 1200, 1},
		{"Fabric", {0, 255}, {0, 255}, {0, 255}, {1000, 5000}, 25, 1800, 1},
		{"Glass (engraving)", {200, 255}, {200, 255}, {200, 255}, {0, 200}, 90, 400, 2},
	};
	
	for (const auto &mat : materials) {
		double score = 0;
		if (avgR >= mat.rRange[0] && avgR <= mat.rRange[1]) score += 0.25;
		if (avgG >= mat.gRange[0] && avgG <= mat.gRange[1]) score += 0.25;
		if (avgB >= mat.bRange[0] && avgB <= mat.bRange[1]) score += 0.25;
		if (variance >= mat.varRange[0] && variance <= mat.varRange[1]) score += 0.25;
		
		if (score > 0.3) {
			MaterialResult result;
			result.material = mat.name;
			result.confidence = score;
			result.suggestedPowerPercent = mat.power;
			result.suggestedSpeedMmPerMin = mat.speed;
			result.suggestedPasses = mat.passes;
			results.append(result);
		}
	}
	
	// Sort by confidence
	std::sort(results.begin(), results.end(), [](const MaterialResult &a, const MaterialResult &b) {
		return a.confidence > b.confidence;
	});
	
	// Limit to topK
	while (results.size() > params.topK) {
		results.removeLast();
	}
	
	return results;
}

QImage AiModelRunner::colorizeImage(const QImage &input, QString *errorOut) {
	return colorizeImage(input, ColorizeParams(), errorOut);
}

QImage AiModelRunner::colorizeImage(const QImage &input, const ColorizeParams &params, QString *errorOut) {
	try {
		if (input.isNull()) {
			if (errorOut) *errorOut = QStringLiteral("Input image is empty.");
			return QImage();
		}
		
		// Try ONNX model first
		const QString modelPath = defaultColorizeModelPath();
		if (ensureColorizeLoaded(modelPath, nullptr)) {
			// TODO: Full DeOldify ONNX inference when model is available
		}
		
		return colorizeFallback(input, params);
	} catch (const std::exception &e) {
		if (errorOut) *errorOut = QString("Colorize failed: %1").arg(e.what());
		return input.copy();
	} catch (...) {
		if (errorOut) *errorOut = QStringLiteral("Colorize failed unexpectedly.");
		return input.copy();
	}
}

QImage AiModelRunner::inpaintImage(const QImage &input, const QImage &mask, QString *errorOut) {
	return inpaintImage(input, mask, InpaintParams(), errorOut);
}

QImage AiModelRunner::inpaintImage(const QImage &input, const QImage &mask, const InpaintParams &params, QString *errorOut) {
	try {
		if (input.isNull()) {
			if (errorOut) *errorOut = QStringLiteral("Input image is empty.");
			return QImage();
		}
		if (mask.isNull()) {
			if (errorOut) *errorOut = QStringLiteral("Mask image is empty.");
			return input;
		}
		
		// Try ONNX model first
		const QString modelPath = defaultInpaintModelPath();
		if (ensureInpaintLoaded(modelPath, nullptr)) {
			// TODO: Full LaMa ONNX inference when model is available
		}
		
		return inpaintFallback(input, mask, params);
	} catch (const std::exception &e) {
		if (errorOut) *errorOut = QString("Inpaint failed: %1").arg(e.what());
		return input.copy();
	} catch (...) {
		if (errorOut) *errorOut = QStringLiteral("Inpaint failed unexpectedly.");
		return input.copy();
	}
}

QPainterPath AiModelRunner::vectorizeImage(const QImage &input, QString *errorOut) {
	return vectorizeImage(input, VectorizeParams(), errorOut);
}

QPainterPath AiModelRunner::vectorizeImage(const QImage &input, const VectorizeParams &params, QString *errorOut) {
#ifndef LASERAPP_USE_ONNXRUNTIME
	Q_UNUSED(input);
	Q_UNUSED(params);
	if (errorOut) {
		*errorOut = QStringLiteral("ONNX Runtime not enabled in this build.");
	}
	qDebug() << "Vectorize: ONNX Runtime not enabled";
	return QPainterPath();
#else
	try {
		if (input.isNull()) {
			if (errorOut) *errorOut = QStringLiteral("Input image is empty.");
			return QPainterPath();
		}
		
		// Try ONNX segmentation model for vectorization
		const QString modelPath = defaultSegmentModelPath();
		if (!ensureSegmentLoaded(modelPath, errorOut)) {
			// Fall back to CPU implementation
			qDebug() << "Vectorize: Falling back to CPU implementation";
			return vectorizeFallback(input, params);
		}
		if (input.width() <= 1 || input.height() <= 1) {
			if (errorOut) {
				*errorOut = QStringLiteral("Input image is too small.");
			}
			return QPainterPath();
		}

		// Segmentation models typically expect 640x640 or similar
		constexpr int kTarget = 640;
		QImage rgb = input.convertToFormat(QImage::Format_RGB888);
		QImage resized = rgb;
		if (rgb.width() != kTarget || rgb.height() != kTarget) {
			resized = rgb.scaled(kTarget, kTarget, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
		}
		if (resized.isNull()) {
			if (errorOut) {
				*errorOut = QStringLiteral("Failed to resize input image.");
			}
			return QPainterPath();
		}

		std::vector<float> inputTensorValues(1 * 3 * kTarget * kTarget);
		for (int y = 0; y < kTarget; ++y) {
			const uchar *row = resized.constScanLine(y);
			for (int x = 0; x < kTarget; ++x) {
				const int idx = x * 3;
				const float r = row[idx + 0] / 255.0f;
				const float g = row[idx + 1] / 255.0f;
				const float b = row[idx + 2] / 255.0f;
				const int base = y * kTarget + x;
				inputTensorValues[0 * kTarget * kTarget + base] = r;
				inputTensorValues[1 * kTarget * kTarget + base] = g;
				inputTensorValues[2 * kTarget * kTarget + base] = b;
			}
		}

		std::array<int64_t, 4> inputShape{1, 3, kTarget, kTarget};
		Ort::MemoryInfo memInfo = Ort::MemoryInfo::CreateCpu(OrtDeviceAllocator, OrtMemTypeCPU);
		Ort::Value inputTensor = Ort::Value::CreateTensor<float>(memInfo, inputTensorValues.data(), inputTensorValues.size(), inputShape.data(), inputShape.size());

		std::vector<const char *> inputNames;
		std::vector<const char *> outputNames;
		{
			std::lock_guard<std::mutex> lock(mutex_);
			inputNames.reserve(segmentInputNames_.size());
			for (const auto &s : segmentInputNames_) inputNames.push_back(s.c_str());
			outputNames.reserve(segmentOutputNames_.size());
			for (const auto &s : segmentOutputNames_) outputNames.push_back(s.c_str());
		}
		if (outputNames.empty()) {
			if (errorOut) {
				*errorOut = QStringLiteral("Segmentation model has no output names.");
			}
			return QPainterPath();
		}

		std::vector<Ort::Value> outputTensors;
		try {
			std::lock_guard<std::mutex> lock(mutex_);
			outputTensors = segmentSession_->Run(Ort::RunOptions{nullptr}, inputNames.data(), &inputTensor, 1, outputNames.data(), outputNames.size());
		} catch (const std::exception &ex) {
			if (errorOut) {
				*errorOut = QStringLiteral("Vectorization inference failed: %1").arg(ex.what());
			}
			return QPainterPath();
		}

		if (outputTensors.empty()) {
			if (errorOut) {
				*errorOut = QStringLiteral("Vectorization produced no outputs.");
			}
			return QPainterPath();
		}

		// Process segmentation mask and convert to vector path
		// This is a simplified implementation - real vectorization would be more complex
		QPainterPath path;
		
		if (outputTensors.size() >= 1) {
			Ort::Value &out = outputTensors[0];
			auto outInfo = out.GetTensorTypeAndShapeInfo();
			const auto elemType = outInfo.GetElementType();
			const bool isF32 = (elemType == ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT);
			const bool isF16 = (elemType == ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT16);
			if (!isF32 && !isF16) {
				if (errorOut) {
					*errorOut = QStringLiteral("Vectorization output tensor type not supported.");
				}
				return QPainterPath();
			}

			auto f16ToF32 = [](uint16_t h) -> float {
				const uint16_t h_exp = (h & 0x7C00u);
				const uint16_t h_sig = (h & 0x03FFu);
				const uint32_t sign = (uint32_t)(h & 0x8000u) << 16;
				if (h_exp == 0x7C00u) {
					uint32_t f = sign | 0x7F800000u | (uint32_t(h_sig) << 13);
					float out;
					std::memcpy(&out, &f, sizeof(out));
					return out;
				}
				if (h_exp == 0) {
					if (h_sig == 0) {
						uint32_t f = sign;
						float out;
						std::memcpy(&out, &f, sizeof(out));
						return out;
					}
					int exp = -14;
					uint32_t sig = h_sig;
					while ((sig & 0x0400u) == 0) {
						sig <<= 1;
						exp -= 1;
					}
					sig &= 0x03FFu;
					uint32_t f = sign | uint32_t(exp + 127) << 23 | (sig << 13);
					float out;
					std::memcpy(&out, &f, sizeof(out));
					return out;
				}
				uint32_t f = sign | uint32_t(((h_exp >> 10) - 15 + 127)) << 23 | (uint32_t(h_sig) << 13);
				float out;
				std::memcpy(&out, &f, sizeof(out));
				return out;
			};

			auto readVal = [&](size_t idx) -> float {
				if (isF32) {
					const float *data = out.GetTensorData<float>();
					return data[idx];
				}
				const uint16_t *data = reinterpret_cast<const uint16_t *>(out.GetTensorData<void>());
				return f16ToF32(data[idx]);
			};

			const std::vector<int64_t> outShape = outInfo.GetShape();
			if (outShape.size() >= 3) {
				const int outH = static_cast<int>(outShape[outShape.size() - 2]);
				const int outW = static_cast<int>(outShape[outShape.size() - 1]);
				const int numClasses = (outShape.size() >= 4) ? static_cast<int>(outShape[1]) : 1;
				
				// Create binary mask for the first class (assuming class 0 is background)
				std::vector<bool> mask(outH * outW, false);
				for (int y = 0; y < outH; ++y) {
					for (int x = 0; x < outW; ++x) {
						const size_t idx = y * outW + x;
						float maxProb = 0.0f;
						int bestClass = 0;
						
						for (int c = 0; c < numClasses; ++c) {
							const size_t classIdx = c * outH * outW + idx;
							float prob = readVal(classIdx);
							if (prob > maxProb) {
								maxProb = prob;
								bestClass = c;
							}
						}
						
						// Consider it foreground if not class 0 (background)
						mask[idx] = (bestClass != 0);
					}
				}
				
				// Simple contour tracing (Marching Squares algorithm simplified)
				const float scaleX = static_cast<float>(input.width()) / outW;
				const float scaleY = static_cast<float>(input.height()) / outH;
				
				for (int y = 0; y < outH - 1; ++y) {
					for (int x = 0; x < outW - 1; ++x) {
						const int idx = y * outW + x;
						const bool tl = mask[idx];
						const bool tr = mask[idx + 1];
						const bool bl = mask[idx + outW];
						const bool br = mask[idx + outW + 1];
						
						// If this cell has a boundary, add a rectangle approximation
						if (tl != tr || tl != bl || tl != br) {
							const float rx = x * scaleX;
							const float ry = y * scaleY;
							const float rw = scaleX;
							const float rh = scaleY;
							path.addRect(rx, ry, rw, rh);
						}
					}
				}
			}
		}

		return path;
	} catch (const std::exception &e) {
		if (errorOut) *errorOut = QString("Vectorize failed: %1").arg(e.what());
		return QPainterPath();
	} catch (...) {
		if (errorOut) *errorOut = QStringLiteral("Vectorize failed unexpectedly.");
		return QPainterPath();
	}
#endif
}

QImage AiModelRunner::detectEdges(const QImage &input, QString *errorOut) {
#ifndef LASERAPP_USE_ONNXRUNTIME
	Q_UNUSED(input);
	if (errorOut) {
		*errorOut = QStringLiteral("ONNX Runtime not enabled in this build.");
	}
	return QImage();
#else
	try {
		if (input.isNull()) {
			if (errorOut) *errorOut = QStringLiteral("Input image is empty.");
			return QImage();
		}
		
		// Try ONNX model first
		const QString modelPath = defaultEdgeDetectModelPath();
		if (!ensureEdgeDetectLoaded(modelPath, errorOut)) {
			return QImage();
		}
		if (input.width() <= 1 || input.height() <= 1) {
			if (errorOut) {
				*errorOut = QStringLiteral("Input image is too small.");
			}
			return QImage();
		}

		// HED expects 480x480 input
		constexpr int kTarget = 480;
		QImage rgb = input.convertToFormat(QImage::Format_RGB888);
		QImage resized = rgb;
		if (rgb.width() != kTarget || rgb.height() != kTarget) {
			resized = rgb.scaled(kTarget, kTarget, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
		}
		if (resized.isNull()) {
			if (errorOut) {
				*errorOut = QStringLiteral("Failed to resize input image.");
			}
			return QImage();
		}

		std::vector<float> inputTensorValues(1 * 3 * kTarget * kTarget);
		for (int y = 0; y < kTarget; ++y) {
			const uchar *row = resized.constScanLine(y);
			for (int x = 0; x < kTarget; ++x) {
				const int idx = x * 3;
				const float r = row[idx + 0] / 255.0f;
				const float g = row[idx + 1] / 255.0f;
				const float b = row[idx + 2] / 255.0f;
				const int base = y * kTarget + x;
				inputTensorValues[0 * kTarget * kTarget + base] = r;
				inputTensorValues[1 * kTarget * kTarget + base] = g;
				inputTensorValues[2 * kTarget * kTarget + base] = b;
			}
		}

		std::array<int64_t, 4> inputShape{1, 3, kTarget, kTarget};
		Ort::MemoryInfo memInfo = Ort::MemoryInfo::CreateCpu(OrtDeviceAllocator, OrtMemTypeCPU);
		Ort::Value inputTensor = Ort::Value::CreateTensor<float>(memInfo, inputTensorValues.data(), inputTensorValues.size(), inputShape.data(), inputShape.size());

		std::vector<const char *> inputNames;
		std::vector<const char *> outputNames;
		{
			std::lock_guard<std::mutex> lock(mutex_);
			inputNames.reserve(edgeInputNames_.size());
			for (const auto &s : edgeInputNames_) inputNames.push_back(s.c_str());
			if (!edgeOutputNames_.empty()) {
				outputNames.push_back(edgeOutputNames_.front().c_str());
			}
		}
		if (outputNames.empty()) {
			if (errorOut) {
				*errorOut = QStringLiteral("Edge detect model has no output names.");
			}
			return QImage();
		}

		std::vector<Ort::Value> outputTensors;
		try {
			std::lock_guard<std::mutex> lock(mutex_);
			outputTensors = edgeSession_->Run(Ort::RunOptions{nullptr}, inputNames.data(), &inputTensor, 1, outputNames.data(), outputNames.size());
		} catch (const std::exception &ex) {
			if (errorOut) {
				*errorOut = QStringLiteral("Edge detection inference failed: %1").arg(ex.what());
			}
			return QImage();
		}

		if (outputTensors.empty()) {
			if (errorOut) {
				*errorOut = QStringLiteral("Edge detect produced no outputs.");
			}
			return QImage();
		}

		Ort::Value &out = outputTensors[0];
		auto outInfo = out.GetTensorTypeAndShapeInfo();
		const auto elemType = outInfo.GetElementType();
		const bool isF32 = (elemType == ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT);
		const bool isF16 = (elemType == ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT16);
		if (!isF32 && !isF16) {
			if (errorOut) {
				*errorOut = QStringLiteral("Edge detect output tensor type not supported.");
			}
			return QImage();
		}

		auto f16ToF32 = [](uint16_t h) -> float {
			const uint16_t h_exp = (h & 0x7C00u);
			const uint16_t h_sig = (h & 0x03FFu);
			const uint32_t sign = (uint32_t)(h & 0x8000u) << 16;
			if (h_exp == 0x7C00u) {
				uint32_t f = sign | 0x7F800000u | (uint32_t(h_sig) << 13);
				float out;
				std::memcpy(&out, &f, sizeof(out));
				return out;
			}
			if (h_exp == 0) {
				if (h_sig == 0) {
					uint32_t f = sign;
					float out;
					std::memcpy(&out, &f, sizeof(out));
					return out;
				}
				int exp = -14;
				uint32_t sig = h_sig;
				while ((sig & 0x0400u) == 0) {
					sig <<= 1;
					exp -= 1;
				}
				sig &= 0x03FFu;
				uint32_t f = sign | uint32_t(exp + 127) << 23 | (sig << 13);
				float out;
				std::memcpy(&out, &f, sizeof(out));
				return out;
			}
			uint32_t f = sign | uint32_t(((h_exp >> 10) - 15 + 127)) << 23 | (uint32_t(h_sig) << 13);
			float out;
			std::memcpy(&out, &f, sizeof(out));
			return out;
		};

		auto readVal = [&](size_t idx) -> float {
			if (isF32) {
				const float *data = out.GetTensorData<float>();
				return data[idx];
			}
			const uint16_t *data = reinterpret_cast<const uint16_t *>(out.GetTensorData<void>());
			return f16ToF32(data[idx]);
		};

		const std::vector<int64_t> outShape = outInfo.GetShape();
		if (outShape.size() != 4 || outShape[0] != 1 || outShape[1] != 1) {
			if (errorOut) {
				*errorOut = QStringLiteral("Unexpected edge detect output shape.");
			}
			return QImage();
		}
		const int outH = static_cast<int>(outShape[2]);
		const int outW = static_cast<int>(outShape[3]);

		QImage edges(outW, outH, QImage::Format_Grayscale8);
		if (edges.isNull()) {
			if (errorOut) {
				*errorOut = QStringLiteral("Failed to allocate edge output image.");
			}
			return QImage();
		}

		for (int y = 0; y < outH; ++y) {
			uchar *row = edges.scanLine(y);
			for (int x = 0; x < outW; ++x) {
				const size_t idx = y * outW + x;
				float val = readVal(idx);
				// Clamp and convert to 0-255
				val = std::max(0.0f, std::min(1.0f, val));
				row[x] = static_cast<uchar>(val * 255.0f);
			}
		}

		return edges;
	} catch (const std::exception &e) {
		if (errorOut) *errorOut = QString("Edge detection failed: %1").arg(e.what());
		return input.copy();
	} catch (...) {
		if (errorOut) *errorOut = QStringLiteral("Edge detection failed unexpectedly.");
		return input.copy();
	}
#endif
}

QVector<DetectedObject> AiModelRunner::detectObjectsYOLO(const QImage &input, const ObjectDetectionParams &params, QString *errorOut) {
#ifndef LASERAPP_USE_ONNXRUNTIME
	Q_UNUSED(input);
	Q_UNUSED(params);
	if (errorOut) *errorOut = QStringLiteral("ONNX Runtime not enabled.");
	return QVector<DetectedObject>();
#else
	try {
		if (input.isNull()) {
			if (errorOut) *errorOut = QStringLiteral("Input image is empty.");
			return QVector<DetectedObject>();
		}

		// Try ONNX YOLO model first
		const QString modelPath = defaultYOLOModelPath();
#ifdef QT_DEBUG
		qDebug() << "YOLO model path:" << modelPath << "exists:" << QFileInfo::exists(modelPath);
#endif
		if (!ensureYOLOLoaded(modelPath, errorOut)) {
			return QVector<DetectedObject>(); // Error already set by ensureYOLOLoaded
		}
#ifdef QT_DEBUG
		qDebug() << "YOLO model loaded successfully. Input names:" << yoloInputNames_.size() << "Output names:" << yoloOutputNames_.size();
#endif

		// Prepare input image for YOLO (typically 640x640)
		const int targetSize = 640;
		QImage resized = input.scaled(targetSize, targetSize, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);

		// Convert to float16 tensor (0-1 range) - YOLOv5n expects float16 input
		const int channels = 3; // RGB
		const int totalElements = targetSize * targetSize * channels;
		std::vector<Ort::Float16_t> inputTensor(totalElements);

		const QImage resized32 = resized.format() == QImage::Format_ARGB32
		                            ? resized
		                            : resized.convertToFormat(QImage::Format_ARGB32);

		for (int i = 0; i < targetSize; ++i) {
			const auto *row = reinterpret_cast<const QRgb *>(resized32.constScanLine(i));
			for (int j = 0; j < targetSize; ++j) {
				QRgb pixel = row[j];
				int baseIdx = (i * targetSize + j) * channels;
				// Convert float to float16
				inputTensor[baseIdx] = Ort::Float16_t(qRed(pixel) / 255.0f);
				inputTensor[baseIdx + 1] = Ort::Float16_t(qGreen(pixel) / 255.0f);
				inputTensor[baseIdx + 2] = Ort::Float16_t(qBlue(pixel) / 255.0f);
			}
		}

		// Create input tensor
		std::vector<int64_t> inputShape = {1, channels, targetSize, targetSize};
		Ort::MemoryInfo memoryInfo = Ort::MemoryInfo::CreateCpu(OrtArenaAllocator, OrtMemTypeDefault);
		Ort::Value inputValue = Ort::Value::CreateTensor<Ort::Float16_t>(memoryInfo, inputTensor.data(),
			inputTensor.size(), inputShape.data(), inputShape.size());

		// Run inference
		std::vector<const char*> inputNamesCStr;
		for (const auto& name : yoloInputNames_) {
			inputNamesCStr.push_back(name.c_str());
		}
		std::vector<const char*> outputNamesCStr;
		for (const auto& name : yoloOutputNames_) {
			outputNamesCStr.push_back(name.c_str());
		}
		
		std::vector<Ort::Value> outputValues = yoloSession_->Run(Ort::RunOptions{nullptr},
			inputNamesCStr.data(), &inputValue, 1, outputNamesCStr.data(), outputNamesCStr.size());

		// Process output (YOLOv5 format: [batch, 25200, 85])
		// 85 = 4 bbox coords + 1 conf + 80 class probs, 25200 = 80x80 + 40x40 + 20x20 grids
		Ort::TensorTypeAndShapeInfo shapeInfo = outputValues[0].GetTensorTypeAndShapeInfo();
		std::vector<int64_t> outputShape = shapeInfo.GetShape();

		ONNXTensorElementDataType dataType = shapeInfo.GetElementType();

		if (outputShape.size() != 3 || outputShape[2] != 85) {
			if (errorOut) *errorOut = QStringLiteral("Unexpected YOLO output shape. Expected [batch, 25200, 85] for YOLOv5.");
			return QVector<DetectedObject>();
		}

		const int numPredictions = static_cast<int>(outputShape[1]); // 25200
		QVector<DetectedObject> detections;
		int validDetections = 0;

		// Handle different data types
		if (dataType == ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT) {
			float* outputData = outputValues[0].GetTensorMutableData<float>();
			validDetections = processYOLODetections(outputData, numPredictions, params, detections, input);
		} else if (dataType == ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT16) {
			Ort::Float16_t* outputData = outputValues[0].GetTensorMutableData<Ort::Float16_t>();
			validDetections = processYOLODetectionsFloat16(outputData, numPredictions, params, detections, input);
		} else {
			if (errorOut) *errorOut = QStringLiteral("Unsupported YOLO output data type. Expected float32 or float16.");
			return QVector<DetectedObject>();
		}

#ifdef QT_DEBUG
		qDebug() << "Found" << validDetections << "valid detections before NMS, detections vector size:" << detections.size();
#endif

		// Apply non-maximum suppression
		QVector<DetectedObject> finalDetections = applyNMS(detections, params.nmsThreshold);
#ifdef QT_DEBUG
		qDebug() << "YOLO detected" << finalDetections.size() << "objects after NMS";
#endif

		return finalDetections;

	} catch (const std::exception &e) {
		if (errorOut) *errorOut = QString("YOLO object detection failed: %1").arg(e.what());
		return QVector<DetectedObject>();
	} catch (...) {
		if (errorOut) *errorOut = QStringLiteral("YOLO object detection failed unexpectedly.");
		return QVector<DetectedObject>();
	}
#endif
}

QString AiModelRunner::yoloClassName(int classId) const {
	static const QStringList cocoClasses = {
		"person", "bicycle", "car", "motorcycle", "airplane", "bus", "train", "truck", "boat",
		"traffic light", "fire hydrant", "stop sign", "parking meter", "bench", "bird", "cat",
		"dog", "horse", "sheep", "cow", "elephant", "bear", "zebra", "giraffe", "backpack",
		"umbrella", "handbag", "tie", "suitcase", "frisbee", "skis", "snowboard", "sports ball",
		"kite", "baseball bat", "baseball glove", "skateboard", "surfboard", "tennis racket",
		"bottle", "wine glass", "cup", "fork", "knife", "spoon", "bowl", "banana", "apple",
		"sandwich", "orange", "broccoli", "carrot", "hot dog", "pizza", "donut", "cake",
		"chair", "couch", "potted plant", "bed", "dining table", "toilet", "tv", "laptop",
		"mouse", "remote", "keyboard", "cell phone", "microwave", "oven", "toaster", "sink",
		"refrigerator", "book", "clock", "vase", "scissors", "teddy bear", "hair drier", "toothbrush"
	};

	if (classId >= 0 && classId < cocoClasses.size()) {
		return cocoClasses[classId];
	}
	return QString("class_%1").arg(classId);
}

QVector<DetectedObject> AiModelRunner::applyNMS(const QVector<DetectedObject> &detections, float nmsThreshold) {
	QVector<DetectedObject> result;
	QVector<DetectedObject> sorted = detections;

	// Sort by confidence descending
	std::sort(sorted.begin(), sorted.end(), [](const DetectedObject &a, const DetectedObject &b) {
		return a.confidence > b.confidence;
	});

	while (!sorted.isEmpty()) {
		DetectedObject best = sorted.takeFirst();
		result.append(best);

		// Remove overlapping detections
		for (int i = sorted.size() - 1; i >= 0; --i) {
			float iou = calculateIoU(best.boundingBox, sorted[i].boundingBox);
			if (iou > nmsThreshold) {
				sorted.removeAt(i);
			}
		}
	}

	return result;
}

float AiModelRunner::calculateIoU(const QRectF &a, const QRectF &b) {
	float intersectionArea = std::max(0.0f, std::min(static_cast<float>(a.right()), static_cast<float>(b.right())) - std::max(static_cast<float>(a.left()), static_cast<float>(b.left()))) *
		std::max(0.0f, std::min(static_cast<float>(a.bottom()), static_cast<float>(b.bottom())) - std::max(static_cast<float>(a.top()), static_cast<float>(b.top())));

	float unionArea = static_cast<float>(a.width() * a.height() + b.width() * b.height()) - intersectionArea;

	return unionArea > 0 ? intersectionArea / unionArea : 0.0f;
}

int AiModelRunner::processYOLODetections(float* outputData, int numPredictions, const ObjectDetectionParams &params, QVector<DetectedObject> &detections, const QImage &input) {
	int validDetections = 0;

	for (int i = 0; i < numPredictions; ++i) {
		// YOLOv5 format: [cx, cy, w, h, conf, class0, class1, ..., class79]
		float cx = outputData[i * 85 + 0];
		float cy = outputData[i * 85 + 1];
		float w = outputData[i * 85 + 2];
		float h = outputData[i * 85 + 3];
		float conf = outputData[i * 85 + 4];

		if (conf < params.confidenceThreshold) continue;

		// Find best class
		float maxClassProb = 0.0f;
		int bestClass = -1;
		for (int c = 0; c < 80; ++c) { // COCO has 80 classes
			float classProb = outputData[i * 85 + 5 + c];
			if (classProb > maxClassProb) {
				maxClassProb = classProb;
				bestClass = c;
			}
		}

		float finalConf = conf * maxClassProb;
		if (finalConf < params.confidenceThreshold) continue;

		validDetections++;

		// Convert normalized coordinates back to original image space
		// YOLOv5 outputs are normalized to [0,1] relative to the 640x640 input
		float pixelX = cx * input.width();
		float pixelY = cy * input.height();
		float pixelW = w * input.width();
		float pixelH = h * input.height();

		QRectF bbox;
		bbox.setX(pixelX - pixelW / 2.0f);
		bbox.setY(pixelY - pixelH / 2.0f);
		bbox.setWidth(pixelW);
		bbox.setHeight(pixelH);

		// Clamp to image bounds
		bbox = bbox.intersected(QRectF(0, 0, input.width(), input.height()));
		if (bbox.width() <= 0 || bbox.height() <= 0) continue;

		DetectedObject obj;
		obj.classId = bestClass;
		obj.className = yoloClassName(bestClass);
		obj.boundingBox = bbox;
		obj.confidence = finalConf;
		detections.append(obj);
	}

	return validDetections;
}

#ifdef LASERAPP_USE_ONNXRUNTIME
int AiModelRunner::processYOLODetectionsFloat16(Ort::Float16_t* outputData, int numPredictions, const ObjectDetectionParams &params, QVector<DetectedObject> &detections, const QImage &input) {
	int validDetections = 0;

	for (int i = 0; i < numPredictions; ++i) {
		// YOLOv5 format: [cx, cy, w, h, conf, class0, class1, ..., class79]
		float cx = static_cast<float>(outputData[i * 85 + 0]);
		float cy = static_cast<float>(outputData[i * 85 + 1]);
		float w = static_cast<float>(outputData[i * 85 + 2]);
		float h = static_cast<float>(outputData[i * 85 + 3]);
		float conf = static_cast<float>(outputData[i * 85 + 4]);

		if (conf < params.confidenceThreshold) continue;

		// Find best class
		float maxClassProb = 0.0f;
		int bestClass = -1;
		for (int c = 0; c < 80; ++c) { // COCO has 80 classes
			float classProb = static_cast<float>(outputData[i * 85 + 5 + c]);
			if (classProb > maxClassProb) {
				maxClassProb = classProb;
				bestClass = c;
			}
		}

		float finalConf = conf * maxClassProb;
		if (finalConf < params.confidenceThreshold) continue;

		validDetections++;

		// Convert normalized coordinates back to original image space
		// YOLOv5 outputs are normalized to [0,1] relative to the 640x640 input
		float pixelX = cx * input.width();
		float pixelY = cy * input.height();
		float pixelW = w * input.width();
		float pixelH = h * input.height();

		QRectF bbox;
		bbox.setX(pixelX - pixelW / 2.0f);
		bbox.setY(pixelY - pixelH / 2.0f);
		bbox.setWidth(pixelW);
		bbox.setHeight(pixelH);

		// Clamp to image bounds
		bbox = bbox.intersected(QRectF(0, 0, input.width(), input.height()));
		if (bbox.width() <= 0 || bbox.height() <= 0) continue;

		DetectedObject obj;
		obj.classId = bestClass;
		obj.className = yoloClassName(bestClass);
		obj.boundingBox = bbox;
		obj.confidence = finalConf;
		detections.append(obj);
	}

	return validDetections;
}
#endif

} // namespace laserapp::ai
