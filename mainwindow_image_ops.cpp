// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "mainwindow.h"
#include "crop_helpers.h"
#include "image_split_preview.h"
#include "ai/ai_model_runner.h"
#include "cloud_ai_client.h"
#include "load_image_from_href.h"
#include "image_to_png_data_url.h"
#include "image_crop_helpers.h"

// Qt Core
#include <QMessageBox>
#include <QFutureWatcher>
#include <QProgressDialog>
#include <QPointer>
#include <QtConcurrent/QtConcurrentRun>
#include <QImageReader>
#include <QFileInfo>
#include <QUrl>
#include <QBuffer>
#include <QSettings>

// Qt Gui
#include <QPainterPath>

// Standard library
#include <algorithm>
#include <cmath>
#include <atomic>

// Image Operations Implementation

static QRectF makeCenterCropRect01(int imgW, int imgH, double desiredAspect) {

	if (imgW <= 0 || imgH <= 0) {

		return QRectF(0.0, 0.0, 1.0, 1.0);

	}

	if (desiredAspect <= 1e-12) {

		return QRectF(0.0, 0.0, 1.0, 1.0);

	}

	const double srcAspect = double(imgW) / double(imgH);

	if (srcAspect > desiredAspect) {

		// Too wide: crop width.

		const double newW = desiredAspect * double(imgH);

		const double fracW = std::clamp(newW / double(imgW), 0.0, 1.0);

		const double x = (1.0 - fracW) * 0.5;

		return QRectF(x, 0.0, fracW, 1.0);

	}

	// Too tall: crop height.

	const double newH = double(imgW) / desiredAspect;

	const double fracH = std::clamp(newH / double(imgH), 0.0, 1.0);

	const double y = (1.0 - fracH) * 0.5;

	return QRectF(0.0, y, 1.0, fracH);

}



void MainWindow::setImageCropPresetForSelectedImage(int preset) {

	const int idx = selectedImageShapeIndex();

	if (idx < 0 || !structuredDoc_.has_value()) {

		return;

	}

	laserapp::SvgDocument before = *structuredDoc_;

	laserapp::SvgDocument after = *structuredDoc_;

	if (idx < 0 || idx >= after.shapes.size()) return;

	auto &s = after.shapes[idx];

	if (s.type != laserapp::SvgShapeType::Image) {

		return;

	}



	if (preset == 0) {

		s.cropEnabled = false;

		s.cropPreset = 0;

		s.cropRect01 = QRectF(0.0, 0.0, 1.0, 1.0);

		pendingReselectIndices_ = QVector<int>{idx};

		undoStack_.push(new ReplaceDocumentCommand(this, "Crop: None", before, after));

		return;

	}

	if (preset == 99) {

		// Keep existing crop as-is.

		return;

	}



	double desiredAspect = 0.0;

	switch (preset) {

		case 1: desiredAspect = 1.0; break;           // 1:1

		case 2: desiredAspect = 4.0 / 3.0; break;     // 4:3

		case 3: desiredAspect = 3.0 / 2.0; break;     // 3:2

		case 4: desiredAspect = 16.0 / 9.0; break;    // 16:9

		default: desiredAspect = 0.0; break;

	}

	QImage img = loadImageFromHref(s.href);

	if (img.isNull() || img.width() <= 0 || img.height() <= 0) {

		statusBar()->showMessage("Crop: failed to load image.", 5000);

		return;

	}

	const QRectF cr = makeCenterCropRect01(img.width(), img.height(), desiredAspect);

	s.cropEnabled = true;

	s.cropPreset = preset;

	s.cropRect01 = cr;



	pendingReselectIndices_ = QVector<int>{idx};

	QString label = "Crop Preset";

	switch (preset) {

		case 1: label = "Crop: Square"; break;

		case 2: label = "Crop: 4:3"; break;

		case 3: label = "Crop: 3:2"; break;

		case 4: label = "Crop: 16:9"; break;

		default: break;

	}

	undoStack_.push(new ReplaceDocumentCommand(this, label, before, after));

}



