// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "ai_model_runner.h"
#include "potrace_vectorizer.h"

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
	
	// Multi-pass face enhancement pipeline:
	// 1. Bilateral filter for skin smoothing (noise reduction while preserving edges)
	// 2. Unsharp mask for detail sharpening (eyes, hair, features)
	// 3. Contrast normalization (local histogram stretching)
	QImage result = input.convertToFormat(QImage::Format_ARGB32);
	const int w = result.width();
	const int h = result.height();
	
	for (const QRectF &face : faces) {
		const int fx = std::max(0, int(face.left()));
		const int fy = std::max(0, int(face.top()));
		const int fw = std::min(w - fx, int(face.width()));
		const int fh = std::min(h - fy, int(face.height()));
		if (fw < 4 || fh < 4) continue;

		// Extract face region for processing
		QImage faceRegion = result.copy(fx, fy, fw, fh);

		// Pass 1: bilateral smoothing (skin smoothing)
		const double smoothStrength = params.enhanceStrength * 0.6;
		const int bRadius = 2;
		const double sigmaColor = 20.0;
		const double sigmaSpace = 2.0;
		QImage smoothed(fw, fh, QImage::Format_ARGB32);
		for (int y = 0; y < fh; ++y) {
			QRgb *outRow = reinterpret_cast<QRgb *>(smoothed.scanLine(y));
			for (int x = 0; x < fw; ++x) {
				const QRgb center = reinterpret_cast<const QRgb *>(faceRegion.constScanLine(y))[x];
				const int cR = qRed(center), cG = qGreen(center), cB = qBlue(center);
				double sumR = 0, sumG = 0, sumB = 0, sumW = 0;
				for (int dy = -bRadius; dy <= bRadius; ++dy) {
					const int ny = std::clamp(y + dy, 0, fh - 1);
					const auto *nRow = reinterpret_cast<const QRgb *>(faceRegion.constScanLine(ny));
					for (int dx = -bRadius; dx <= bRadius; ++dx) {
						const int nx = std::clamp(x + dx, 0, fw - 1);
						const QRgb px = nRow[nx];
						const int pR = qRed(px), pG = qGreen(px), pB = qBlue(px);
						const double sd = std::sqrt(double(dx*dx + dy*dy));
						const double sw = std::exp(-sd*sd / (2.0 * sigmaSpace * sigmaSpace));
						const double cd = std::sqrt(double((pR-cR)*(pR-cR) + (pG-cG)*(pG-cG) + (pB-cB)*(pB-cB)));
						const double cw = std::exp(-cd*cd / (2.0 * sigmaColor * sigmaColor));
						const double wt = sw * cw;
						sumR += pR * wt; sumG += pG * wt; sumB += pB * wt; sumW += wt;
					}
				}
				if (sumW > 0) {
					const int sr = int(cR + (sumR/sumW - cR) * smoothStrength);
					const int sg = int(cG + (sumG/sumW - cG) * smoothStrength);
					const int sb = int(cB + (sumB/sumW - cB) * smoothStrength);
					outRow[x] = qRgba(std::clamp(sr, 0, 255), std::clamp(sg, 0, 255), std::clamp(sb, 0, 255), qAlpha(center));
				} else {
					outRow[x] = center;
				}
			}
		}

		// Pass 2: unsharp mask for detail sharpening
		const double sharpStrength = params.enhanceStrength * 0.5;
		for (int y = 1; y < fh - 1; ++y) {
			QRgb *row = reinterpret_cast<QRgb *>(smoothed.scanLine(y));
			const auto *rowPrev = reinterpret_cast<const QRgb *>(smoothed.constScanLine(y - 1));
			const auto *rowNext = reinterpret_cast<const QRgb *>(smoothed.constScanLine(y + 1));
			for (int x = 1; x < fw - 1; ++x) {
				const int lapR = 5*qRed(row[x]) - qRed(row[x-1]) - qRed(row[x+1]) - qRed(rowPrev[x]) - qRed(rowNext[x]);
				const int lapG = 5*qGreen(row[x]) - qGreen(row[x-1]) - qGreen(row[x+1]) - qGreen(rowPrev[x]) - qGreen(rowNext[x]);
				const int lapB = 5*qBlue(row[x]) - qBlue(row[x-1]) - qBlue(row[x+1]) - qBlue(rowPrev[x]) - qBlue(rowNext[x]);
				const int r = std::clamp(qRed(row[x]) + int(lapR * sharpStrength), 0, 255);
				const int g = std::clamp(qGreen(row[x]) + int(lapG * sharpStrength), 0, 255);
				const int b = std::clamp(qBlue(row[x]) + int(lapB * sharpStrength), 0, 255);
				row[x] = qRgba(r, g, b, qAlpha(row[x]));
			}
		}

		// Pass 3: local contrast normalization
		if (params.restoreDetails) {
			int minL = 255, maxL = 0;
			for (int y = 0; y < fh; ++y) {
				const auto *row = reinterpret_cast<const QRgb *>(smoothed.constScanLine(y));
				for (int x = 0; x < fw; ++x) {
					const int l = qGray(row[x]);
					minL = std::min(minL, l); maxL = std::max(maxL, l);
				}
			}
			if (maxL - minL > 20) {
				const double scale = 220.0 / (maxL - minL);
				const int offset = 18 - int(minL * scale);
				for (int y = 0; y < fh; ++y) {
					QRgb *row = reinterpret_cast<QRgb *>(smoothed.scanLine(y));
					for (int x = 0; x < fw; ++x) {
						const QRgb px = row[x];
						int r = std::clamp(int(qRed(px) * scale) + offset, 0, 255);
						int g = std::clamp(int(qGreen(px) * scale) + offset, 0, 255);
						int b = std::clamp(int(qBlue(px) * scale) + offset, 0, 255);
						row[x] = qRgba(r, g, b, qAlpha(px));
					}
				}
			}
		}

		// Write enhanced face back to result
		for (int y = 0; y < fh; ++y) {
			const auto *srcRow = reinterpret_cast<const QRgb *>(smoothed.constScanLine(y));
			QRgb *dstRow = reinterpret_cast<QRgb *>(result.scanLine(fy + y));
			for (int x = 0; x < fw; ++x) {
				dstRow[fx + x] = srcRow[x];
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
	
	// Edge-based + morphological text region detection
	// Pipeline: grayscale → Sobel edges → binary threshold → morphological close → connected components → aspect ratio filtering
	const int w = input.width();
	const int h = input.height();
	QImage gray = input.convertToFormat(QImage::Format_Grayscale8);
	
	// Step 1: compute Sobel edge magnitude
	std::vector<int> edgeMag(w * h, 0);
	for (int y = 1; y < h - 1; ++y) {
		const uchar *rowPrev = gray.constScanLine(y - 1);
		const uchar *rowCurr = gray.constScanLine(y);
		const uchar *rowNext = gray.constScanLine(y + 1);
		for (int x = 1; x < w - 1; ++x) {
			const int gx = -rowPrev[x-1] + rowPrev[x+1]
			             - 2*rowCurr[x-1] + 2*rowCurr[x+1]
			             - rowNext[x-1] + rowNext[x+1];
			const int gy = -rowPrev[x-1] - 2*rowPrev[x] - rowPrev[x+1]
			             + rowNext[x-1] + 2*rowNext[x] + rowNext[x+1];
			edgeMag[y * w + x] = std::abs(gx) + std::abs(gy);
		}
	}
	
	// Step 2: binary threshold on edge magnitude
	// Compute adaptive threshold using mean edge intensity
	long long edgeSum = 0;
	int edgeCount = 0;
	for (int i = 0; i < w * h; ++i) {
		if (edgeMag[i] > 0) { edgeSum += edgeMag[i]; ++edgeCount; }
	}
	const int edgeThresh = edgeCount > 0 ? int(edgeSum / edgeCount * 0.8) : 100;
	
	std::vector<uint8_t> binary(w * h, 0);
	for (int i = 0; i < w * h; ++i) {
		binary[i] = (edgeMag[i] > edgeThresh) ? 1 : 0;
	}
	
	// Step 3: morphological close (dilate then erode) to connect text strokes
	const int closeRadius = std::max(2, std::min(w, h) / 200);
	std::vector<uint8_t> dilated(w * h, 0);
	for (int y = closeRadius; y < h - closeRadius; ++y) {
		for (int x = closeRadius; x < w - closeRadius; ++x) {
			bool found = false;
			for (int dy = -closeRadius; dy <= closeRadius && !found; ++dy) {
				for (int dx = -closeRadius; dx <= closeRadius && !found; ++dx) {
					if (binary[(y+dy)*w + (x+dx)]) found = true;
				}
			}
			dilated[y*w + x] = found ? 1 : 0;
		}
	}
	std::vector<uint8_t> closed(w * h, 0);
	for (int y = closeRadius; y < h - closeRadius; ++y) {
		for (int x = closeRadius; x < w - closeRadius; ++x) {
			bool allSet = true;
			for (int dy = -closeRadius; dy <= closeRadius && allSet; ++dy) {
				for (int dx = -closeRadius; dx <= closeRadius && allSet; ++dx) {
					if (!dilated[(y+dy)*w + (x+dx)]) allSet = false;
				}
			}
			closed[y*w + x] = allSet ? 1 : 0;
		}
	}
	
	// Step 4: connected component labeling (flood fill)
	std::vector<int> labels(w * h, 0);
	int nextLabel = 1;
	struct CCInfo { int minX, maxX, minY, maxY, count; };
	std::vector<CCInfo> ccInfos;
	
	for (int y = 0; y < h; ++y) {
		for (int x = 0; x < w; ++x) {
			if (closed[y*w + x] && labels[y*w + x] == 0) {
				CCInfo cc{x, x, y, y, 0};
				std::vector<std::pair<int,int>> stack;
				stack.push_back({x, y});
				labels[y*w + x] = nextLabel;
				while (!stack.empty()) {
					auto [cx, cy] = stack.back(); stack.pop_back();
					cc.minX = std::min(cc.minX, cx);
					cc.maxX = std::max(cc.maxX, cx);
					cc.minY = std::min(cc.minY, cy);
					cc.maxY = std::max(cc.maxY, cy);
					cc.count++;
					const int dx4[] = {-1, 1, 0, 0};
					const int dy4[] = {0, 0, -1, 1};
					for (int d = 0; d < 4; ++d) {
						const int nx = cx + dx4[d], ny = cy + dy4[d];
						if (nx >= 0 && nx < w && ny >= 0 && ny < h
						    && closed[ny*w + nx] && labels[ny*w + nx] == 0) {
							labels[ny*w + nx] = nextLabel;
							stack.push_back({nx, ny});
						}
					}
				}
				ccInfos.push_back(cc);
				++nextLabel;
			}
		}
	}
	
	// Step 5: filter connected components by text-like heuristics
	const int minArea = std::max(16, w * h / 10000);
	const int maxArea = w * h / 4;
	
	for (const auto &cc : ccInfos) {
		const int ccW = cc.maxX - cc.minX + 1;
		const int ccH = cc.maxY - cc.minY + 1;
		const int area = ccW * ccH;
		if (area < minArea || area > maxArea) continue;
		if (cc.count < minArea) continue;
		
		const double aspect = double(ccW) / std::max(1, ccH);
		const double fill = double(cc.count) / area;
		
		// Text regions are typically wider than tall (aspect > 1.5) or small and dense
		const bool isTextLike = (aspect > 1.2 && aspect < 30.0 && fill > 0.15)
		                     || (ccH < h / 10 && fill > 0.3);
		if (!isTextLike) continue;
		
		// Compute confidence from fill ratio and edge density in the region
		double regionEdgeSum = 0;
		int regionPixels = 0;
		for (int ry = cc.minY; ry <= cc.maxY; ++ry) {
			for (int rx = cc.minX; rx <= cc.maxX; ++rx) {
				regionEdgeSum += edgeMag[ry * w + rx];
				++regionPixels;
			}
		}
		const double avgEdge = regionPixels > 0 ? regionEdgeSum / regionPixels : 0;
		const double conf = std::min(1.0, fill * 0.6 + std::min(avgEdge / 400.0, 0.4));
		
		if (conf >= params.confidenceThreshold) {
			OcrResult result;
			result.boundingBox = QRectF(cc.minX, cc.minY, ccW, ccH);
			result.confidence = conf;
			result.text = params.detectBoxesOnly ? QString() : QStringLiteral("[text region]");
			result.angle = 0;
			results.append(result);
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
		
		// SLIC-inspired spatial-color K-means segmentation
		// Uses 5D feature space (L, a, b, x, y) for better spatial coherence than pure color K-means
		const int k = std::max(2, std::min(params.maxObjects, 8));
		const QImage input32 = input.format() == QImage::Format_ARGB32
		                            ? input
		                            : input.convertToFormat(QImage::Format_ARGB32);
		
		// Spatial weight: controls compactness of superpixels vs color fidelity
		// Higher = more compact spatial regions; lower = more color-driven boundaries
		const double spatialWeight = 0.4;
		const double spatialScale = spatialWeight * 255.0 / std::sqrt(double(w*w + h*h));
		
		// Initialize centroids on a grid (SLIC-style, better than random)
		struct Centroid { double r, g, b, x, y; };
		std::vector<Centroid> centroids(k);
		{
			const int gridCols = std::max(1, int(std::sqrt(double(k) * w / h)));
			const int gridRows = std::max(1, (k + gridCols - 1) / gridCols);
			int idx = 0;
			for (int gy = 0; gy < gridRows && idx < k; ++gy) {
				for (int gx = 0; gx < gridCols && idx < k; ++gx) {
					const int cx = (gx * 2 + 1) * w / (2 * gridCols);
					const int cy = (gy * 2 + 1) * h / (2 * gridRows);
					const QRgb px = reinterpret_cast<const QRgb *>(input32.constScanLine(cy))[cx];
					centroids[idx] = {double(qRed(px)), double(qGreen(px)), double(qBlue(px)),
					                  double(cx), double(cy)};
					++idx;
				}
			}
			// Fill remaining centroids if grid didn't cover all k
			std::mt19937 rng(42);
			std::uniform_int_distribution<int> distX(0, w - 1), distY(0, h - 1);
			while (idx < k) {
				const int rx = distX(rng), ry = distY(rng);
				const QRgb px = reinterpret_cast<const QRgb *>(input32.constScanLine(ry))[rx];
				centroids[idx] = {double(qRed(px)), double(qGreen(px)), double(qBlue(px)),
				                  double(rx), double(ry)};
				++idx;
			}
		}
		
		// Assign pixels to clusters using spatial-color distance
		std::vector<int> labelMap(w * h, 0);
		for (int iter = 0; iter < 15; ++iter) {
			// Assign
			for (int y = 0; y < h; ++y) {
				const auto *inRow = reinterpret_cast<const QRgb *>(input32.constScanLine(y));
				for (int x = 0; x < w; ++x) {
					const QRgb px = inRow[x];
					const double pr = qRed(px), pg = qGreen(px), pb = qBlue(px);
					int bestC = 0;
					double bestDist = std::numeric_limits<double>::max();
					for (int c = 0; c < k; ++c) {
						const double dr = pr - centroids[c].r;
						const double dg = pg - centroids[c].g;
						const double db = pb - centroids[c].b;
						const double dx = (x - centroids[c].x) * spatialScale;
						const double dy = (y - centroids[c].y) * spatialScale;
						const double dist = dr*dr + dg*dg + db*db + dx*dx + dy*dy;
						if (dist < bestDist) { bestDist = dist; bestC = c; }
					}
					labelMap[y * w + x] = bestC;
				}
			}
			
			// Update centroids
			std::vector<double> sumR(k, 0), sumG(k, 0), sumB(k, 0), sumX(k, 0), sumY(k, 0);
			std::vector<int> counts(k, 0);
			for (int y = 0; y < h; ++y) {
				const auto *inRow = reinterpret_cast<const QRgb *>(input32.constScanLine(y));
				for (int x = 0; x < w; ++x) {
					const int c = labelMap[y * w + x];
					const QRgb px = inRow[x];
					sumR[c] += qRed(px); sumG[c] += qGreen(px); sumB[c] += qBlue(px);
					sumX[c] += x; sumY[c] += y;
					counts[c]++;
				}
			}
			bool converged = true;
			for (int c = 0; c < k; ++c) {
				if (counts[c] > 0) {
					const double nr = sumR[c] / counts[c], ng = sumG[c] / counts[c], nb = sumB[c] / counts[c];
					const double nx = sumX[c] / counts[c], ny = sumY[c] / counts[c];
					const double shift = std::abs(nr - centroids[c].r) + std::abs(ng - centroids[c].g)
					                   + std::abs(nb - centroids[c].b);
					if (shift > 1.0) converged = false;
					centroids[c] = {nr, ng, nb, nx, ny};
				}
			}
			if (converged) break;
		}
		
		// Build objects from cluster labels
		for (int c = 0; c < k; ++c) {
			int minX = w, maxX = 0, minY = h, maxY = 0;
			int count = 0;
			for (int y = 0; y < h; ++y) {
				for (int x = 0; x < w; ++x) {
					if (labelMap[y * w + x] == c) {
						minX = std::min(minX, x); maxX = std::max(maxX, x);
						minY = std::min(minY, y); maxY = std::max(maxY, y);
						count++;
					}
				}
			}
			
			if (count < 10) continue;
			
			SegmentedObject obj;
			obj.label = QStringLiteral("Region %1").arg(c + 1);
			obj.boundingBox = QRectF(minX, minY, maxX - minX + 1, maxY - minY + 1);
			obj.confidence = double(count) / (w * h);
			
			if (params.outputMasks) {
				obj.mask = QImage(w, h, QImage::Format_Grayscale8);
				obj.mask.fill(0);
				for (int y = 0; y < h; ++y) {
					uchar *row = obj.mask.scanLine(y);
					for (int x = 0; x < w; ++x) {
						if (labelMap[y * w + x] == c) row[x] = 255;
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
	
	// Multi-feature material classification
	// Features: color statistics, texture variance, edge density, saturation, LBP-like uniformity
	const int w = input.width();
	const int h = input.height();
	const QImage mat32 = input.format() == QImage::Format_ARGB32
	                         ? input
	                         : input.convertToFormat(QImage::Format_ARGB32);
	
	// Sample every 4th pixel for speed
	double avgR = 0, avgG = 0, avgB = 0, avgH = 0, avgS = 0, avgL = 0;
	double varGray = 0;
	int count = 0;
	
	for (int y = 0; y < h; y += 4) {
		const auto *row = reinterpret_cast<const QRgb *>(mat32.constScanLine(y));
		for (int x = 0; x < w; x += 4) {
			const QRgb px = row[x];
			avgR += qRed(px); avgG += qGreen(px); avgB += qBlue(px);
			const QColor c(px);
			avgH += c.hsvHueF(); avgS += c.hsvSaturationF(); avgL += c.lightnessF();
			count++;
		}
	}
	if (count == 0) return results;
	avgR /= count; avgG /= count; avgB /= count;
	avgH /= count; avgS /= count; avgL /= count;
	const double avgGray = (avgR + avgG + avgB) / 3.0;
	
	// Texture variance (grayscale)
	for (int y = 0; y < h; y += 4) {
		const auto *row = reinterpret_cast<const QRgb *>(mat32.constScanLine(y));
		for (int x = 0; x < w; x += 4) {
			const double g = qGray(row[x]);
			varGray += (g - avgGray) * (g - avgGray);
		}
	}
	varGray /= count;
	
	// Edge density (Sobel on grayscale subsample)
	QImage gray = input.convertToFormat(QImage::Format_Grayscale8);
	double edgeSum = 0;
	int edgePixels = 0;
	for (int y = 2; y < h - 2; y += 4) {
		const uchar *rp = gray.constScanLine(y - 1);
		const uchar *rc = gray.constScanLine(y);
		const uchar *rn = gray.constScanLine(y + 1);
		for (int x = 2; x < w - 2; x += 4) {
			const int gx = -rp[x-1] + rp[x+1] - 2*rc[x-1] + 2*rc[x+1] - rn[x-1] + rn[x+1];
			const int gy = -rp[x-1] - 2*rp[x] - rp[x+1] + rn[x-1] + 2*rn[x] + rn[x+1];
			edgeSum += std::sqrt(double(gx*gx + gy*gy));
			++edgePixels;
		}
	}
	const double edgeDensity = edgePixels > 0 ? edgeSum / edgePixels : 0;
	
	// LBP-like local uniformity (simplified: count of uniform vs non-uniform 3x3 patches)
	int uniformPatches = 0, totalPatches = 0;
	for (int y = 1; y < h - 1; y += 8) {
		for (int x = 1; x < w - 1; x += 8) {
			const uchar center = gray.constScanLine(y)[x];
			int transitions = 0;
			const int dx8[] = {-1, 0, 1, 1, 1, 0, -1, -1};
			const int dy8[] = {-1, -1, -1, 0, 1, 1, 1, 0};
			bool prev = (gray.constScanLine(y + dy8[7])[x + dx8[7]] >= center);
			for (int d = 0; d < 8; ++d) {
				bool curr = (gray.constScanLine(y + dy8[d])[x + dx8[d]] >= center);
				if (curr != prev) ++transitions;
				prev = curr;
			}
			if (transitions <= 2) ++uniformPatches;
			++totalPatches;
		}
	}
	const double uniformity = totalPatches > 0 ? double(uniformPatches) / totalPatches : 0.5;
	
	// Feature vector: {avgR, avgG, avgB, avgS, avgL, varGray, edgeDensity, uniformity}
	// Score each material against expected feature ranges
	struct MaterialProfile {
		QString name;
		double avgR, avgG, avgB;       // expected color center
		double satRange[2];            // saturation range
		double lightRange[2];          // lightness range
		double varRange[2];            // texture variance range
		double edgeRange[2];           // edge density range
		double uniformRange[2];        // LBP uniformity range
		int power, speed, passes;
	};
	
	const std::vector<MaterialProfile> profiles = {
		{"Plywood (3mm)",       185, 145, 95,  {0.10, 0.50}, {0.30, 0.70}, {200, 3000},  {20, 80},  {0.40, 0.85}, 80, 800, 1},
		{"MDF (3mm)",           145, 110, 85,  {0.05, 0.30}, {0.25, 0.55}, {100, 1200},  {10, 50},  {0.50, 0.90}, 85, 600, 1},
		{"Birch Plywood (3mm)", 210, 190, 155, {0.05, 0.25}, {0.50, 0.80}, {150, 2000},  {15, 60},  {0.45, 0.85}, 75, 900, 1},
		{"Acrylic (3mm)",       180, 180, 190, {0.00, 0.15}, {0.50, 0.90}, {50, 600},    {5, 40},   {0.60, 0.95}, 70, 300, 1},
		{"Acrylic (colored)",   128, 128, 128, {0.20, 0.90}, {0.20, 0.80}, {30, 500},    {5, 35},   {0.65, 0.95}, 70, 300, 1},
		{"Leather",             120, 75, 45,   {0.15, 0.60}, {0.15, 0.50}, {300, 3000},  {25, 90},  {0.30, 0.75}, 40, 1500, 1},
		{"Paper/Cardstock",     230, 220, 210, {0.00, 0.15}, {0.70, 0.95}, {50, 800},    {5, 30},   {0.55, 0.90}, 20, 2000, 1},
		{"Cardboard",           175, 150, 120, {0.05, 0.25}, {0.35, 0.65}, {200, 1500},  {15, 60},  {0.45, 0.80}, 30, 1500, 1},
		{"Cork",                170, 125, 80,  {0.15, 0.45}, {0.30, 0.60}, {500, 4000},  {30, 100}, {0.30, 0.70}, 35, 1200, 1},
		{"Fabric (light)",      200, 190, 180, {0.00, 0.20}, {0.55, 0.85}, {800, 5000},  {30, 100}, {0.25, 0.65}, 25, 1800, 1},
		{"Fabric (dark)",       60, 50, 50,    {0.00, 0.25}, {0.05, 0.30}, {500, 4000},  {20, 80},  {0.25, 0.65}, 30, 1600, 1},
		{"Glass (engraving)",   220, 225, 230, {0.00, 0.08}, {0.75, 0.95}, {0, 300},     {2, 20},   {0.70, 0.98}, 90, 400, 2},
		{"Slate/Stone",         90, 90, 95,    {0.00, 0.10}, {0.15, 0.45}, {200, 2500},  {30, 100}, {0.35, 0.75}, 95, 300, 2},
		{"Anodized Aluminum",   80, 80, 85,    {0.00, 0.15}, {0.10, 0.40}, {50, 800},    {10, 50},  {0.55, 0.90}, 60, 500, 1},
		{"Bamboo",              200, 170, 120, {0.10, 0.40}, {0.40, 0.70}, {300, 2500},  {20, 70},  {0.40, 0.80}, 70, 1000, 1},
		{"Rubber",              50, 45, 45,    {0.00, 0.10}, {0.05, 0.25}, {100, 1500},  {10, 50},  {0.50, 0.85}, 50, 600, 1},
	};
	
	for (const auto &mp : profiles) {
		// Color distance (weighted by saturation — high-sat materials rely more on hue, low-sat on lightness)
		const double dr = (avgR - mp.avgR) / 80.0;
		const double dg = (avgG - mp.avgG) / 80.0;
		const double db = (avgB - mp.avgB) / 80.0;
		const double colorDist = std::sqrt(dr*dr + dg*dg + db*db);
		const double colorScore = std::max(0.0, 1.0 - colorDist * 0.35);
		
		// Feature range scores (0..1 based on how well the feature matches the expected range)
		auto rangeScore = [](double val, const double range[2]) -> double {
			if (val >= range[0] && val <= range[1]) return 1.0;
			const double mid = (range[0] + range[1]) / 2.0;
			const double span = (range[1] - range[0]) / 2.0;
			if (span < 1e-9) return 0.0;
			return std::max(0.0, 1.0 - std::abs(val - mid) / (span * 3.0));
		};
		
		const double satScore = rangeScore(avgS, mp.satRange);
		const double lightScore = rangeScore(avgL, mp.lightRange);
		const double varScore = rangeScore(varGray, mp.varRange);
		const double edgeScore = rangeScore(edgeDensity, mp.edgeRange);
		const double lbpScore = rangeScore(uniformity, mp.uniformRange);
		
		// Weighted combination
		const double totalScore = colorScore * 0.30 + satScore * 0.12 + lightScore * 0.12
		                        + varScore * 0.18 + edgeScore * 0.15 + lbpScore * 0.13;
		
		if (totalScore > 0.35) {
			MaterialResult result;
			result.material = mp.name;
			result.confidence = std::min(1.0, totalScore);
			result.suggestedPowerPercent = mp.power;
			result.suggestedSpeedMmPerMin = mp.speed;
			result.suggestedPasses = mp.passes;
			results.append(result);
		}
	}
	
	std::sort(results.begin(), results.end(), [](const MaterialResult &a, const MaterialResult &b) {
		return a.confidence > b.confidence;
	});
	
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
	// ONNX not available - use CPU-based edge detection + vectorization
	Q_UNUSED(errorOut);
	return vectorizeFallback(input, params);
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
				
				// Contour extraction + curve fitting via marching squares vectorizer
				PotraceOptions popts;
				popts.simplifyLevel = params.simplifyLevel;
				popts.detectCorners = params.detectCorners;
				popts.smoothness = params.smoothness;
				popts.closedPaths = params.outputClosedPaths;
				popts.invert = params.invert;
				popts.cornerAngle = params.cornerAngle;
				popts.minArea = params.minArea;
				path = PotraceVectorizer::vectorizeMask(mask, outW, outH,
				                                        input.width(), input.height(), popts);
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

VectorizeResult AiModelRunner::vectorizeImageFull(const QImage &input, const VectorizeParams &params, QString *errorOut) {
#ifndef LASERAPP_USE_ONNXRUNTIME
	Q_UNUSED(errorOut);
	return vectorizeFallbackFull(input, params);
#else
	// Delegate to vectorizeImage for the combined path, then wrap in a VectorizeResult
	// For the ONNX path we don't have per-contour info from the mask pipeline,
	// so we run the full vectorizer on the fallback path when ONNX segmentation fails.
	QPainterPath path = vectorizeImage(input, params, errorOut);
	if (path.isEmpty()) {
		// Try fallback which gives us a full result
		return vectorizeFallbackFull(input, params);
	}
	// ONNX path succeeded — wrap the combined path (no per-contour breakdown from mask path)
	VectorizeResult result;
	result.combinedPath = path;
	result.contourCount = path.toSubpathPolygons().size();
	result.totalNodes = path.elementCount();
	result.rawPointCount = path.elementCount();
	result.usedFallback = false;
	return result;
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
