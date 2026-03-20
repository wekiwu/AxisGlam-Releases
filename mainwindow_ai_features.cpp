// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "mainwindow.h"
#include "ai/ai_model_runner.h"
#include "ai/potrace_vectorizer.h"
#include "ai/ai_laser_features.h"
#include "ai/ai_nesting.h"
#include "cloud_ai_client.h"
#include "ai_tools_compartment.h"

// Qt includes
#include <QFile>
#include <QIODevice>
#include <QTextStream>
#include <QImage>
#include <QPointer>
#include <QPainter>
#include <QPen>
#include <QFont>
#include <QFuture>
#include <QFutureWatcher>
#include <QProgressDialog>
#include <QtConcurrent>
#include <QStandardPaths>
#include <QTime>
#include <QDateTime>
#include <QFileInfo>
#include <QLabel>
#include <QApplication>
#include <QSettings>
#include <QTransform>
#include <QRectF>
#include <QPointF>
#include <QVector>
#include <QDebug>
#include <QColor>
#include <QSize>
#include <QPainterPath>
#include <atomic>
#include <memory>

// AI Features Panel Operations
// Extracted from main.cpp lines 40232-41865

void MainWindow::updateAiToolsPanelForSelection() {

	if (!aiToolsPanel_) return;



	// If selection changed while preview is active, cancel the preview.
	// But skip this during an AI-triggered doc refresh — the selection is
	// temporarily cleared while showStructured() rebuilds items and will be
	// restored afterward. Cancelling here would revert the just-applied result.
	if (aiPreviewActive_ && !aiProcessingInProgress_) {

		int newIdx = lastSelectionIndices_.isEmpty() ? -1 : lastSelectionIndices_.first();

		if (newIdx != aiPreviewShapeIndex_) {

			aiCancelPreview();

		}

	}



	// Update panel state based on current selection

	bool hasImageSelected = false;

	if (lastSelectionIndices_.size() == 1 && structuredDoc_.has_value()) {

		int idx = lastSelectionIndices_.first();

		if (idx >= 0 && idx < structuredDoc_->shapes.size()) {

			const auto &shape = structuredDoc_->shapes[idx];

			hasImageSelected = (shape.type == laserapp::SvgShapeType::Image);

		}

	}

	aiToolsPanel_->setImageSelected(hasImageSelected);

	if (aiToolsCompartment_)
		aiToolsCompartment_->setImageSelected(hasImageSelected);

}

void MainWindow::aiRemoveBackgroundWithPanelSettings() {

	if (!aiToolsPanel_ || lastSelectionIndices_.isEmpty()) return;

	if (lastSelectionIndices_.size() != 1) {

		statusBar()->showMessage(QStringLiteral("Select exactly one image for background removal"), 3000);

		return;

	}



	auto settings = aiToolsPanel_->backgroundRemovalSettings();

	laserapp::ai::BackgroundRemovalParams params;

	params.threshold = settings.threshold;

	params.edgeSoftness = settings.edgeSoftness;

	params.invertMask = settings.invertMask;

	params.preserveEdges = settings.preserveEdges;

	params.refinementPasses = settings.refinementPasses;



	// Call the background removal with params

	aiRemoveBackgroundFromSelectedImage(params);

}



void MainWindow::aiUpscaleWithPanelSettings() {

	if (!aiToolsPanel_ || lastSelectionIndices_.isEmpty()) return;

	if (lastSelectionIndices_.size() != 1) {

		statusBar()->showMessage(QStringLiteral("Select exactly one image for upscaling"), 3000);

		return;

	}



	auto settings = aiToolsPanel_->upscaleSettings();

	laserapp::ai::UpscaleParams params;

	params.scaleFactor = settings.scaleFactor;

	params.enhanceDetails = settings.enhanceDetails;

	params.denoiseFirst = settings.denoiseFirst;



	// Call the upscale function

	const int idx = selectedImageShapeIndex();
	if (idx < 0 || !structuredDoc_.has_value()) {
		statusBar()->showMessage("Select exactly one image to process.", 5000);
		return;
	}
	if (idx >= structuredDoc_->shapes.size()) {
		return;
	}
	const auto &shape = structuredDoc_->shapes[idx];
	if (shape.type != laserapp::SvgShapeType::Image) {
		statusBar()->showMessage("Selected shape is not an image.", 5000);
		return;
	}

	const QString originalHref = shape.href;
	QImage src = loadImageFromHref(shape.href);
	if (src.isNull()) {
		statusBar()->showMessage("AI upscale: failed to load image.", 5000);
		return;
	}

	struct AiResult { QImage img; QString error; };
	QProgressDialog dlg(QStringLiteral("Upscaling…"), QStringLiteral("Cancel"), 0, 0, this);
	dlg.setWindowModality(Qt::WindowModal);
	dlg.setMinimumDuration(0);
	auto canceled = std::make_shared<std::atomic_bool>(false);
	QObject::connect(&dlg, &QProgressDialog::canceled, &dlg, [canceled]() {
		canceled->store(true);
	});
	QPointer<QProgressDialog> dlgGuard(&dlg);

	auto fut = QtConcurrent::run([src, params]() -> AiResult {
		AiResult r;
		const QSettings settings;
		const bool preferFreeLocalFirst = settings.value(QStringLiteral("AI/preferFreeLocalFirst"), true).toBool();

		if (preferFreeLocalFirst) {
			r.img = laserapp::ai::AiModelRunner::instance().upscaleImage(src, params, &r.error);
			if (!r.img.isNull()) {
				return r;
			}
		}

		const auto cloud = laserapp::cloud_ai::enhanceImage(src);
		if (!cloud.image.isNull()) {
			r.img = cloud.image;
			return r;
		}

		if (!preferFreeLocalFirst) {
			r.img = laserapp::ai::AiModelRunner::instance().upscaleImage(src, params, &r.error);
		}
		if (r.img.isNull() && !cloud.error.trimmed().isEmpty()) {
			r.error = cloud.error;
		}
		return r;
	});
	auto *watcher = new QFutureWatcher<AiResult>(this);
	connect(watcher, &QFutureWatcher<AiResult>::finished, this, [this, watcher, idx, originalHref, dlgGuard, canceled]() mutable {
		if (dlgGuard) {
			dlgGuard->accept();
		}
		if (canceled && canceled->load()) {
			watcher->deleteLater();
			statusBar()->showMessage("AI upscale canceled.", 2000);
			return;
		}
		const AiResult r = watcher->result();
		watcher->deleteLater();
		if (!r.error.isEmpty() || r.img.isNull()) {
			statusBar()->showMessage(r.error.isEmpty() ? QStringLiteral("AI upscale failed.") : r.error, 5000);
			return;
		}
		if (!structuredDoc_.has_value() || idx < 0 || idx >= structuredDoc_->shapes.size()) {
			return;
		}
		if (structuredDoc_->shapes[idx].type != laserapp::SvgShapeType::Image) {
			return;
		}
		const QString newHref = imageToPngDataUrl(r.img);
		if (newHref.trimmed().isEmpty()) {
			statusBar()->showMessage(QStringLiteral("AI upscale: failed to encode image."), 5000);
			return;
		}
		pendingReselectIndices_ = QVector<int>{idx};
		undoStack_.push(new ImageHrefCommand(this, idx, originalHref, newHref, "AI Upscale"));
		statusBar()->showMessage("AI upscale complete.", 5000);
	});
	watcher->setFuture(fut);
	dlg.exec();

}