void MainWindow::applyCropToSelectedImage() {

	const int idx = selectedImageShapeIndex();

	if (idx < 0 || !structuredDoc_.has_value()) {

		return;

	}

	laserapp::SvgDocument before = *structuredDoc_;

	laserapp::SvgDocument after = *structuredDoc_;

	if (idx < 0 || idx >= after.shapes.size()) {

		return;

	}

	auto &s = after.shapes[idx];

	if (s.type != laserapp::SvgShapeType::Image) {

		return;

	}

	if (!s.cropEnabled) {

		statusBar()->showMessage("Apply Crop: no active crop.", 2000);

		return;

	}

	QRectF r01 = s.cropRect01.normalized();

	r01.setWidth(std::clamp(r01.width(), 1e-6, 1.0));

	r01.setHeight(std::clamp(r01.height(), 1e-6, 1.0));

	r01.setX(std::clamp(r01.x(), 0.0, 1.0 - r01.width()));

	r01.setY(std::clamp(r01.y(), 0.0, 1.0 - r01.height()));

	const bool isFull = (std::abs(r01.x()) <= 1e-6 && std::abs(r01.y()) <= 1e-6 && std::abs(r01.width() - 1.0) <= 1e-6 && std::abs(r01.height() - 1.0) <= 1e-6);

	if (isFull) {

		statusBar()->showMessage("Apply Crop: crop is already full image.", 2000);

		return;

	}



	QImage src = loadImageFromHref(s.href);

	if (src.isNull() || src.width() <= 0 || src.height() <= 0) {

		statusBar()->showMessage("Apply Crop: failed to load image.", 5000);

		return;

	}

	const QRect px = cropRectPixels01(src.size(), r01);

	if (!px.isValid() || px.isEmpty()) {

		statusBar()->showMessage("Apply Crop: invalid crop.", 5000);

		return;

	}

	QImage cropped = src.copy(px);

	if (cropped.isNull() || cropped.width() <= 0 || cropped.height() <= 0) {

		statusBar()->showMessage("Apply Crop: failed to crop image.", 5000);

		return;

	}

	// Normalize format for reliable encoding.

	if (cropped.format() != QImage::Format_ARGB32 && cropped.format() != QImage::Format_RGB32) {

		cropped = cropped.convertToFormat(QImage::Format_ARGB32);

	}

	const QString newHref = imageToPngDataUrl(cropped);

	if (newHref.trimmed().isEmpty()) {

		statusBar()->showMessage("Apply Crop: failed to encode cropped image.", 5000);

		return;

	}



	// Shrink bounds to match the crop box in local coordinates.

	// This preserves on-canvas placement without needing any transform-dependent translate math.

	const QRectF oldRect = s.rect.normalized();

	const QRectF newRect(

		oldRect.left() + oldRect.width() * r01.x(),

		oldRect.top() + oldRect.height() * r01.y(),

		oldRect.width() * r01.width(),

		oldRect.height() * r01.height());

	s.rect = newRect;

	s.href = newHref;



	// Clear crop state (now baked).

	s.cropEnabled = false;

	s.cropPreset = 0;

	s.cropRect01 = QRectF(0.0, 0.0, 1.0, 1.0);



	pendingReselectIndices_ = QVector<int>{idx};

	undoStack_.push(new ReplaceDocumentCommand(this, "Apply Crop", before, after));

}



void MainWindow::aiRemoveBackgroundFromSelectedImage() {

	const int idx = selectedImageShapeIndex();

	if (idx < 0 || !structuredDoc_.has_value()) {

		statusBar()->showMessage("Select exactly one image to process.", 5000);

		return;

	}

	if (idx >= structuredDoc_->shapes.size()) {

		return;

	}

	const auto &s = structuredDoc_->shapes[idx];

	if (s.type != laserapp::SvgShapeType::Image) {

		statusBar()->showMessage("Selected shape is not an image.", 5000);

		return;

	}

	const QString originalHref = s.href;



	QImage src = loadImageFromHref(s.href);

	if (src.isNull()) {

		statusBar()->showMessage("AI background removal: failed to load image.", 5000);

		return;

	}



	struct AiResult { QImage img; QString error; };

	QProgressDialog dlg(QStringLiteral("Removing background…"), QStringLiteral("Cancel"), 0, 0, this);

	dlg.setWindowModality(Qt::WindowModal);

	dlg.setMinimumDuration(0);

	dlg.setCancelButton(nullptr);

	QPointer<QProgressDialog> dlgGuard(&dlg);



	auto fut = QtConcurrent::run([src]() -> AiResult {

		AiResult r;
		const QSettings settings;
		const bool preferFreeLocalFirst = settings.value(QStringLiteral("AI/preferFreeLocalFirst"), true).toBool();

		if (preferFreeLocalFirst) {
			r.img = laserapp::ai::AiModelRunner::instance().removeBackgroundU2Net(src, &r.error);
			if (!r.img.isNull()) {
				return r;
			}
		}

		const auto cloud = laserapp::cloud_ai::removeBackground(src);
		if (!cloud.image.isNull()) {
			r.img = cloud.image;
			return r;
		}

		if (!preferFreeLocalFirst) {
			r.img = laserapp::ai::AiModelRunner::instance().removeBackgroundU2Net(src, &r.error);
		}
		if (r.img.isNull() && !cloud.error.trimmed().isEmpty()) {
			r.error = cloud.error;
		}

		return r;

	});

	auto *watcher = new QFutureWatcher<AiResult>(this);

	connect(watcher, &QFutureWatcher<AiResult>::finished, this, [this, watcher, idx, originalHref, dlgGuard]() mutable {

		if (dlgGuard) {

			dlgGuard->accept();

		}

		const AiResult r = watcher->result();

		watcher->deleteLater();

		if (!r.error.isEmpty() || r.img.isNull()) {

			QMessageBox::warning(this, "AI Background Removal", r.error.isEmpty() ? QStringLiteral("AI processing failed.") : r.error);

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

			QMessageBox::warning(this, "AI Background Removal", "Failed to encode image.");

			return;

		}

		pendingReselectIndices_ = QVector<int>{idx};

		undoStack_.push(new ImageHrefCommand(this, idx, originalHref, newHref, "AI Remove Background"));

		statusBar()->showMessage("AI background removal complete.", 5000);

	});

	watcher->setFuture(fut);

	dlg.exec();

}



