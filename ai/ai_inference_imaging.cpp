// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "ai_model_runner.h"

namespace laserapp::ai {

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
		int outH = 0, outW = 0;
		if (outShape.size() == 4 && outShape[0] == 1 && outShape[1] == 1) {
			// [1, 1, H, W] — some MiDaS exports
			outH = static_cast<int>(outShape[2]);
			outW = static_cast<int>(outShape[3]);
		} else if (outShape.size() == 3 && outShape[0] == 1) {
			// [1, H, W] — standard MiDaS v2.1 small
			outH = static_cast<int>(outShape[1]);
			outW = static_cast<int>(outShape[2]);
		} else {
			if (errorOut) {
				*errorOut = QStringLiteral("Unexpected depth output shape (rank %1).").arg(outShape.size());
			}
			return QImage();
		}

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

		const int w = depth.width();
		const int h = depth.height();

		// Apply user params (same as depthFallback)
		if (params.invert) {
			for (int y = 0; y < h; ++y) {
				uchar *drow = depth.scanLine(y);
				for (int x = 0; x < w; ++x) drow[x] = 255 - drow[x];
			}
		}
		if (params.contrast != 1.0f && params.contrast > 0.01f) {
			for (int y = 0; y < h; ++y) {
				uchar *drow = depth.scanLine(y);
				for (int x = 0; x < w; ++x) {
					int adj = static_cast<int>((drow[x] - 128) * params.contrast) + 128;
					drow[x] = static_cast<uchar>(std::clamp(adj, 0, 255));
				}
			}
		}
		if (params.colorize) {
			QImage color(w, h, QImage::Format_RGB32);
			for (int y = 0; y < h; ++y) {
				const uchar *drow = depth.constScanLine(y);
				QRgb *rrow = reinterpret_cast<QRgb*>(color.scanLine(y));
				for (int x = 0; x < w; ++x) {
					double t = drow[x] / 255.0;
					int r = static_cast<int>(255 * std::max(0.0, (t - 0.33) * 1.5));
					int g = static_cast<int>(255 * (1.0 - std::abs(t - 0.5) * 2.0));
					int b = static_cast<int>(255 * (1.0 - t));
					rrow[x] = qRgb(std::clamp(r, 0, 255), std::clamp(g, 0, 255), std::clamp(b, 0, 255));
				}
			}
			return color;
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


} // namespace laserapp::ai