void MainWindow::aiGenerateLivePreview(laserapp::ai::AiToolsPanel::Operation op) {

	QFile debugFile("ai_debug.txt");

	const bool opened = debugFile.open(QIODevice::Append | QIODevice::Text);

	Q_UNUSED(opened);

	QTextStream out(&debugFile);

	out << "aiGenerateLivePreview called with operation:" << static_cast<int>(op) << "\n";

	// ── AutoNest: operates on multiple selected shapes, not a single image ──
	using Op = laserapp::ai::AiToolsPanel::Operation;
	if (op == Op::AutoNest) {
		debugFile.close();
		if (!aiToolsPanel_ || !structuredDoc_.has_value() || lastSelectionIndices_.size() < 2) {
			statusBar()->showMessage(QStringLiteral("Auto-Nest requires at least 2 selected shapes."), 5000);
			return;
		}
		auto settings = aiToolsPanel_->autoNestSettings();
		QVector<QPainterPath> parts;
		QVector<int> indices;
		for (int i : lastSelectionIndices_) {
			if (i >= 0 && i < structuredDoc_->shapes.size()) {
				QPainterPath p;
				p.addRect(structuredDoc_->shapes[i].rect);
				parts.append(p);
				indices.append(i);
			}
		}
		laserapp::ai::NestParams np;
		np.sheetSize = QSizeF(settings.bedWidth, settings.bedHeight);
		np.spacingMm = settings.partSpacing;
		np.rotationSteps = settings.rotationStep > 0 ? (360 / settings.rotationStep) : 1;
		np.allowMirror = settings.allowMirror;

		// Capture document state for async completion
		auto docSnapshot = structuredDoc_.value();
		statusBar()->showMessage(QStringLiteral("Nesting %1 parts\u2026").arg(parts.size()), 0);

		QFuture<laserapp::ai::NestResult> future = QtConcurrent::run([parts, np]() {
			return laserapp::ai::nestParts(parts, np);
		});
		auto *watcher = new QFutureWatcher<laserapp::ai::NestResult>(this);
		connect(watcher, &QFutureWatcher<laserapp::ai::NestResult>::finished, this,
			[this, watcher, indices, docSnapshot]() {
			auto result = watcher->result();
			watcher->deleteLater();

			if (!structuredDoc_.has_value()) return;
			auto newDoc = docSnapshot;
			for (const auto &pl : result.placements) {
				if (pl.shapeIndex >= 0 && pl.shapeIndex < indices.size()) {
					int docIdx = indices[pl.shapeIndex];
					auto &shape = newDoc.shapes[docIdx];
					double w = shape.rect.width();
					double h = shape.rect.height();
					shape.rect = QRectF(pl.position.x(), pl.position.y(), w, h);
					shape.rotationDeg = pl.rotationDeg;
				}
			}
			auto *cmd = new ReplaceDocumentCommand(this,
				QStringLiteral("Auto-Nest (%1 parts, %2% utilization)")
					.arg(result.placements.size())
					.arg(int(result.sheetUtilization * 100)),
				docSnapshot, newDoc);
			undoStack_.push(cmd);
			statusBar()->showMessage(
				QStringLiteral("Nested %1 parts \u2014 %2% sheet utilization, %3% waste")
					.arg(result.placements.size())
					.arg(int(result.sheetUtilization * 100))
					.arg(int(result.wastePercent)),
				5000);
			if (aiToolsPanel_)
				aiToolsPanel_->setProcessingMode(QStringLiteral("\u2139 Auto-nest: local algorithm"));
		});
		watcher->setFuture(future);
		return;
	}

	// ── KerfCompensation: operates on vector paths, not a raster image ──
	if (op == Op::KerfCompensation) {
		debugFile.close();
		if (!aiToolsPanel_ || lastSelectionIndices_.size() != 1 || !structuredDoc_.has_value()) {
			statusBar()->showMessage(QStringLiteral("Kerf compensation requires a single selected path shape."), 5000);
			return;
		}
		int kIdx = lastSelectionIndices_.first();
		if (kIdx < 0 || kIdx >= structuredDoc_->shapes.size()) return;
		const auto &kShape = structuredDoc_->shapes[kIdx];
		if (kShape.type != laserapp::SvgShapeType::Path || kShape.path.isEmpty()) {
			statusBar()->showMessage(QStringLiteral("Kerf compensation requires a vector path. Select a path shape."), 5000);
			return;
		}
		auto settings = aiToolsPanel_->kerfCompSettings();
		laserapp::ai::KerfParams kp;
		kp.kerfWidthMm = settings.kerfWidth;
		kp.autoDetect = settings.autoDetect;
		kp.powerPercent = static_cast<int>(settings.laserPower);
		kp.speedMmPerMin = static_cast<int>(settings.laserSpeed);
		auto result = laserapp::ai::compensateKerf(kShape.path, kp);
		if (!result.compensatedPaths.isEmpty()) {
			auto newDoc = structuredDoc_.value();
			newDoc.shapes[kIdx].path = result.compensatedPaths;
			auto *cmd = new ReplaceDocumentCommand(this,
				QStringLiteral("Kerf Compensation (%1 mm)")
					.arg(result.appliedKerfMm, 0, 'f', 2),
				structuredDoc_.value(), newDoc);
			undoStack_.push(cmd);
		}
		statusBar()->showMessage(
			QStringLiteral("Kerf compensation: %1 mm kerf, %2 path(s) modified")
				.arg(result.appliedKerfMm, 0, 'f', 2)
				.arg(result.pathsModified),
			5000);
		if (aiToolsPanel_)
			aiToolsPanel_->setProcessingMode(QStringLiteral("\u2139 Kerf compensation: local algorithm"));
		return;
	}

	if (!aiToolsPanel_ || lastSelectionIndices_.size() != 1) {

		out << "No AI tools panel or selection size != 1:" << lastSelectionIndices_.size() << "\n";

		debugFile.close();

		return;

	}

	if (!structuredDoc_.has_value()) {

		out << "No structured doc\n";

		debugFile.close();

		return;

	}



	const int idx = lastSelectionIndices_.first();

	out << "Selected shape index:" << idx << "\n";

	if (idx < 0 || idx >= structuredDoc_->shapes.size()) {

		out << "Invalid shape index\n";

		debugFile.close();

		return;

	}



	auto &shape = structuredDoc_->shapes[idx];

	if (shape.type != laserapp::SvgShapeType::Image || shape.href.isEmpty()) {

		out << "Shape is not an image or has no href\n";

		debugFile.close();

		statusBar()->showMessage(QStringLiteral("AI tools require a raster image. Import a PNG/JPG first."), 5000);

		aiShowLoadingOverlay(false);

		return;

	}

	out << "All checks passed, proceeding with AI processing\n";

	debugFile.close();



	// Store original href and dimensions for revert on first preview

	if (!aiPreviewActive_ || aiPreviewShapeIndex_ != idx) {

		aiPreviewOriginalHref_ = shape.href;

		aiPreviewOriginalRect_ = shape.rect;  // Preserve original dimensions

		aiPreviewShapeIndex_ = idx;

	}



	// Load source image (always from original)

	QImage srcImg = loadImageFromHref(aiPreviewOriginalHref_);

	if (srcImg.isNull()) {

		statusBar()->showMessage(QStringLiteral("Failed to load source image for AI processing"), 5000);

		aiPreviewOriginalHref_.clear();

		aiPreviewShapeIndex_ = -1;

		return;

	}

	aiPreviewActive_ = true;



	// Show loading indicator

	aiShowLoadingOverlay(true);

	statusBar()->showMessage(QStringLiteral("AI processing in progress..."), 0);

	QApplication::processEvents();



	if (op == laserapp::ai::AiToolsPanel::Operation::BackgroundRemoval) {

		auto settings = aiToolsPanel_->backgroundRemovalSettings();

		laserapp::ai::BackgroundRemovalParams params;

		params.threshold = settings.threshold;

		params.edgeSoftness = settings.edgeSoftness;

		params.invertMask = settings.invertMask;

		params.preserveEdges = settings.preserveEdges;

		params.refinementPasses = settings.refinementPasses;



		// Run in background thread

		QFuture<QImage> future = QtConcurrent::run([srcImg, params]() {

			try {

				return laserapp::ai::AiModelRunner::instance().removeBackgroundU2Net(srcImg, params);

			} catch (...) {

				return QImage();

			}

		});



		QFutureWatcher<QImage> *watcher = new QFutureWatcher<QImage>(this);

		const int capturedIdx = idx;

		connect(watcher, &QFutureWatcher<QImage>::finished, this, [this, watcher, capturedIdx]() {

			aiShowLoadingOverlay(false);

			QImage result = watcher->result();

			if (!result.isNull() && structuredDoc_.has_value() &&

			    capturedIdx >= 0 && capturedIdx < structuredDoc_->shapes.size()) {

				// Update the shape's href with the processed image

				aiApplyPreviewToCanvas(capturedIdx, result);

				statusBar()->showMessage(QStringLiteral("Preview ready - click Apply to finalize"), 3000);

				if (aiToolsPanel_)
					aiToolsPanel_->setProcessingMode(QStringLiteral("\u2139 Background removal: local AI"));

			} else {

				statusBar()->showMessage(QStringLiteral("Preview generation failed"), 3000);

			}

			watcher->deleteLater();

		});

		watcher->setFuture(future);

	} else if (op == laserapp::ai::AiToolsPanel::Operation::Upscale) {
		auto settings = aiToolsPanel_->upscaleSettings();
		laserapp::ai::UpscaleParams params;
		params.scaleFactor = settings.scaleFactor;
		params.enhanceDetails = settings.enhanceDetails;
		params.denoiseFirst = settings.denoiseFirst;

		QFuture<QImage> future = QtConcurrent::run([srcImg, params]() {
			return laserapp::ai::AiModelRunner::instance().upscaleImage(srcImg, params);
		});



		QFutureWatcher<QImage> *watcher = new QFutureWatcher<QImage>(this);

		const int capturedIdx = idx;

		connect(watcher, &QFutureWatcher<QImage>::finished, this, [this, watcher, capturedIdx]() {

			aiShowLoadingOverlay(false);

			QImage result = watcher->result();

			if (!result.isNull() && structuredDoc_.has_value() &&

			    capturedIdx >= 0 && capturedIdx < structuredDoc_->shapes.size()) {

				// Update the shape's href with the processed image

				aiApplyPreviewToCanvas(capturedIdx, result);

				statusBar()->showMessage(QStringLiteral("Preview ready - click Apply to finalize"), 3000);

				if (aiToolsPanel_)
					aiToolsPanel_->setProcessingMode(QStringLiteral("\u2139 Upscale: local AI"));

			} else {

				statusBar()->showMessage(QStringLiteral("Preview generation failed"), 3000);

			}

			watcher->deleteLater();

		});

		watcher->setFuture(future);

	} else if (op == laserapp::ai::AiToolsPanel::Operation::Denoise) {

		auto settings = aiToolsPanel_->denoiseSettings();

		laserapp::ai::DenoiseParams params;

		params.strength = settings.strength;

		params.preserveDetails = settings.preserveDetails;

		params.colorDenoise = settings.colorDenoise;



		QFuture<QImage> future = QtConcurrent::run([srcImg, params]() {

			return laserapp::ai::AiModelRunner::instance().denoiseImage(srcImg, params);

		});

		aiStartPreviewWatcher(future, idx, op);

	} else if (op == laserapp::ai::AiToolsPanel::Operation::StyleTransfer) {

		auto settings = aiToolsPanel_->styleTransferSettings();

		laserapp::ai::StyleTransferParams params;

		params.style = static_cast<laserapp::ai::StyleTransferParams::Style>(static_cast<int>(settings.style));

		params.strength = settings.strength;

		params.preserveColors = settings.preserveColors;



		QFuture<QImage> future = QtConcurrent::run([srcImg, params]() {
			try {
				return laserapp::ai::AiModelRunner::instance().applyStyleTransfer(srcImg, params);
			} catch (...) {
				return QImage();
			}
		});
		aiStartPreviewWatcher(future, idx, op);

	} else if (op == laserapp::ai::AiToolsPanel::Operation::DepthEstimation) {

		// Get settings

		auto settings = aiToolsPanel_->depthEstimationSettings();

		laserapp::ai::DepthEstimationParams params;

		params.mode = static_cast<laserapp::ai::DepthEstimationParams::Mode>(settings.mode);

		params.invert = settings.invert;

		params.normalize = settings.normalize;

		params.contrast = settings.contrast;

		params.colorize = settings.colorize;



		QFuture<QImage> future = QtConcurrent::run([srcImg, params]() {
			try {
				return laserapp::ai::AiModelRunner::instance().estimateDepth(srcImg, params);
			} catch (...) {
				return QImage();
			}
		});
		aiStartPreviewWatcher(future, idx, op);

	} else if (op == laserapp::ai::AiToolsPanel::Operation::Colorize) {

		auto settings = aiToolsPanel_->colorizeSettings();

		laserapp::ai::ColorizeParams params;

		params.saturation = settings.saturation;

		params.autoWhiteBalance = settings.autoWhiteBalance;



		QFuture<QImage> future = QtConcurrent::run([srcImg, params]() {

			try {

				return laserapp::ai::AiModelRunner::instance().colorizeImage(srcImg, params);

			} catch (...) {

				return QImage();

			}

		});

		aiStartPreviewWatcher(future, idx, op);

	} else if (op == laserapp::ai::AiToolsPanel::Operation::Inpaint) {

		auto settings = aiToolsPanel_->inpaintSettings();

		laserapp::ai::InpaintParams params;

		params.dilateRadius = settings.dilateRadius;

		// For inpainting, we need a mask - use alpha channel as mask for now

		QImage mask; // Empty mask = use alpha channel of source



		QFuture<QImage> future = QtConcurrent::run([srcImg, mask, params]() {

			try {

				return laserapp::ai::AiModelRunner::instance().inpaintImage(srcImg, mask, params);

			} catch (...) {

				return QImage();

			}

		});

		aiStartPreviewWatcher(future, idx, op);

	} else if (op == laserapp::ai::AiToolsPanel::Operation::FaceEnhance) {

		auto settings = aiToolsPanel_->faceEnhanceSettings();

		laserapp::ai::FaceEnhanceParams params;

		params.detectOnly = settings.detectOnly;

		params.enhanceStrength = settings.enhanceStrength;

		params.upscaleFaces = settings.upscaleFaces;

		params.restoreDetails = settings.restoreDetails;

		const bool detectOnly = params.detectOnly;

		struct FaceResult { QImage img; QVector<QRectF> faces; };

		QFuture<FaceResult> future = QtConcurrent::run([srcImg, params]() -> FaceResult {

			FaceResult r;

			r.faces = laserapp::ai::AiModelRunner::instance().detectFaces(srcImg, nullptr);

			if (params.detectOnly || r.faces.isEmpty()) {

				r.img = srcImg;

			} else {

				try {

					r.img = laserapp::ai::AiModelRunner::instance().enhanceFaces(srcImg, params);

				} catch (...) {

					r.img = srcImg;

				}

			}

			return r;

		});

		auto *faceWatcher = new QFutureWatcher<FaceResult>(this);

		connect(faceWatcher, &QFutureWatcher<FaceResult>::finished, this, [this, faceWatcher, idx, detectOnly]() {

			aiShowLoadingOverlay(false);

			auto r = faceWatcher->result();

			const int faceCount = r.faces.size();

			QImage preview = r.img.convertToFormat(QImage::Format_ARGB32);

			// Draw face boxes on preview for detectOnly mode, or subtle outlines for enhance

			if (!r.faces.isEmpty()) {

				QPainter painter(&preview);

				if (detectOnly) {

					painter.setPen(QPen(QColor(0, 200, 100), 3));

					painter.setFont(QFont(QStringLiteral("Arial"), 11, QFont::Bold));

					for (int i = 0; i < faceCount; ++i) {

						const QRect box = r.faces[i].toRect();

						painter.drawRect(box);

						QRectF labelRect(box.topLeft() + QPoint(0, -22), QSizeF(80, 20));

						painter.fillRect(labelRect, QColor(0, 200, 100, 180));

						painter.setPen(Qt::white);

						painter.drawText(labelRect, Qt::AlignCenter, QStringLiteral("Face %1").arg(i + 1));

						painter.setPen(QPen(QColor(0, 200, 100), 3));

					}

				} else {

					painter.setPen(QPen(QColor(0, 200, 100, 100), 1, Qt::DashLine));

					for (const auto &face : r.faces)

						painter.drawRect(face.toRect());

				}

			}

			aiApplyPreviewToCanvas(idx, preview);

			if (faceCount == 0) {

				statusBar()->showMessage(QStringLiteral("No faces detected"), 3000);

			} else if (detectOnly) {

				statusBar()->showMessage(QStringLiteral("Detected %1 face(s)").arg(faceCount), 3000);

			} else {

				statusBar()->showMessage(QStringLiteral("Enhanced %1 face(s) \u2014 click Apply to finalize").arg(faceCount), 3000);

			}

			if (aiToolsPanel_)

				aiToolsPanel_->setProcessingMode(QStringLiteral("\u2139 Enhance faces: local AI"));

			faceWatcher->deleteLater();

		});

		faceWatcher->setFuture(future);

	} else if (op == laserapp::ai::AiToolsPanel::Operation::TextDetection) {

		// OCR returns text info, not an image - handle differently

		auto settings = aiToolsPanel_->ocrSettings();

		laserapp::ai::OcrParams params;

		params.detectBoxesOnly = settings.detectBoxesOnly;

		params.confidenceThreshold = settings.confidenceThreshold;

		params.straightenText = settings.straightenText;



		QFuture<QVector<laserapp::ai::OcrResult>> future = QtConcurrent::run([srcImg, params]() {
			const auto cloud = laserapp::cloud_ai::extractText(srcImg);
			if (cloud.usedCloud) {
				QVector<laserapp::ai::OcrResult> converted;
				for (const auto &b : cloud.blocks) {
					laserapp::ai::OcrResult r;
					r.text = b.text;
					r.boundingBox = b.bounds;
					r.confidence = 1.0f;
					converted.push_back(r);
				}
				return converted;
			}

			try {

				return laserapp::ai::AiModelRunner::instance().detectText(srcImg, params);

			} catch (...) {

				return QVector<laserapp::ai::OcrResult>();

			}

		});



		QFutureWatcher<QVector<laserapp::ai::OcrResult>> *watcher = new QFutureWatcher<QVector<laserapp::ai::OcrResult>>(this);

		connect(watcher, &QFutureWatcher<QVector<laserapp::ai::OcrResult>>::finished, this, [this, watcher, srcImg, idx]() {

			aiShowLoadingOverlay(false);

			auto results = watcher->result();

			// Draw boxes on image for preview

			QImage preview = srcImg.convertToFormat(QImage::Format_ARGB32);

			QPainter painter(&preview);

			painter.setPen(QPen(Qt::red, 2));

			for (const auto &ocr : results) {

				painter.drawRect(ocr.boundingBox);

			}

			const bool ended = painter.end();

			Q_UNUSED(ended);

			aiApplyPreviewToCanvas(idx, preview);

			if (results.isEmpty()) {

				statusBar()->showMessage(QStringLiteral("No text detected"), 3000);

			} else {

				statusBar()->showMessage(QString("Detected %1 text region(s)").arg(results.size()), 3000);

				if (aiToolsPanel_)
					aiToolsPanel_->setProcessingMode(QStringLiteral("\u2139 Text detection: local CPU"));

			}

			watcher->deleteLater();

		});

		watcher->setFuture(future);

	} else if (op == laserapp::ai::AiToolsPanel::Operation::ObjectSegmentation) {

		auto settings = aiToolsPanel_->segmentationSettings();

		laserapp::ai::SegmentationParams params;

		params.maxObjects = settings.maxObjects;

		params.confidenceThreshold = settings.confidenceThreshold;

		params.outputMasks = settings.outputMasks;

		// Note: autoSelectLargest is a UI setting handled separately



		QFuture<QVector<laserapp::ai::SegmentedObject>> future = QtConcurrent::run([srcImg, params]() {

			try {

				return laserapp::ai::AiModelRunner::instance().segmentObjects(srcImg, params);

			} catch (...) {

				return QVector<laserapp::ai::SegmentedObject>();

			}

		});



		QFutureWatcher<QVector<laserapp::ai::SegmentedObject>> *watcher = new QFutureWatcher<QVector<laserapp::ai::SegmentedObject>>(this);

		connect(watcher, &QFutureWatcher<QVector<laserapp::ai::SegmentedObject>>::finished, this, [this, watcher, srcImg, idx]() {

			aiShowLoadingOverlay(false);

			auto objects = watcher->result();

			if (objects.isEmpty()) {

				statusBar()->showMessage(QStringLiteral("No objects detected"), 3000);

				watcher->deleteLater();

				return;

			}

			// Draw segmentation preview

			QImage preview = srcImg.convertToFormat(QImage::Format_ARGB32);

			QPainter painter(&preview);

			painter.setOpacity(0.2); // Low opacity for subtle highlighting

			int colorIdx = 0;

			QColor colors[] = {Qt::red, Qt::green, Qt::blue, Qt::yellow, Qt::cyan, Qt::magenta};

			for (const auto &obj : objects) {

				painter.fillRect(obj.boundingBox, colors[colorIdx % 6]);

				colorIdx++;

			}

			// Draw outlines and labels

			painter.setOpacity(1.0);

			colorIdx = 0;

			for (const auto &obj : objects) {

				painter.setPen(QPen(colors[colorIdx % 6], 3));

				painter.drawRect(obj.boundingBox);

				painter.setPen(QPen(Qt::white, 2));

				painter.setFont(QFont("Arial", 12, QFont::Bold));

				painter.drawText(obj.boundingBox.topLeft() + QPoint(5, 20), obj.label);

				colorIdx++;

			}

			const bool ended = painter.end();

			Q_UNUSED(ended);

			aiApplyPreviewToCanvas(idx, preview);

			statusBar()->showMessage(QString("Divided image into %1 regions").arg(objects.size()), 3000);

			if (aiToolsPanel_)
				aiToolsPanel_->setProcessingMode(QStringLiteral("\u2139 Segmentation: local CPU (K-means)"));

			watcher->deleteLater();

		});

		watcher->setFuture(future);

	} else if (op == laserapp::ai::AiToolsPanel::Operation::MaterialClassify) {

		auto settings = aiToolsPanel_->materialClassifySettings();

		laserapp::ai::MaterialClassifyParams params;

		params.topK = settings.topK;



		QFuture<QVector<laserapp::ai::MaterialResult>> future = QtConcurrent::run([srcImg, params]() {

			return laserapp::ai::AiModelRunner::instance().classifyMaterial(srcImg, params);

		});



		QFutureWatcher<QVector<laserapp::ai::MaterialResult>> *watcher = new QFutureWatcher<QVector<laserapp::ai::MaterialResult>>(this);

		connect(watcher, &QFutureWatcher<QVector<laserapp::ai::MaterialResult>>::finished, this, [this, watcher]() {

			aiShowLoadingOverlay(false);

			auto results = watcher->result();

			if (!results.isEmpty()) {

				QString msg = QString("Material: %1 (%2% confidence)")

					.arg(results.first().material)

					.arg(int(results.first().confidence * 100));

				statusBar()->showMessage(msg, 5000);

				// Update panel result label with all results
				if (aiToolsPanel_) {
					QString panelText;
					for (int i = 0; i < results.size(); ++i) {
						const auto &r = results[i];
						panelText += QString("%1. %2 (%3%)\n   Power: %4%  Speed: %5 mm/min  Passes: %6")
							.arg(i + 1).arg(r.material).arg(int(r.confidence * 100))
							.arg(r.suggestedPowerPercent).arg(r.suggestedSpeedMmPerMin).arg(r.suggestedPasses);
						if (i < results.size() - 1) panelText += QStringLiteral("\n");
					}
					aiToolsPanel_->setMaterialResult(panelText);
					aiToolsPanel_->setProcessingMode(QStringLiteral("\u2139 Local CPU analysis"));
				}

			} else {

				statusBar()->showMessage(QStringLiteral("Could not classify material"), 3000);

				if (aiToolsPanel_)
					aiToolsPanel_->setMaterialResult(QStringLiteral("No material detected. Try a clearer image."));

			}

			watcher->deleteLater();

		});

		watcher->setFuture(future);

	} else if (op == laserapp::ai::AiToolsPanel::Operation::Vectorize) {

#ifdef QT_DEBUG
		qDebug() << "Starting vectorize operation on image size:" << srcImg.size();
#endif

		auto settings = aiToolsPanel_->vectorizeSettings();

		laserapp::ai::VectorizeParams params;
		params.simplifyLevel = settings.simplifyLevel;
		params.detectCorners = settings.detectCorners;
		params.smoothness = settings.smoothness;
		params.outputClosedPaths = settings.outputClosedPaths;
		params.threshold = settings.threshold;
		params.invert = settings.invert;
		params.cornerAngle = settings.cornerAngle;
		params.minArea = settings.minArea;
		params.thinEdges = settings.thinEdges;

		QFuture<laserapp::ai::VectorizeResult> future = QtConcurrent::run([srcImg, params]() {
			try {
				return laserapp::ai::AiModelRunner::instance().vectorizeImageFull(srcImg, params);
			} catch (...) {
				return laserapp::ai::VectorizeResult();
			}
		});

		auto *watcher = new QFutureWatcher<laserapp::ai::VectorizeResult>(this);
		connect(watcher, &QFutureWatcher<laserapp::ai::VectorizeResult>::finished, this, [this, watcher, srcImg, idx]() {
			aiShowLoadingOverlay(false);
			auto result = watcher->result();

#ifdef QT_DEBUG
			qDebug() << "Vectorize finished - contours:" << result.contourCount
			         << "nodes:" << result.totalNodes << "fallback:" << result.usedFallback;
#endif

			// Update stats in the panel
			if (aiToolsPanel_)
				aiToolsPanel_->setVectorizeStats(result.contourCount, result.totalNodes, result.usedFallback);

			QImage preview;
			if (result.combinedPath.isEmpty()) {
				statusBar()->showMessage(QStringLiteral("Vectorization found no contours \u2014 try adjusting threshold"), 4000);
				watcher->deleteLater();
				return;
			}

			// Build overlay preview: semi-transparent original + vector overlay
			const QSize displaySize = srcImg.size().boundedTo(QSize(1600, 1200));
			preview = srcImg.scaled(displaySize, Qt::KeepAspectRatio, Qt::SmoothTransformation)
			                .convertToFormat(QImage::Format_ARGB32);

			// Dim original
			{
				QPainter dim(&preview);
				dim.setCompositionMode(QPainter::CompositionMode_SourceAtop);
				dim.fillRect(preview.rect(), QColor(255, 255, 255, 140));
			}

			// Scale path to match display image
			const QRectF pathBounds = result.combinedPath.boundingRect();
			if (!pathBounds.isEmpty()) {
				const double sx = preview.width() / static_cast<double>(srcImg.width());
				const double sy = preview.height() / static_cast<double>(srcImg.height());
				const double scale = std::min(sx, sy);

				QTransform xf;
				xf.scale(scale, scale);
				QPainterPath scaledPath = xf.map(result.combinedPath);

				QPainter painter(&preview);
				painter.setRenderHint(QPainter::Antialiasing);
				painter.setPen(QPen(QColor(0, 120, 215), 1.5));
				painter.setBrush(Qt::NoBrush);
				painter.drawPath(scaledPath);
			}

			QString msg = QStringLiteral("Vectorization: %1 contours, %2 nodes")
			              .arg(result.contourCount).arg(result.totalNodes);
			if (result.usedFallback)
				msg += QStringLiteral("  (basic mode)");
			statusBar()->showMessage(msg, 5000);

			if (aiToolsPanel_)
				aiToolsPanel_->setProcessingMode(result.usedFallback
					? QStringLiteral("\u2139 Vectorize: CPU fallback (Potrace)")
					: QStringLiteral("\u2139 Vectorize: ONNX AI model"));

			aiApplyPreviewToCanvas(idx, preview);
			watcher->deleteLater();

		});

		watcher->setFuture(future);

	} else if (op == laserapp::ai::AiToolsPanel::Operation::ObjectDetection) {

		auto settings = aiToolsPanel_->objectDetectionSettings();

		laserapp::ai::ObjectDetectionParams params;

		params.confidenceThreshold = settings.confidenceThreshold;

		params.nmsThreshold = settings.nmsThreshold;



		QFuture<std::pair<QVector<laserapp::ai::DetectedObject>, QString>> future = QtConcurrent::run([srcImg, params]() {

			try {

				QString errorMsg;

				auto result = laserapp::ai::AiModelRunner::instance().detectObjectsYOLO(srcImg, params, &errorMsg);

				if (!errorMsg.isEmpty()) {

					qWarning() << "YOLO Error:" << errorMsg;

				}

				return std::make_pair(result, errorMsg);

			} catch (const std::exception &e) {

				qWarning() << "YOLO Exception:" << e.what();

				return std::make_pair(QVector<laserapp::ai::DetectedObject>(), QString("Exception: %1").arg(e.what()));

			} catch (...) {

				qWarning() << "YOLO Unknown exception";

				return std::make_pair(QVector<laserapp::ai::DetectedObject>(), QStringLiteral("Unknown exception"));

			}

		});



		QFutureWatcher<std::pair<QVector<laserapp::ai::DetectedObject>, QString>> *watcher = new QFutureWatcher<std::pair<QVector<laserapp::ai::DetectedObject>, QString>>(this);

		connect(watcher, &QFutureWatcher<std::pair<QVector<laserapp::ai::DetectedObject>, QString>>::finished, this, [this, watcher, srcImg, idx, settings]() {

			aiShowLoadingOverlay(false);

			auto [objects, errorMsg] = watcher->result();

			if (objects.isEmpty()) {

				QString msg = errorMsg.isEmpty() ? QStringLiteral("No objects detected") : QStringLiteral("YOLO Error: %1").arg(errorMsg);

				statusBar()->showMessage(msg, 5000);

				watcher->deleteLater();

				return;

			}

			// Draw detection preview

			QImage preview = srcImg.convertToFormat(QImage::Format_ARGB32);

			QPainter painter(&preview);

			painter.setPen(QPen(Qt::red, 3));



			for (const auto &obj : objects) {

				// Draw bounding box

				painter.drawRect(obj.boundingBox.toRect());



				// Draw label if enabled

				if (settings.showLabels) {

					QRectF labelRect = obj.boundingBox;

					labelRect.setHeight(25);

					painter.fillRect(labelRect, QColor(255, 0, 0, 180));

					painter.setPen(QPen(Qt::white, 2));

					painter.setFont(QFont("Arial", 10, QFont::Bold));

					painter.drawText(labelRect.adjusted(5, 0, -5, 0), Qt::AlignLeft | Qt::AlignVCenter, obj.className);

				}



				// Draw confidence if enabled

				if (settings.showConfidence) {

					QPointF textPos = obj.boundingBox.topRight() + QPointF(-60, 20);

					QString confText = QString("%1%").arg(int(obj.confidence * 100));

					QRectF textRect(textPos, QSizeF(55, 20));

					painter.fillRect(textRect, QColor(0, 255, 0, 180));

					painter.setPen(QPen(Qt::black, 1));

					painter.setFont(QFont("Arial", 8));

					painter.drawText(textRect, Qt::AlignCenter, confText);

				}

			}

			const bool ended = painter.end();

			Q_UNUSED(ended);

			aiApplyPreviewToCanvas(idx, preview);

			statusBar()->showMessage(QString("Detected %1 object(s)").arg(objects.size()), 3000);

			if (aiToolsPanel_)
				aiToolsPanel_->setProcessingMode(QStringLiteral("\u2139 Object detection: YOLO"));

			watcher->deleteLater();

		});

		watcher->setFuture(future);

	}

	// ── Tier 1+2: Engrave Depth Map ─────────────────────────────────────
	else if (op == laserapp::ai::AiToolsPanel::Operation::EngraveDepthMap) {
		auto settings = aiToolsPanel_->engraveDepthSettings();
		QFuture<QImage> future = QtConcurrent::run([srcImg, settings]() {
			laserapp::ai::EngraveDepthParams p;
			p.gamma = settings.gamma;
			p.contrast = settings.contrast;
			p.enhanceDetails = settings.sharpness > 0.01;
			p.reliefSteps = settings.reliefLevels;
			p.invertForEngrave = settings.invert;
			p.woodType = static_cast<laserapp::ai::EngraveDepthParams::WoodType>(settings.woodType);
			auto result = laserapp::ai::generateEngraveDepthMap(srcImg, p);
			return result.preview.isNull() ? result.depthMap : result.preview;
		});
		aiStartPreviewWatcher(future, idx, op);
	}

	// ── Tier 1+2: Auto Layer Separation ────────────────────────────────
	else if (op == laserapp::ai::AiToolsPanel::Operation::AutoLayerSeparation) {
		auto settings = aiToolsPanel_->autoLayerSepSettings();
		QFuture<QImage> future = QtConcurrent::run([srcImg, settings]() {
			laserapp::ai::AutoLayerParams p;
			p.edgeThreshold = settings.edgeThreshold;
			p.fillAreaMinPx = settings.minEngraveArea;
			// Convert mm → px using image DPI (default 96 if unavailable)
			const double dpmX = srcImg.dotsPerMeterX();
			const double dpi = (dpmX > 0) ? (dpmX / 39.3701) : 96.0;
			p.scoreWidthMaxPx = settings.minScoreWidth * (dpi / 25.4);
			auto result = laserapp::ai::separateLayers(srcImg, p);
			// Create composite visualization: red=Cut, green=Engrave, blue=Score
			QImage vis(srcImg.size(), QImage::Format_ARGB32);
			vis.fill(Qt::black);
			QPainter painter(&vis);
			painter.setOpacity(0.7);
			// Tint cut layer red
			QImage cutTint = result.cutLayer.convertToFormat(QImage::Format_ARGB32);
			for (int y = 0; y < cutTint.height(); ++y) {
				auto *line = reinterpret_cast<QRgb*>(cutTint.scanLine(y));
				for (int x = 0; x < cutTint.width(); ++x) {
					int v = qRed(line[x]);
					line[x] = qRgba(v, 0, 0, v);
				}
			}
			painter.drawImage(0, 0, cutTint);
			// Tint engrave layer green
			QImage engTint = result.engraveLayer.convertToFormat(QImage::Format_ARGB32);
			for (int y = 0; y < engTint.height(); ++y) {
				auto *line = reinterpret_cast<QRgb*>(engTint.scanLine(y));
				for (int x = 0; x < engTint.width(); ++x) {
					int v = qRed(line[x]);
					line[x] = qRgba(0, v, 0, v);
				}
			}
			painter.drawImage(0, 0, engTint);
			// Tint score layer blue
			QImage scoreTint = result.scoreLayer.convertToFormat(QImage::Format_ARGB32);
			for (int y = 0; y < scoreTint.height(); ++y) {
				auto *line = reinterpret_cast<QRgb*>(scoreTint.scanLine(y));
				for (int x = 0; x < scoreTint.width(); ++x) {
					int v = qRed(line[x]);
					line[x] = qRgba(0, 0, v, v);
				}
			}
			painter.drawImage(0, 0, scoreTint);
			painter.end();
			return vis;
		});
		aiStartPreviewWatcher(future, idx, op);
	}

	// ── Tier 2: Portrait Engrave Optimizer ─────────────────────────────
	else if (op == laserapp::ai::AiToolsPanel::Operation::PortraitEngrave) {
		auto settings = aiToolsPanel_->portraitEngraveSettings();
		QFuture<QImage> future = QtConcurrent::run([srcImg, settings]() {
			laserapp::ai::PortraitEngraveParams p;
			p.dither = static_cast<laserapp::ai::PortraitEngraveParams::DitherMode>(
				static_cast<int>(settings.ditherMode));
			p.brightness = settings.brightness;
			p.contrast = settings.contrast;
			p.sharpness = settings.sharpness;
			p.enhanceFaceRegion = (settings.faceBoost > 1.01);
			p.faceBoost = settings.faceBoost;
			p.woodType = settings.woodType;
			auto result = laserapp::ai::optimizePortraitEngrave(srcImg, p);
			return result.preview.isNull() ? result.engraveReady : result.preview;
		});
		aiStartPreviewWatcher(future, idx, op);
	}

	// ── Tier 2: Photo → Lithophane ─────────────────────────────────────
	else if (op == laserapp::ai::AiToolsPanel::Operation::PhotoLithophane) {
		auto settings = aiToolsPanel_->lithophaneSettings();
		QFuture<QImage> future = QtConcurrent::run([srcImg, settings]() {
			laserapp::ai::LithophaneParams p;
			p.minThicknessMm = settings.minThickness;
			p.maxThicknessMm = settings.maxThickness;
			p.resolutionSteps = settings.quantizeLevels > 0 ? settings.quantizeLevels : 256;
			p.invertForBacklit = true;
			p.borderEnabled = settings.addBorder;
			p.borderWidthMm = settings.borderWidth;
			auto result = laserapp::ai::generateLithophane(srcImg, p);
			return result.backlitPreview.isNull() ? result.depthImage : result.backlitPreview;
		});
		aiStartPreviewWatcher(future, idx, op);
	}

}