void MainWindow::aiRemoveBackgroundFromSelectedImage(const laserapp::ai::BackgroundRemovalParams &params) {

	const int idx = selectedImageShapeIndex();

	if (idx < 0 || !structuredDoc_.has_value()) {

		statusBar()->showMessage("Select exactly one image to process.", 5000);

		return;

	}

	if (idx >= structuredDoc_->shapes.size()) {

		return;

	}

	const auto &s = structuredDoc_->shapes[idx];

	if (s.type != laserapp::SvgShapeType::Image) {

		statusBar()->showMessage("Selected shape is not an image.", 5000);

		return;

	}

	const QString originalHref = s.href;



	QImage src = loadImageFromHref(s.href);

	if (src.isNull()) {

		statusBar()->showMessage("AI background removal: failed to load image.", 5000);

		return;

	}



	struct AiResult { QImage img; QString error; };

	QProgressDialog dlg(QStringLiteral("Removing background…"), QStringLiteral("Cancel"), 0, 0, this);

	dlg.setWindowModality(Qt::WindowModal);

	dlg.setMinimumDuration(0);

	dlg.setCancelButton(nullptr);

	QPointer<QProgressDialog> dlgGuard(&dlg);



	auto fut = QtConcurrent::run([src, params]() -> AiResult {

		AiResult r;
		const QSettings settings;
		const bool preferFreeLocalFirst = settings.value(QStringLiteral("AI/preferFreeLocalFirst"), true).toBool();

		if (preferFreeLocalFirst) {
			r.img = laserapp::ai::AiModelRunner::instance().removeBackgroundU2Net(src, params, &r.error);
			if (!r.img.isNull()) {
				return r;
			}
		}

		const auto cloud = laserapp::cloud_ai::removeBackground(src);
		if (!cloud.image.isNull()) {
			r.img = cloud.image;
			return r;
		}

		if (!preferFreeLocalFirst) {
			r.img = laserapp::ai::AiModelRunner::instance().removeBackgroundU2Net(src, params, &r.error);
		}
		if (r.img.isNull() && !cloud.error.trimmed().isEmpty()) {
			r.error = cloud.error;
		}

		return r;

	});

	auto *watcher = new QFutureWatcher<AiResult>(this);

	connect(watcher, &QFutureWatcher<AiResult>::finished, this, [this, watcher, idx, originalHref, dlgGuard]() mutable {

		if (dlgGuard) {

			dlgGuard->accept();

		}

		const AiResult r = watcher->result();

		watcher->deleteLater();

		if (!r.error.isEmpty() || r.img.isNull()) {

			QMessageBox::warning(this, "AI Background Removal", r.error.isEmpty() ? QStringLiteral("AI processing failed.") : r.error);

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

			QMessageBox::warning(this, "AI Background Removal", "Failed to encode image.");

			return;

		}

		pendingReselectIndices_ = QVector<int>{idx};

		undoStack_.push(new ImageHrefCommand(this, idx, originalHref, newHref, "AI Remove Background"));

		statusBar()->showMessage("AI background removal complete.", 5000);

	});

	watcher->setFuture(fut);

	dlg.exec();

}



void MainWindow::aiUpscaleSelectedImage2x() {

	const int idx = selectedImageShapeIndex();

	if (idx < 0 || !structuredDoc_.has_value()) {

		statusBar()->showMessage("Select exactly one image to process.", 5000);

		return;

	}

	if (idx >= structuredDoc_->shapes.size()) {

		return;

	}

	const auto &s = structuredDoc_->shapes[idx];

	if (s.type != laserapp::SvgShapeType::Image) {

		statusBar()->showMessage("Selected shape is not an image.", 5000);

		return;

	}

	const QString originalHref = s.href;



	QImage src = loadImageFromHref(s.href);

	if (src.isNull()) {

		statusBar()->showMessage("AI upscale: failed to load image.", 5000);

		return;

	}

	constexpr int kMaxUpscaleDim = 512;

	if (src.width() > kMaxUpscaleDim || src.height() > kMaxUpscaleDim) {

		const QSize orig = src.size();

		src = src.scaled(kMaxUpscaleDim, kMaxUpscaleDim, Qt::KeepAspectRatio, Qt::SmoothTransformation);

		statusBar()->showMessage(QString("AI upscale: input downscaled from %1×%2 for performance.")

			.arg(orig.width()).arg(orig.height()), 4000);

	}



	struct AiResult { QImage img; QString error; };

	QProgressDialog dlg(QStringLiteral("Upscaling 2x…"), QStringLiteral("Cancel"), 0, 0, this);

	dlg.setWindowModality(Qt::WindowModal);

	dlg.setMinimumDuration(0);

	auto canceled = std::make_shared<std::atomic_bool>(false);

	QObject::connect(&dlg, &QProgressDialog::canceled, &dlg, [canceled]() {

		canceled->store(true);

	});

	QPointer<QProgressDialog> dlgGuard(&dlg);



	auto fut = QtConcurrent::run([src]() -> AiResult {

		AiResult r;
		const QSettings settings;
		const bool preferFreeLocalFirst = settings.value(QStringLiteral("AI/preferFreeLocalFirst"), true).toBool();

		if (preferFreeLocalFirst) {
			r.img = laserapp::ai::AiModelRunner::instance().upscaleImage2x(src, &r.error);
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
			r.img = laserapp::ai::AiModelRunner::instance().upscaleImage2x(src, &r.error);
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

			QMessageBox::warning(this, "AI Upscale", r.error.isEmpty() ? QStringLiteral("AI processing failed.") : r.error);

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

			QMessageBox::warning(this, "AI Upscale", "Failed to encode image.");

			return;

		}

		pendingReselectIndices_ = QVector<int>{idx};

		undoStack_.push(new ImageHrefCommand(this, idx, originalHref, newHref, "AI Upscale 2x"));

		statusBar()->showMessage("AI upscale complete.", 5000);

	});

	watcher->setFuture(fut);

	dlg.exec();

}



