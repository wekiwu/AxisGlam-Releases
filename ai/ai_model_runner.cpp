// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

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

} // namespace laserapp::ai