// Helper to start a standard image preview watcher

void MainWindow::aiStartPreviewWatcher(const QFuture<QImage> &future, int idx, laserapp::ai::AiToolsPanel::Operation op) {

	QFile debugFile("ai_debug.txt");

	const bool opened = debugFile.open(QIODevice::Append | QIODevice::Text);

	if (opened) {

		QTextStream out(&debugFile);

		out << "aiStartPreviewWatcher called for index: " << idx << "\n";

		debugFile.close();

	}



	if (!future.isValid()) {

		aiShowLoadingOverlay(false);

		statusBar()->showMessage(QStringLiteral("AI processing failed to start"), 3000);

		return;

	}



	QFutureWatcher<QImage> *watcher = new QFutureWatcher<QImage>(this);

	connect(watcher, &QFutureWatcher<QImage>::finished, this, [this, watcher, idx, op]() {

		QFile debugFile("ai_debug.txt");

		const bool opened = debugFile.open(QIODevice::Append | QIODevice::Text);

		if (opened) {

			QTextStream out(&debugFile);

			out << "AI processing finished for index: " << idx << "\n";

			debugFile.close();

		}



		try {

			aiShowLoadingOverlay(false);



			if (watcher->isCanceled()) {

				statusBar()->showMessage(QStringLiteral("AI processing canceled"), 3000);

				watcher->deleteLater();

				return;

			}



			QImage result;

			try {

				result = watcher->result();

			} catch (const std::exception &e) {

				statusBar()->showMessage(QString("AI error: %1").arg(e.what()), 3000);

				watcher->deleteLater();

				return;

			} catch (...) {

				statusBar()->showMessage(QStringLiteral("AI processing error"), 3000);

				watcher->deleteLater();

				return;

			}



			if (result.isNull()) {

				QFile debugFile("ai_debug.txt");

				const bool opened = debugFile.open(QIODevice::Append | QIODevice::Text);

				if (opened) {

					QTextStream out(&debugFile);

					out << "AI returned null result for index: " << idx << "\n";

					debugFile.close();

				}

				statusBar()->showMessage(QStringLiteral("AI returned empty result"), 3000);

				watcher->deleteLater();

				return;

			}



			if (!structuredDoc_.has_value() || idx < 0 || idx >= structuredDoc_->shapes.size()) {

				statusBar()->showMessage(QStringLiteral("Preview target no longer valid"), 3000);

				watcher->deleteLater();

				return;

			}



			QFile debugFile("ai_debug.txt");

			const bool opened = debugFile.open(QIODevice::Append | QIODevice::Text);

			if (opened) {

				QTextStream out(&debugFile);

				out << "Applying AI result to canvas for index: " << idx << " result size: " << result.width() << "x" << result.height() << "\n";

				debugFile.close();

			}

			aiApplyPreviewToCanvas(idx, result);

			statusBar()->showMessage(QStringLiteral("Preview ready - click Apply to finalize"), 3000);

			// Update processing mode indicator
			if (aiToolsPanel_) {
				using Op = laserapp::ai::AiToolsPanel::Operation;
				QString modeStr;
				switch (op) {
				case Op::Denoise:        modeStr = QStringLiteral("\u2139 Denoise: local AI"); break;
				case Op::StyleTransfer:  modeStr = QStringLiteral("\u2139 Style transfer: local AI"); break;
				case Op::DepthEstimation: modeStr = QStringLiteral("\u2139 Depth estimation: local AI"); break;
				case Op::Colorize:       modeStr = QStringLiteral("\u2139 Colorize: local AI"); break;
				case Op::Inpaint:        modeStr = QStringLiteral("\u2139 Inpaint: local AI"); break;
				case Op::EngraveDepthMap: modeStr = QStringLiteral("\u2139 Engrave optimizer: local AI"); break;
				case Op::AutoLayerSeparation: modeStr = QStringLiteral("\u2139 Layer separation: local AI"); break;
				case Op::PortraitEngrave: modeStr = QStringLiteral("\u2139 Portrait engrave: local AI"); break;
				case Op::PhotoLithophane: modeStr = QStringLiteral("\u2139 Lithophane: local AI"); break;
				default:
#ifdef LASERAPP_USE_ONNXRUNTIME
					modeStr = QStringLiteral("\u2139 Processed with local AI (ONNX/CPU)");
#else
					modeStr = QStringLiteral("\u2139 Processed with local CPU fallback");
#endif
					break;
				}
				aiToolsPanel_->setProcessingMode(modeStr);
			}

		} catch (...) {

			statusBar()->showMessage(QStringLiteral("Preview display error"), 3000);

		}

		watcher->deleteLater();

	});

	watcher->setFuture(future);

}