void MainWindow::maskSelectedImageWithSelection() {

	maskSelectedImageWithSelection(Qt::WindingFill);

}



void MainWindow::maskSelectedImageWithSelection(Qt::FillRule fillRule) {

	if (!structuredDoc_.has_value() || !preview_ || !preview_->isStructuredMode()) {

		statusBar()->showMessage("Mask requires structured edit (simple SVG).", 5000);

		return;

	}

	QVector<int> sel = preview_->selectedShapeIndices();

	if (sel.size() < 2) {

		statusBar()->showMessage("Select an image and one or more shapes to mask with.", 5000);

		return;

	}

	std::sort(sel.begin(), sel.end());

	sel.erase(std::unique(sel.begin(), sel.end()), sel.end());



	int imgIdx = -1;

	int imgCount = 0;

	for (int idx : sel) {

		if (idx < 0 || idx >= structuredDoc_->shapes.size()) continue;

		if (structuredDoc_->shapes[idx].type == laserapp::SvgShapeType::Image) {

			imgIdx = idx;

			imgCount += 1;

		}

	}

	if (imgCount != 1 || imgIdx < 0) {

		statusBar()->showMessage("Select exactly one image to mask.", 5000);

		return;

	}



	QPainterPath combinedScene;

	for (int idx : sel) {

		if (idx == imgIdx) continue;

		if (idx < 0 || idx >= structuredDoc_->shapes.size()) continue;

		const auto &s = structuredDoc_->shapes[idx];

		if (s.type == laserapp::SvgShapeType::Image) continue;

		QPainterPath p = shapeToScenePath(s);

		if (p.isEmpty()) continue;

		combinedScene.addPath(p);

	}

	if (combinedScene.isEmpty()) {

		statusBar()->showMessage("Mask: selection produced no usable geometry.", 5000);

		return;

	}



	// Store the clip in the image's local (pre-translate) coordinate space.

	const auto &imgShape = structuredDoc_->shapes[imgIdx];

	QTransform toImageLocal = QTransform::fromTranslate(-imgShape.translate.x(), -imgShape.translate.y());

	QPainterPath clipLocal = toImageLocal.map(combinedScene);

	clipLocal.setFillRule(fillRule);

	// Do NOT call clipLocal.simplified() here — simplified() uses Qt's internal
	// boolean clipper which crashes on Windows Qt 6 with bezier inputs (circles, ellipses).



	laserapp::SvgDocument before = *structuredDoc_;

	laserapp::SvgDocument after = *structuredDoc_;

	auto &dst = after.shapes[imgIdx];

	dst.hasClipPath = true;

	dst.clipPath = clipLocal;



	pendingReselectIndices_ = sel;

	undoStack_.push(new ReplaceDocumentCommand(this, "Mask Image", before, after));

	statusBar()->showMessage(

		QString("Image mask applied (%1).").arg((fillRule == Qt::OddEvenFill) ? "even-odd" : "non-zero"), 2000);

}



void MainWindow::clearMaskForSelectedImage() {

	if (!structuredDoc_.has_value() || !preview_ || !preview_->isStructuredMode()) {

		statusBar()->showMessage("Clear mask requires structured edit (simple SVG).", 5000);

		return;

	}

	QVector<int> sel = preview_->selectedShapeIndices();

	if (sel.isEmpty()) {

		return;

	}

	std::sort(sel.begin(), sel.end());

	sel.erase(std::unique(sel.begin(), sel.end()), sel.end());

	int imgIdx = -1;

	int imgCount = 0;

	for (int idx : sel) {

		if (idx < 0 || idx >= structuredDoc_->shapes.size()) continue;

		if (structuredDoc_->shapes[idx].type == laserapp::SvgShapeType::Image) {

			imgIdx = idx;

			imgCount += 1;

		}

	}

	if (imgCount != 1 || imgIdx < 0) {

		statusBar()->showMessage("Select exactly one image to clear mask.", 5000);

		return;

	}



	laserapp::SvgDocument before = *structuredDoc_;

	laserapp::SvgDocument after = *structuredDoc_;

	auto &dst = after.shapes[imgIdx];

	dst.hasClipPath = false;

	dst.clipPath = QPainterPath();

	pendingReselectIndices_ = sel;

	undoStack_.push(new ReplaceDocumentCommand(this, "Clear Image Mask", before, after));

	statusBar()->showMessage("Image mask cleared.", 2000);

}



