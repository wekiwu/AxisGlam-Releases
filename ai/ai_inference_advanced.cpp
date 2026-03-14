// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "ai_model_runner.h"

namespace laserapp::ai {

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
	#ifdef QT_DEBUG
	qDebug() << "Vectorize: ONNX Runtime not enabled";
	#endif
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
			qWarning() << "Vectorize: Falling back to CPU implementation";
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