void MainWindow::aiApplyPreviewToCanvas(int shapeIdx, const QImage &img) {

	try {

		if (!structuredDoc_.has_value() || shapeIdx < 0 || shapeIdx >= structuredDoc_->shapes.size()) return;

		if (img.isNull()) return;



		// Ensure the image is in a format that QImage::save("*.png") handles universally.

		// Depth estimation fallbacks return Format_Grayscale8 which some downstream

		// loaders may not handle correctly.

		QImage toSave = img;

		if (toSave.format() != QImage::Format_ARGB32 && toSave.format() != QImage::Format_RGB32

		    && toSave.format() != QImage::Format_ARGB32_Premultiplied) {

			toSave = toSave.convertToFormat(QImage::Format_ARGB32);

		}



		// Save to temporary file instead of data URI to avoid overloading SVG

		static std::atomic<int> sCounter{0};

		QString tempDir = QStandardPaths::writableLocation(QStandardPaths::TempLocation);

		QString tempFile = tempDir + QStringLiteral("/laserapp_ai_preview_")

			+ QString::number(QDateTime::currentMSecsSinceEpoch())

			+ QStringLiteral("_") + QString::number(sCounter.fetch_add(1))

			+ QStringLiteral(".png");

		if (!toSave.save(tempFile)) {

			statusBar()->showMessage(QStringLiteral("Failed to save preview image"), 3000);

			return;

		}



		// Update the shape's href with file URL

		auto &shape = structuredDoc_->shapes[shapeIdx];

		shape.href = QStringLiteral("file:///") + tempFile.replace(QStringLiteral("\\"), QStringLiteral("/"));



		// Restore original rect to prevent resizing

		if (aiPreviewActive_ && !aiPreviewOriginalRect_.isEmpty()) {

			shape.rect = aiPreviewOriginalRect_;

		}



		// Refresh the view - force SVG regeneration from structuredDoc, NOT from file

		aiRefreshStructuredDoc();

	} catch (...) {

		statusBar()->showMessage(QStringLiteral("Failed to apply preview"), 3000);

	}

}