void MainWindow::setHueBandEnabledForSelectedImage(bool enabled) {

	const int idx = selectedImageShapeIndex();

	if (idx < 0 || !structuredDoc_.has_value()) {

		return;

	}

	laserapp::SvgDocument before = *structuredDoc_;

	laserapp::SvgDocument after = *structuredDoc_;

	auto &s = after.shapes[idx];

	if (s.type != laserapp::SvgShapeType::Image) {

		return;

	}

	s.hueBandEnabled = enabled;

	// Reasonable defaults for first enable.

	if (enabled) {

		s.hueStartDeg = std::clamp(s.hueStartDeg, 0, 359);

		s.hueEndDeg = std::clamp(s.hueEndDeg, 0, 359);

		s.hueOverlapDeg = std::clamp(s.hueOverlapDeg, 0, 180);

		s.hueNeutralAlpha = std::clamp(s.hueNeutralAlpha, 0, 255);

	}

	pendingReselectIndices_ = QVector<int>{idx};

	undoStack_.push(new ReplaceDocumentCommand(this, enabled ? "Enable Hue Band" : "Disable Hue Band", before, after));

}



void MainWindow::splitSelectedImageIntoHueLayers() {

	const int idx = selectedImageShapeIndex();

	if (idx < 0 || !structuredDoc_.has_value()) {

		return;

	}

	const int n = hueSplitLayersSpin_ ? std::clamp(hueSplitLayersSpin_->value(), 2, 64) : 8;

	const bool overlapMode = (hueSplitModeCombo_ && hueSplitModeCombo_->currentData().toInt() == 1);

	const int overlapDeg = overlapMode ? (hueOverlapSpin_ ? std::clamp(hueOverlapSpin_->value(), 0, 180) : 20) : 0;

	int neutralAlpha = hueNeutralAlphaSpin_ ? std::clamp(hueNeutralAlphaSpin_->value(), 0, 255) : 0;

	// If the user hasn't explicitly chosen a neutral weight, default to fully including neutral pixels

	// in the dedicated Neutral/Gray layer so grayscale gradients don't disappear.

	if (neutralAlpha <= 0) {

		neutralAlpha = 255;

	}



	const laserapp::SvgDocument before = *structuredDoc_;

	laserapp::SvgDocument after = *structuredDoc_;

	if (idx < 0 || idx >= after.shapes.size()) return;

	const auto baseShape = after.shapes[idx];

	if (baseShape.type != laserapp::SvgShapeType::Image) return;

	const int baseLayerIdx = (baseShape.layerIndex >= 0 && baseShape.layerIndex < after.layers.size()) ? baseShape.layerIndex : 0;

	const auto baseLayer = after.layers[baseLayerIdx];



	QVector<int> newShapeIndices;

	newShapeIndices.reserve(n);



	// Create new layers: N hue bins + 1 neutral/gray layer.

	const int firstNewLayerIndex = after.layers.size();

	for (int i = 0; i < n; ++i) {

		const int edge0 = (i * 360) / n;

		const int edge1 = ((i + 1) * 360) / n;

		const int start = std::clamp(edge0, 0, 359);

		const int end = std::clamp(edge1 - 1, 0, 359);

		laserapp::SvgLayer nl = baseLayer;

		nl.opType = laserapp::LayerOperationType::Engrave;

		nl.engraveMode = laserapp::EngraveMode::Fill;

		nl.name = QString("%1 Hue %2-%3").arg(baseLayer.name.isEmpty() ? QString("Image") : baseLayer.name).arg(start).arg(end);

		QColor c = QColor::fromHsv((start + end) / 2, 220, 220);

		if (c.isValid()) nl.color = c;

		after.layers.push_back(nl);

	}

	{

		laserapp::SvgLayer nl = baseLayer;

		nl.opType = laserapp::LayerOperationType::Engrave;

		nl.engraveMode = laserapp::EngraveMode::Fill;

		nl.name = QString("%1 Neutral/Gray").arg(baseLayer.name.isEmpty() ? QString("Image") : baseLayer.name);

		nl.color = generatorNeutral(0.60);

		after.layers.push_back(nl);

	}



	// Replace the selected image shape with N hue-bin shapes + 1 neutral/gray shape.

	QVector<laserapp::SvgShape> newShapes;

	newShapes.reserve(after.shapes.size() - 1 + (n + 1));

	for (int si = 0; si < after.shapes.size(); ++si) {

		if (si != idx) {

			newShapes.push_back(after.shapes[si]);

			continue;

		}

		const int insertionBaseIndex = newShapes.size();

		for (int i = 0; i < n; ++i) {

			const int edge0 = (i * 360) / n;

			const int edge1 = ((i + 1) * 360) / n;

			const int start = std::clamp(edge0, 0, 359);

			const int end = std::clamp(edge1 - 1, 0, 359);

			laserapp::SvgShape ns = baseShape;

			ns.id.clear();

			ns.layerIndex = firstNewLayerIndex + i;

			ns.hueBandEnabled = true;

			ns.hueStartDeg = start;

			ns.hueEndDeg = end;

			ns.hueOverlapDeg = overlapDeg;

			// Neutral pixels are routed to the dedicated Neutral/Gray layer.

			ns.hueNeutralAlpha = 0;

			newShapes.push_back(ns);

			newShapeIndices.push_back(insertionBaseIndex + i);

		}

		// Dedicated neutral/gray layer: include low-saturation pixels (grayscale gradients).

		{

			laserapp::SvgShape ns = baseShape;

			ns.id.clear();

			ns.layerIndex = firstNewLayerIndex + n;

			ns.hueBandEnabled = true;

			// Range is effectively irrelevant for neutral pixels; keep it narrow to avoid pulling in colored pixels.

			ns.hueStartDeg = 0;

			ns.hueEndDeg = 0;

			ns.hueOverlapDeg = 0;

			ns.hueNeutralAlpha = neutralAlpha;

			newShapes.push_back(ns);

			newShapeIndices.push_back(insertionBaseIndex + n);

		}

	}

	after.shapes = std::move(newShapes);



	pendingReselectIndices_ = newShapeIndices;

	undoStack_.push(new ReplaceDocumentCommand(this, "Split Image Into Hue Layers", before, after));

}



void MainWindow::showImagePropertiesDialog() {

	const int idx = selectedImageShapeIndex();

	if (idx < 0 || !structuredDoc_.has_value()) {

		return;

	}

	// Show the image properties toolbar (disabled - using raster compartment now)

	if (imagePropsToolbar_) {

		// imagePropsToolbar_->setVisible(true);  // Hidden - compartment handles this

		syncImageToolbarFromDoc();

	}

}



void MainWindow::autoSplitSelectedImagePreview() {

	using laserapp::cacheImageToFileUrl;

	const int idx = selectedImageShapeIndex();

	if (idx < 0 || !structuredDoc_.has_value()) {

		statusBar()->showMessage("Select a single image to auto-split.", 5000);

		return;

	}

	laserapp::SvgDocument before = *structuredDoc_;

	laserapp::SvgDocument after = *structuredDoc_;

	if (idx < 0 || idx >= after.shapes.size()) return;

	auto &shape = after.shapes[idx];

	if (shape.type != laserapp::SvgShapeType::Image) {

		statusBar()->showMessage("Selected shape is not an image.", 5000);

		return;

	}



	QImage src = loadImageFromHref(shape.href);

	src = applyImageCropIfEnabled(std::move(src), shape);

	if (src.isNull()) {

		QMessageBox::information(this, "Auto-split", "Failed to load image.");

		return;

	}

	QVector<laserapp::SplitComponent> comps = laserapp::autoSplitImage(src, 64, 24);

	if (comps.isEmpty()) {

		QMessageBox::information(this, "Auto-split", "No components found.");

		return;

	}

	ImageSplitPreviewDialog dlg(comps, this);

	if (dlg.exec() != QDialog::Accepted) return;

	QVector<int> sel = dlg.selectedIndices();

	if (sel.isEmpty()) {

		QMessageBox::information(this, "Auto-split", "No components selected.");

		return;

	}



	const int w = src.width();

	const int h = src.height();

	QByteArray keep(w * h, 0);

	for (int selIdx : sel) {

		if (selIdx < 0 || selIdx >= comps.size()) continue;

		const laserapp::SplitComponent &splitComp = comps[selIdx];

		for (int yy = 0; yy < splitComp.mask.height(); ++yy) {

			const QRgb *mrow = reinterpret_cast<const QRgb *>(splitComp.mask.constScanLine(yy));

			for (int xx = 0; xx < splitComp.mask.width(); ++xx) {

				if (mrow[xx] != 0) {

					const int gx = splitComp.bbox.left() + xx;

					const int gy = splitComp.bbox.top() + yy;

					if (gx >= 0 && gy >= 0 && gx < w && gy < h) {

						keep[gy * w + gx] = 1;

					}

				}

			}

		}

	}



	QImage newImg = src.convertToFormat(QImage::Format_ARGB32);

	long long clearedPixels = 0;

	for (int y = 0; y < h; ++y) {

		QRgb *row = reinterpret_cast<QRgb *>(newImg.scanLine(y));

		for (int x = 0; x < w; ++x) {

			if (!keep[y * w + x]) {

				row[x] = qRgba(qRed(row[x]), qGreen(row[x]), qBlue(row[x]), 0);

				++clearedPixels;

			}

		}

	}



	const QString dataUri = laserapp::imageToDataUri(newImg);

	if (dataUri.isEmpty()) {

		QMessageBox::information(this, "Auto-split", "Failed to encode split image.");

		return;

	}



	shape.href = dataUri;

	pendingReselectIndices_ = QVector<int>{idx};

	undoStack_.push(new ReplaceDocumentCommand(this, "Auto-split Image", before, after));

	statusBar()->showMessage(QString("Auto-split kept %1 components; cleared %2 pixels.").arg(sel.size()).arg(clearedPixels), 3000);

}