// Specialized refresh that always regenerates from structuredDoc_ (not from file)

// This ensures AI preview changes are reflected correctly

void MainWindow::aiRefreshStructuredDoc() {

	if (!structuredDoc_.has_value()) {

		statusBar()->showMessage(QStringLiteral("Refresh: no doc"), 3000);

		return;

	}

	if (!preview_) {

		statusBar()->showMessage(QStringLiteral("Refresh: no preview"), 3000);

		return;

	}

	// Guard: prevent updateAiToolsPanelForSelection from cancelling the
	// preview while showStructured() rebuilds items (selection temporarily clears).
	aiProcessingInProgress_ = true;



	statusBar()->showMessage(QStringLiteral("Refresh step 1: getting selection..."), 0);

	QApplication::processEvents();

	const QVector<int> prevSel = preview_->selectedShapeIndices();



	statusBar()->showMessage(QStringLiteral("Refresh step 2: enabling UI..."), 0);

	QApplication::processEvents();

	setLayersUiEnabled(true);

	setOperationsUiEnabled(true);

	syncLayersUiFromDoc();

	setToolActionsEnabled(true);

	preview_->setResourceBaseDir(currentPath_.isEmpty() ? QString() : QFileInfo(currentPath_).absolutePath());



	statusBar()->showMessage(QStringLiteral("Refresh step 3: generating SVG..."), 0);

	QApplication::processEvents();

	QByteArray svgBytes = laserapp::documentToSvg(*structuredDoc_).toUtf8();



	statusBar()->showMessage(QStringLiteral("Refresh step 4: showStructured..."), 0);

	QApplication::processEvents();



	preview_->showStructured(

		*structuredDoc_,

		[this](int idx, QPointF before, QPointF after) {

			QPointF target = after;

			if (structuredDoc_.has_value() && idx >= 0 && idx < structuredDoc_->shapes.size()) {

				if (structuredDoc_->shapes[idx].type != laserapp::SvgShapeType::Image) {

					target = clampTranslateToWorkspace(idx, after);

				}

			}

			if (target != after) {

				preview_->setShapeTranslate(idx, target);

			}

			undoStack_.push(new MoveShapeCommand(this, idx, before, target));

		},

		snapEnabled_,

		svgBytes);

	// Restore the selection that was active before the view rebuild.
	if (!prevSel.isEmpty()) {
		preview_->setSelectedShapeIndices(prevSel);
	}

	aiProcessingInProgress_ = false;
	statusBar()->showMessage(QStringLiteral("Refresh complete"), 3000);

}