void MainWindow::setRasterOverridesEnabledForSelectedImage(bool enabled) {

	const int idx = selectedImageShapeIndex();

	if (idx < 0 || !structuredDoc_.has_value()) {

		return;

	}

	laserapp::SvgDocument before = *structuredDoc_;

	laserapp::SvgDocument after = *structuredDoc_;

	auto &s = after.shapes[idx];

	if (s.type != laserapp::SvgShapeType::Image) {

		return;

	}

	s.rasterOverridesEnabled = enabled;

	if (enabled) {

		// Initialize from current global G-code settings so the override is predictable.

		s.rasterModeOverride = int(lastGcodeSettings_.rasterMode);

		s.rasterDpiOverride = lastGcodeSettings_.rasterDpi;

		s.rasterPowerLevelsOverride = lastGcodeSettings_.rasterPowerLevels;

		s.rasterInvertOverride = lastGcodeSettings_.rasterInvert;

		s.rasterThresholdEnabled = lastGcodeSettings_.rasterThresholdEnabled;

		s.rasterThresholdAuto = lastGcodeSettings_.rasterThresholdAuto;

		s.rasterThresholdValue = lastGcodeSettings_.rasterThresholdValue;

		s.rasterToneEnabled = lastGcodeSettings_.rasterToneEnabled;

		s.rasterToneBlack = lastGcodeSettings_.rasterToneBlack;

		s.rasterToneWhite = lastGcodeSettings_.rasterToneWhite;

		s.rasterToneGamma100 = lastGcodeSettings_.rasterToneGamma100;

		s.rasterAutoLevelOverride = lastGcodeSettings_.rasterAutoLevel;

		s.rasterContrastOverride = lastGcodeSettings_.rasterContrast;

		s.rasterDespeckleOverride = lastGcodeSettings_.rasterDespeckle;

		s.rasterMinPowerSOverride = lastGcodeSettings_.rasterMinPowerS;

		s.rasterBidirectionalOverride = lastGcodeSettings_.rasterBidirectional;

	} else {

		// Reset to "None" so the async loader skips raster processing entirely.

		s.rasterModeOverride = -1;

	}

	pendingReselectIndices_ = QVector<int>{idx};

	undoStack_.push(new ReplaceDocumentCommand(this, enabled ? "Enable Raster Overrides" : "Disable Raster Overrides", before, after));

}

void MainWindow::importImageAtPath(const QString &path) {

#ifdef QT_DEBUG
	qDebug() << "importImageAtPath: starting for" << path;
#endif

	if (path.trimmed().isEmpty()) return;

	if (!structuredDoc_.has_value()) {

		statusBar()->showMessage("Import requires structured edit (simple SVG).", 5000);

		return;

	}



	QImageReader reader(path);

	reader.setAutoTransform(true);

	const QSize srcSize = reader.size();

	const int kMaxImportDim = 8192;

	if (srcSize.isValid()) {

		const int maxDim = std::max(srcSize.width(), srcSize.height());

		if (maxDim > kMaxImportDim) {

			const double scale = double(kMaxImportDim) / double(maxDim);

			const QSize scaledSize(

				int(std::lround(srcSize.width() * scale)),

				int(std::lround(srcSize.height() * scale)));

			if (scaledSize.width() > 0 && scaledSize.height() > 0) {

				reader.setScaledSize(scaledSize);

			}

		}

	}

	const QImage img = reader.read();

#ifdef QT_DEBUG
	qDebug() << "importImageAtPath: image read result null?" << img.isNull() << "error:" << reader.errorString();
#endif

	if (img.isNull()) {

		QMessageBox::critical(this, "Import Failed", QString("Failed to read image:\n%1\n\n%2").arg(path, reader.errorString()));

		return;

	}



	laserapp::SvgDocument before = *structuredDoc_;

	laserapp::SvgDocument after = *structuredDoc_;

	if (after.layers.isEmpty()) {

		laserapp::SvgLayer layer;

		layer.name = "Layer 1";

		layer.color = Qt::white;

		after.layers.push_back(layer);

	}

	int parentLayerIndex = activeLayerIndex_;

	if (parentLayerIndex < 0 || parentLayerIndex >= after.layers.size()) {

		parentLayerIndex = 0;

	}



	const auto &parentLayer = after.layers[parentLayerIndex];

	laserapp::SvgLayer newLayer = parentLayer;

	newLayer.name = uniqueLayerName(QString("%1 (Image)").arg(parentLayer.name));

	newLayer.color = parentLayer.color;

	newLayer.opType = laserapp::LayerOperationType::Engrave;

	newLayer.engraveMode = laserapp::EngraveMode::Fill;

	const int newLayerIndex = after.layers.size();

	after.layers.push_back(newLayer);



	// Use image's embedded DPI if available, otherwise default to 96 (screen DPI).

	// This gives a more intuitive size for photos - they import at their intended physical size.

	// The laser raster DPI (lastGcodeSettings_.rasterDpi) is for engraving resolution, not import sizing.

	int imageDpi = 96; // sensible default for screen images

	const int dpmX = img.dotsPerMeterX();

	const int dpmY = img.dotsPerMeterY();

	if (dpmX > 0 && dpmY > 0) {

		// Convert dots per meter to DPI (dots per inch)

		imageDpi = std::max(1, static_cast<int>(std::round((dpmX + dpmY) / 2.0 / 39.3701)));

	}

	const double mmPerPixel = 25.4 / static_cast<double>(imageDpi);

	double wMm = img.width() * mmPerPixel;
	double hMm = img.height() * mmPerPixel;

	const QRectF canvas = workAreaRect();
	if (canvas.width() > 1e-6 && canvas.height() > 1e-6 && (wMm > canvas.width() || hMm > canvas.height())) {
		QMessageBox box(this);
		box.setIcon(QMessageBox::Warning);
		box.setWindowTitle(QStringLiteral("Large Image Import"));
		box.setText(QStringLiteral("This image is larger than your machine canvas."));
		box.setInformativeText(
			QStringLiteral("Image size: %1 × %2 mm\nCanvas size: %3 × %4 mm\n\nScale to fit canvas while preserving aspect ratio?")
				.arg(QString::number(wMm, 'f', 1))
				.arg(QString::number(hMm, 'f', 1))
				.arg(QString::number(canvas.width(), 'f', 1))
				.arg(QString::number(canvas.height(), 'f', 1)));
		auto *scaleBtn = box.addButton(QStringLiteral("Scale to Fit"), QMessageBox::AcceptRole);
		auto *keepBtn = box.addButton(QStringLiteral("Keep Original Size"), QMessageBox::DestructiveRole);
		auto *cancelBtn = box.addButton(QMessageBox::Cancel);
		Q_UNUSED(scaleBtn);
		box.exec();
		if (box.clickedButton() == cancelBtn) {
			return;
		}
		if (box.clickedButton() != keepBtn) {
			const double scale = std::min(canvas.width() / wMm, canvas.height() / hMm);
			if (scale > 0.0 && scale < 1.0) {
				wMm *= scale;
				hMm *= scale;
			}
		}
	}



	laserapp::SvgShape shape;

	shape.type = laserapp::SvgShapeType::Image;

	shape.layerIndex = newLayerIndex;

	shape.rect = QRectF(0, 0, wMm, hMm);

	// Convert image to data URI for portability (so the file can be moved between PCs)
	QByteArray imgData;
	QBuffer buffer(&imgData);
	buffer.open(QIODevice::WriteOnly);
	// Save as PNG to preserve quality and transparency
	if (!img.save(&buffer, "PNG")) {
		qWarning() << "importImageAtPath: failed to encode image to PNG";
		QMessageBox::critical(this, "Import Failed", "Failed to encode image data.");
		return;
	}
	const QString base64 = imgData.toBase64();
	shape.href = QString("data:image/png;base64,%1").arg(base64);

	shape.translate = QPointF(

		qMax(0.0, (canvas.width() - wMm) * 0.5),

		qMax(0.0, (canvas.height() - hMm) * 0.5));

	after.shapes.push_back(shape);



	activeLayerIndex_ = newLayerIndex;

	undoStack_.push(new ReplaceDocumentCommand(this, "Import Image Into New Layer", before, after));

	// Auto-repro sequence removed to avoid import-time crashes.

	statusBar()->showMessage(QString("Image imported into new layer (%1 DPI).").arg(imageDpi), 5000);

}


// Image Helper Function Wrappers
// These wrappers delegate to standalone functions defined in separate files

QImage MainWindow::loadImageFromHref(const QString &href) {
	return ::loadImageFromHref(href);
}

QString MainWindow::imageToPngDataUrl(const QImage &img) {
	return ::imageToPngDataUrl(img);
}

QImage MainWindow::applyImageCropIfEnabled(QImage &&src, laserapp::SvgShape &shape) {
	return ::applyImageCropIfEnabled(std::move(src), shape);
}

// ============================================================================
// Image Crop Helpers
// ============================================================================

QRectF MainWindow::makeCenterCropRect01(int imgW, int imgH, double desiredAspect) {
	if (imgW <= 0 || imgH <= 0) {
		return QRectF(0.0, 0.0, 1.0, 1.0);
	}
	if (desiredAspect <= 1e-12) {
		return QRectF(0.0, 0.0, 1.0, 1.0);
	}
	const double srcAspect = double(imgW) / double(imgH);
	if (srcAspect > desiredAspect) {
		// Too wide: crop width.
		const double newW = desiredAspect * double(imgH);
		const double fracW = std::clamp(newW / double(imgW), 0.0, 1.0);
		const double x = (1.0 - fracW) * 0.5;
		return QRectF(x, 0.0, fracW, 1.0);
	}
	// Too tall: crop height.
	const double newH = double(imgW) / desiredAspect;
	const double fracH = std::clamp(newH / double(imgH), 0.0, 1.0);
	const double y = (1.0 - fracH) * 0.5;
	return QRectF(0.0, y, 1.0, fracH);
}