void MainWindow::aiShowLoadingOverlay(bool show) {

	if (show) {

		if (!aiLoadingOverlay_) {

			aiLoadingOverlay_ = new QLabel(preview_);

			aiLoadingOverlay_->setAlignment(Qt::AlignCenter);

			aiLoadingOverlay_->setStyleSheet(

				"QLabel {"

				"  background-color: rgba(0, 0, 0, 180);"

				"  color: white;"

				"  font-size: 14px;"

				"  border-radius: 8px;"

				"  padding: 20px;"

				"}"

			);

			aiLoadingOverlay_->setText("🔄 AI Processing...");

		}



		// Position overlay over the selected image

		if (lastSelectionIndices_.size() == 1 && structuredDoc_.has_value()) {

			const int idx = lastSelectionIndices_.first();

			if (idx >= 0 && idx < structuredDoc_->shapes.size()) {

				const auto &shape = structuredDoc_->shapes[idx];

				// Get screen coordinates of the shape

				QRectF shapeRect = shape.rect;

				shapeRect.translate(shape.translate);

				// Convert to view coordinates

				QRect viewRect = preview_->mapFromScene(shapeRect).boundingRect();

				// Center the overlay on the image

				int overlayW = 150;

				int overlayH = 60;

				int x = viewRect.center().x() - overlayW / 2;

				int y = viewRect.center().y() - overlayH / 2;

				aiLoadingOverlay_->setGeometry(x, y, overlayW, overlayH);

			}

		}



		aiLoadingOverlay_->show();

		aiLoadingOverlay_->raise();

	} else {

		if (aiLoadingOverlay_) {

			aiLoadingOverlay_->hide();

		}

	}

}



void MainWindow::aiCancelPreview() {

	if (!aiPreviewActive_ || !structuredDoc_.has_value()) return;



	// Hide loading overlay if showing

	aiShowLoadingOverlay(false);



	// Restore original href and dimensions

	if (aiPreviewShapeIndex_ >= 0 && aiPreviewShapeIndex_ < structuredDoc_->shapes.size() &&

	    !aiPreviewOriginalHref_.isEmpty()) {

		auto &shape = structuredDoc_->shapes[aiPreviewShapeIndex_];

		shape.href = aiPreviewOriginalHref_;

		if (!aiPreviewOriginalRect_.isEmpty()) {

			shape.rect = aiPreviewOriginalRect_;

		}

		aiRefreshStructuredDoc();

		statusBar()->showMessage(QStringLiteral("Preview cancelled"), 2000);

	}



	aiPreviewOriginalHref_.clear();

	aiPreviewShapeIndex_ = -1;

	aiPreviewActive_ = false;

}



// Keep old function for compatibility but redirect to new one

void MainWindow::aiGeneratePreviewForPanel(laserapp::ai::AiToolsPanel::Operation op) {

	aiGenerateLivePreview(op);

}
