// mainwindow_preview.cpp - Preview and document display functions for MainWindow
#include "mainwindow.h"
#include "misc_helpers.h"
#include "raster_toolchain.h"
#include <QTimer>
#include <QFileInfo>
#include <QFile>
#include <QBuffer>
#include <QPainter>
#include <QSvgRenderer>
#include "material_preview_3d.h"
#include "gl_3d_preview_window.h"
#include "mesh_import.h"
#include "mesh_slicer.h"
#include "gcode_export.h"

// ============================================================================
// Preview Refresh and Display
// ============================================================================

void MainWindow::refreshPreview() {
	if (!editor_ || !preview_) return;
	const QByteArray bytes = editor_->toPlainText().toUtf8();
	if (bytes.trimmed().isEmpty()) return;

	// Try strict parse first — succeeds for SVGs without masks/filters.
	auto parsed = laserapp::tryParseStructuredSvg(bytes, laserapp::StructuredSvgMode::StrictPreviewOnly);

	if (!parsed.doc.has_value() || parsed.doc->shapes.isEmpty()) {
		// SVG uses masks/filters/clipPath.  Build a hybrid document:
		//   • Render the full SVG to a raster image (QSvgRenderer honours
		//     masks/clips, so the image portion looks correct).
		//   • Keep non-image shapes (text paths, vector outlines) from a
		//     best-effort parse so they remain individually editable.
		auto bestEffort = laserapp::tryParseStructuredSvg(
			bytes, laserapp::StructuredSvgMode::BestEffortEditable);

		if (bestEffort.doc.has_value() && !bestEffort.doc->shapes.isEmpty()) {
			laserapp::SvgDocument hybrid;
			const auto &bDoc = *bestEffort.doc;
			hybrid.width   = bDoc.width;
			hybrid.height  = bDoc.height;
			hybrid.viewBox = bDoc.viewBox;

			// --- raster layer for the image portion ---
			bool rasterOk = false;
			const QByteArray imageOnlySvg = laserapp::buildImageOnlySvg(bytes);
			QSvgRenderer r(imageOnlySvg);
			if (r.isValid()) {
				const QSize svgSize = r.defaultSize().isEmpty()
					? QSize(1024, 1024) : r.defaultSize();
				const QSize renderSize(svgSize.width() * 3, svgSize.height() * 3);
				QImage img(renderSize, QImage::Format_ARGB32);
				img.fill(Qt::transparent);
				QPainter painter(&img);
				r.render(&painter);
				painter.end();

				if (!img.isNull()) {
					const double mmPx = 25.4 / 96.0;

					laserapp::SvgLayer imgLayer;
					imgLayer.name  = QStringLiteral("Image");
					imgLayer.color = Qt::white;
					imgLayer.opType    = laserapp::LayerOperationType::Engrave;
					imgLayer.engraveMode = laserapp::EngraveMode::Fill;
					hybrid.layers.push_back(imgLayer);

					laserapp::SvgShape imgShape;
					imgShape.type       = laserapp::SvgShapeType::Image;
					imgShape.layerIndex = 0;
					imgShape.rect = QRectF(0, 0,
						svgSize.width() * mmPx, svgSize.height() * mmPx);

					QByteArray imgData;
					QBuffer buffer(&imgData);
					buffer.open(QIODevice::WriteOnly);
					img.save(&buffer, "PNG");
					imgShape.href = QStringLiteral("data:image/png;base64,%1")
						.arg(QString::fromLatin1(imgData.toBase64()));

					hybrid.shapes.push_back(imgShape);
					rasterOk = true;
				}
			}

			// --- editable layers for non-image shapes (text, paths, etc.) ---
			const int layerOffset = rasterOk ? 1 : 0;
			for (const auto &layer : bDoc.layers) {
				hybrid.layers.push_back(layer);
			}
			for (auto shape : bDoc.shapes) {
				if (shape.type == laserapp::SvgShapeType::Image)
					continue;   // skip broken image shapes, raster covers them
				shape.layerIndex += layerOffset;
				hybrid.shapes.push_back(std::move(shape));
			}

			parsed.doc = hybrid;
		}
	}

	if (parsed.doc.has_value()) {
		showStructuredDoc(*parsed.doc);
	}
	if (promptFitOnNextPreview_) {
		promptFitOnNextPreview_ = false;
		preview_->fitInView(preview_->sceneRect(), Qt::KeepAspectRatio);
	}
}

void MainWindow::showStructuredDoc(const laserapp::SvgDocument &doc) {
	if (!preview_) {
		return;
	}

	const QVector<int> prevSel = pendingReselectIndices_.isEmpty() ? preview_->selectedShapeIndices() : QVector<int>();

	structuredDoc_ = doc;

	// Convert colors based on canvas mode for visibility
	if (preview_->isCanvasBackgroundLight() && structuredDoc_.has_value()) {
		// Light mode: white → black
		for (auto &layer : structuredDoc_->layers) {
			if (layer.color == QColor(Qt::white)) {
				layer.color = QColor(Qt::black);
			}
		}
		for (auto &shape : structuredDoc_->shapes) {
			if (shape.style.stroke == QColor(Qt::white)) {
				shape.style.stroke = QColor(Qt::black);
			}
		}
	} else if (!preview_->isCanvasBackgroundLight() && structuredDoc_.has_value()) {
		// Dark mode: black → white
		for (auto &layer : structuredDoc_->layers) {
			if (layer.color == QColor(Qt::black)) {
				layer.color = QColor(Qt::white);
			}
		}
		for (auto &shape : structuredDoc_->shapes) {
			if (shape.style.stroke == QColor(Qt::black)) {
				shape.style.stroke = QColor(Qt::white);
			}
		}
	}

	setLayersUiEnabled(true);
	setOperationsUiEnabled(true);
	syncLayersUiFromDoc();
	setToolActionsEnabled(true);

	preview_->setResourceBaseDir(currentPath_.isEmpty() ? QString() : QFileInfo(currentPath_).absolutePath());

	QByteArray callerSvgBytes;

	if (!currentPath_.isEmpty() && QFileInfo(currentPath_).exists() && QFileInfo(currentPath_).suffix().compare("svg", Qt::CaseInsensitive) == 0) {
		QFile f(currentPath_);
		if (f.open(QIODevice::ReadOnly)) {
			callerSvgBytes = f.readAll();
		}
	}

	if (callerSvgBytes.isEmpty()) callerSvgBytes = laserapp::documentToSvg(doc).toUtf8();

	preview_->showStructured(
		doc,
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
		callerSvgBytes);

	// showStructured() cleared all items, which triggers a selectionChanged signal.
	// That signal may have consumed keepLayerPropsOnSelectionChange_. Re-set the flag
	// before re-selecting items so the second selectionChanged doesn't close the panel.
	if (layerPropsCompartmentVisible_) {
		keepLayerPropsOnSelectionChange_ = true;
	}

	if (!pendingReselectIndices_.isEmpty()) {
		preview_->setSelectedShapeIndices(pendingReselectIndices_);
		pendingReselectIndices_.clear();
	} else if (!prevSel.isEmpty()) {
		// Best-effort preserve selection across refresh.
		preview_->setSelectedShapeIndices(prevSel);
	}

	if (fitSelectionOnNextStructuredShow_) {
		fitSelectionOnNextStructuredShow_ = false;

		QRectF sel;
		if (preview_->selectedBounds(sel) && sel.isValid() && !sel.isEmpty()) {
			const double m = 10.0;
			sel.adjust(-m, -m, m, m);
			preview_->fitInView(sel, Qt::KeepAspectRatio);
		}
	}

	statusBar()->showMessage("Structured edit enabled: drag shapes to move", 5000);
}

// ============================================================================
// Shape Transformation
// ============================================================================


// ============================================================================
// Layer Hover Preview
// ============================================================================

void MainWindow::showLayerHoverPreview(int layerIndex) {
	if (!preview_ || !structuredDoc_.has_value()) {
		return;
	}

	if (!layerHoverPreviewEnabled_) {
		return;
	}

	if (layerIndex < 0 || layerIndex >= structuredDoc_->layers.size()) {
		return;
	}

	if (hoverPreviewLayerIndex_ == layerIndex) {
		return;
	}

	hoverPreviewLayerIndex_ = layerIndex;

	QVector<QPainterPath> paths;
	QVector<QColor> colors;

	const auto &layer = structuredDoc_->layers[layerIndex];
	QColor c = layer.color;
	c.setAlpha(180);

	for (const auto &s : structuredDoc_->shapes) {
		if (s.layerIndex != layerIndex) continue;

		paths.push_back(shapeToScenePath(s));
		colors.push_back(c);
	}

	if (paths.isEmpty()) {
		preview_->clearExternalPreview(this, QStringLiteral("layer-hover"));
		return;
	}

	preview_->setExternalPreview(this, QStringLiteral("layer-hover"), paths, colors, false);
}

void MainWindow::clearLayerHoverPreview() {
	if (!preview_) return;

	hoverPreviewLayerIndex_ = -1;
	preview_->clearExternalPreview(this, QStringLiteral("layer-hover"));
}

void MainWindow::pulseLayerPreview(int layerIndex) {
	if (!layerHoverPreviewEnabled_) {
		return;
	}

	showLayerHoverPreview(layerIndex);

	QTimer::singleShot(350, this, [this, layerIndex] {
		if (hoverPreviewLayerIndex_ == layerIndex) {
			clearLayerHoverPreview();
		}
	});
}


// ===== END OF FUNCTION =====
void MainWindow::updateMain3DViewFrom2D() {

		if (!glMainWindow_) return;

		// If a 3D slice/mesh preview was explicitly generated, don't overwrite it.

		if (main3dMode_ == Main3DContentMode::MeshSlices) {

			return;

		}

		if (!structuredDoc_.has_value()) {

			glMainWindow_->clearAll();

			glMainWindow_->setShowGrid(true);

			main3dMode_ = Main3DContentMode::None;

			return;

		}



		using namespace Clipper2Lib;

		auto mmToClip = [](double vMm) -> int64_t {

			return int64_t(std::llround(vMm * double(laserapp::kSliceClipperScale)));

		};



		// Work area for material preview

		double workW = 300.0;

		double workH = 300.0;

		QRectF viewBox;

		const bool viewBoxValid = tryParseViewBoxRect(structuredDoc_->viewBox, viewBox) && viewBox.isValid();

		const bool useDocSize = main3dUseDocumentSizeCheck_ && main3dUseDocumentSizeCheck_->isChecked();

		const bool useShape = main3dUseWorkpieceShapeCheck_ && main3dUseWorkpieceShapeCheck_->isChecked() && main3dHasWorkpieceShape_;

		if (useDocSize && viewBoxValid) {

			workW = viewBox.width();

			workH = viewBox.height();

		} else if (useShape && main3dWorkpieceRect_.isValid()) {

			workW = main3dWorkpieceRect_.width();

			workH = main3dWorkpieceRect_.height();

		} else {

			if (main3dWorkpieceWidthSpin_) workW = std::max(10.0, main3dWorkpieceWidthSpin_->value());

			if (main3dWorkpieceHeightSpin_) workH = std::max(10.0, main3dWorkpieceHeightSpin_->value());

		}

		const QRectF workRect = useDocSize && viewBoxValid

			? viewBox

			: (useShape && main3dWorkpieceRect_.isValid() ? main3dWorkpieceRect_ : QRectF(0, 0, workW, workH));



		// Material settings

		double thickness = 0.0;

		laserapp::MaterialType materialType = laserapp::MaterialType::Plywood;

		const bool useProfile = !main3dUseProfileCheck_ || main3dUseProfileCheck_->isChecked();

		const double burnIntensity = main3dBurnSlider_ ? (main3dBurnSlider_->value() / 100.0) : 0.0;

		const QString activeMat = ProfilesManager::instance().activeMaterialName();

		QString profileTexturePath;

		if (useProfile && !activeMat.isEmpty()) {

			const auto mat = ProfilesManager::instance().materialByName(activeMat);

			if (mat.thicknessMm > 0.0) {

				thickness = mat.thicknessMm;

			}

			materialType = guessMaterialTypeFromName(activeMat);

			profileTexturePath = mat.extras.value(QStringLiteral("pbrTexturePath")).toString();

			if (main3dMaterialTypeCombo_) {

				QSignalBlocker b(main3dMaterialTypeCombo_);

				if (!profileTexturePath.isEmpty()) {

					const QString libKey = QStringLiteral("lib:") + activeMat;

					const int libIdx = main3dMaterialTypeCombo_->findData(libKey);

					if (libIdx >= 0) {

						main3dMaterialTypeCombo_->setCurrentIndex(libIdx);

					} else {

						profileTexturePath.clear();

					}

				}

				if (profileTexturePath.isEmpty()) {

					QString matKey = QStringLiteral("proc:plywood");

					switch (materialType) {

						case laserapp::MaterialType::Wood: matKey = QStringLiteral("proc:wood"); break;

						case laserapp::MaterialType::Plywood: matKey = QStringLiteral("proc:plywood"); break;

						case laserapp::MaterialType::MDF: matKey = QStringLiteral("proc:mdf"); break;

						case laserapp::MaterialType::Acrylic: matKey = QStringLiteral("proc:acrylic"); break;

						case laserapp::MaterialType::Leather: matKey = QStringLiteral("proc:leather"); break;

						case laserapp::MaterialType::Cardboard: matKey = QStringLiteral("proc:cardboard"); break;

						case laserapp::MaterialType::Paper: matKey = QStringLiteral("proc:paper"); break;

						default: break;

					}

					const int idx = main3dMaterialTypeCombo_->findData(matKey);

					if (idx >= 0) main3dMaterialTypeCombo_->setCurrentIndex(idx);

				}

			}

			if (thickness <= 0.0 && main3dThicknessSpin_) {

				thickness = main3dThicknessSpin_->value();

			}

			if (main3dThicknessSpin_ && thickness > 0.0) {

				QSignalBlocker b(main3dThicknessSpin_);

				main3dThicknessSpin_->setValue(thickness);

			}

		} else {

			if (main3dMaterialTypeCombo_) {

				const QString sel = main3dMaterialTypeCombo_->currentData().toString();

				if (sel == QStringLiteral("proc:wood")) materialType = laserapp::MaterialType::Wood;

				else if (sel == QStringLiteral("proc:plywood")) materialType = laserapp::MaterialType::Plywood;

				else if (sel == QStringLiteral("proc:mdf")) materialType = laserapp::MaterialType::MDF;

				else if (sel == QStringLiteral("proc:acrylic")) materialType = laserapp::MaterialType::Acrylic;

				else if (sel == QStringLiteral("proc:leather")) materialType = laserapp::MaterialType::Leather;

				else if (sel == QStringLiteral("proc:cardboard")) materialType = laserapp::MaterialType::Cardboard;

				else if (sel == QStringLiteral("proc:paper")) materialType = laserapp::MaterialType::Paper;

			}

			if (main3dThicknessSpin_) {

				thickness = main3dThicknessSpin_->value();

			}

		}



		const bool showMaterial = !main3dShowMaterialCheck_ || main3dShowMaterialCheck_->isChecked();

		const bool showThickness = !main3dShowThicknessCheck_ || main3dShowThicknessCheck_->isChecked();

		const QPainterPath workpiecePath = useShape ? main3dWorkpiecePath_ : QPainterPath();



		laserapp::SliceResult sr;

		sr.planePosMm = 0.0;

		QVector<laserapp::Gl3DPreviewWindow::RasterQuad> raster;

		// Base material quad

		if (showMaterial && workRect.width() > 0.0 && workRect.height() > 0.0) {

			const int texW = std::clamp(int(std::max(200.0, workRect.width() * 6.0)), 256, 2048);

			const int texH = std::clamp(int(std::max(200.0, workRect.height() * 6.0)), 256, 2048);

			QImage materialImg;

			QString matSel = QStringLiteral("proc:plywood");

			if (main3dMaterialTypeCombo_) {

				matSel = main3dMaterialTypeCombo_->currentData().toString();

			}

			if (useProfile && !profileTexturePath.isEmpty()) {

				QImage profileImg(profileTexturePath);

				if (!profileImg.isNull()) {

					materialImg = profileImg.scaled(texW, texH, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);

				}

			} else if (matSel.startsWith(QStringLiteral("lib:"))) {

				const QString name = matSel.mid(QStringLiteral("lib:").size());

				const auto mat = ProfilesManager::instance().materialByName(name);

				const QString path = mat.extras.value(QStringLiteral("pbrTexturePath")).toString();

				if (!path.isEmpty()) {

					QImage libImg(path);

					if (!libImg.isNull()) {

						materialImg = libImg.scaled(texW, texH, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);

					}

				}

			} else if (matSel == QStringLiteral("custom") && !main3dBaseImage_.isNull()) {

				materialImg = main3dBaseImage_.scaled(texW, texH, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);

			} else if (matSel.startsWith(QStringLiteral("preset:"))) {

				const QString presetId = matSel.mid(QStringLiteral("preset:").size());

				materialImg = generateMaterialPresetTexture(presetId, std::max(texW, texH));

				if (materialImg.width() != texW || materialImg.height() != texH) {

					materialImg = materialImg.scaled(texW, texH, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);

				}

			} else {

				materialImg = laserapp::generateMaterialTexture(materialType, std::max(texW, texH));

				if (materialImg.width() != texW || materialImg.height() != texH) {

					materialImg = materialImg.scaled(texW, texH, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);

				}

			}

			materialImg = materialImg.convertToFormat(QImage::Format_ARGB32);



			QImage designImage(texW, texH, QImage::Format_ARGB32);

			designImage.fill(Qt::transparent);

			{

				QPainter painter(&designImage);

				painter.setRenderHint(QPainter::Antialiasing, true);

				const double scaleX = double(texW) / workRect.width();

				const double scaleY = double(texH) / workRect.height();

				painter.scale(scaleX, scaleY);

				painter.translate(-workRect.left(), -workRect.top());



				for (const auto &shape : structuredDoc_->shapes) {

					if (!shape.outputEnabled) continue;

					painter.save();

					painter.translate(shape.translate);

					painter.setTransform(shape.transform, true);



					QPen pen(shape.style.stroke, shape.style.strokeWidth);

					pen.setStyle(shape.style.strokeStyle);

					painter.setPen(pen);

					QBrush brush(shape.style.fillNone ? Qt::NoBrush : QBrush(shape.style.fill));

					painter.setBrush(brush);



					switch (shape.type) {

						case laserapp::SvgShapeType::Rect:

							painter.drawRect(shape.rect);

							break;

						case laserapp::SvgShapeType::Circle:

						case laserapp::SvgShapeType::Ellipse:

							painter.drawEllipse(shape.p1, shape.rect.width(), shape.rect.height());

							break;

						case laserapp::SvgShapeType::Line:

							painter.drawLine(shape.p1, shape.p2);

							break;

						case laserapp::SvgShapeType::Polyline:

							if (!shape.points.isEmpty()) {

								painter.drawPolyline(shape.points.constData(), shape.points.size());

							}

							break;

						case laserapp::SvgShapeType::Polygon:

							if (!shape.points.isEmpty()) {

								painter.drawPolygon(shape.points.constData(), shape.points.size());

							}

							break;

						case laserapp::SvgShapeType::Path:

							painter.drawPath(shape.path);

							break;

						case laserapp::SvgShapeType::Text:

							if (!shape.text.isEmpty()) {

								QFont font(shape.fontFamily.isEmpty() ? QStringLiteral("Arial") : shape.fontFamily);

								font.setPixelSize(int(shape.fontSize));

								painter.setFont(font);

								painter.drawText(shape.rect, Qt::AlignCenter, shape.text);

							}

							break;

						case laserapp::SvgShapeType::Image: {

							// When G-code preview is enabled, render images with raster mode as burn marks

							const bool showGcodePreview = main3dShowGcodePreviewCheck_ && main3dShowGcodePreviewCheck_->isChecked();

							if (showGcodePreview && !shape.href.isEmpty()) {

								QImage img;

								try {

									img = loadImageFromHref(shape.href);

								} catch (...) {

									// Skip on error

								}

								if (!img.isNull()) {

									// Apply raster mode processing

									if (shape.rasterModeOverride >= 0) {

										if (img.format() != QImage::Format_ARGB32 && img.format() != QImage::Format_ARGB32_Premultiplied && img.format() != QImage::Format_RGB32) {

											img = img.convertToFormat(QImage::Format_ARGB32);

										}

										laserapp::RasterToneSettings tone;

										tone.enabled = shape.rasterToneEnabled;

										tone.black = std::clamp(shape.rasterToneBlack, 0, 255);

										tone.white = std::clamp(shape.rasterToneWhite, 0, 255);

										tone.gamma100 = std::clamp(shape.rasterToneGamma100, 10, 500);

										img = laserapp::applyRasterPreprocess(std::move(img),

											shape.rasterAutoLevelOverride,

											shape.rasterBrightnessOverride,

											shape.rasterContrastOverride,

											shape.rasterSharpenOverride,

											shape.rasterDespeckleOverride,

											tone);

										if (shape.rasterThresholdEnabled) {

											laserapp::RasterThresholdSettings ts;

											ts.enabled = true;

											ts.autoThreshold = shape.rasterThresholdAuto;

											ts.threshold = std::clamp(shape.rasterThresholdValue, 0, 255);

											img = laserapp::applyBinaryThreshold(std::move(img), ts, shape.rasterInvertOverride, nullptr);

										}

										laserapp::RasterModeParams modeParams;

										modeParams.mode = shape.rasterModeOverride;

										modeParams.invert = shape.rasterInvertOverride;

										modeParams.thresholdValue = shape.rasterThresholdValue;

										modeParams.heightMapSteps = shape.rasterHeightMapStepsOverride;

										modeParams.powerLevels = shape.rasterPowerLevelsOverride;

										img = laserapp::applyRasterModeEffect(std::move(img), modeParams);

									}

									// Draw the processed image onto the burn mask

									painter.drawImage(shape.rect, img);

								}

							}

							// else skip - handled as raster quads below

							break;

						}

					}

					painter.restore();

				}

				const bool ended = painter.end();

				Q_UNUSED(ended);

			}



			if (useShape && !main3dWorkpiecePath_.isEmpty()) {

				QImage mask(texW, texH, QImage::Format_ARGB32);

				mask.fill(Qt::transparent);

				QPainter mp(&mask);

				mp.setRenderHint(QPainter::Antialiasing, true);

				const double scaleX = double(texW) / workRect.width();

				const double scaleY = double(texH) / workRect.height();

				mp.scale(scaleX, scaleY);

				mp.translate(-workRect.left(), -workRect.top());

				mp.setPen(Qt::NoPen);

				mp.setBrush(Qt::white);

				mp.drawPath(main3dWorkpiecePath_);

				mp.end();



				for (int y = 0; y < texH; ++y) {

					QRgb *mLine = reinterpret_cast<QRgb *>(materialImg.scanLine(y));

					const QRgb *maskLine = reinterpret_cast<const QRgb *>(mask.constScanLine(y));

					for (int x = 0; x < texW; ++x) {

						const int a = qAlpha(maskLine[x]);

						if (a <= 0) {

							mLine[x] = qRgba(qRed(mLine[x]), qGreen(mLine[x]), qBlue(mLine[x]), 0);

						} else if (a < 255) {

							mLine[x] = qRgba(qRed(mLine[x]), qGreen(mLine[x]), qBlue(mLine[x]), a);

						}

					}

				}

			}



			if (burnIntensity > 0.0) {

				const QColor burnColor(38, 20, 8);

				for (int y = 0; y < texH; ++y) {

					QRgb *mLine = reinterpret_cast<QRgb *>(materialImg.scanLine(y));

					const QRgb *dLine = reinterpret_cast<const QRgb *>(designImage.constScanLine(y));

					for (int x = 0; x < texW; ++x) {

						const QColor design = QColor::fromRgba(dLine[x]);

						const double a = design.alphaF();

						if (a <= 0.0) continue;

						const double luma = (design.redF() * 0.299 + design.greenF() * 0.587 + design.blueF() * 0.114);

						const double burnFactor = (1.0 - luma) * a * burnIntensity;

						if (burnFactor <= 0.0) continue;

						const QColor mat = QColor::fromRgb(mLine[x]);

						const int r = int(mat.red() * (1.0 - burnFactor) + burnColor.red() * burnFactor);

						const int g = int(mat.green() * (1.0 - burnFactor) + burnColor.green() * burnFactor);

						const int b = int(mat.blue() * (1.0 - burnFactor) + burnColor.blue() * burnFactor);

						mLine[x] = qRgb(std::clamp(r, 0, 255), std::clamp(g, 0, 255), std::clamp(b, 0, 255));

					}

				}

			}



			laserapp::Gl3DPreviewWindow::RasterQuad matQuad;

			matQuad.image = std::move(materialImg);

			matQuad.cropRect01 = QRectF(0.0, 0.0, 1.0, 1.0);

			matQuad.p00 = QVector3D(float(workRect.left()), float(workRect.top()), 0.0f);

			matQuad.p10 = QVector3D(float(workRect.right()), float(workRect.top()), 0.0f);

			matQuad.p11 = QVector3D(float(workRect.right()), float(workRect.bottom()), 0.0f);

			matQuad.p01 = QVector3D(float(workRect.left()), float(workRect.bottom()), 0.0f);

			raster.push_back(std::move(matQuad));

		}

		// Only add images as separate floating quads when NOT in G-code preview mode

		const bool showGcodePreview = main3dShowGcodePreviewCheck_ && main3dShowGcodePreviewCheck_->isChecked();

		for (const auto &shape : structuredDoc_->shapes) {

			if (shape.type == laserapp::SvgShapeType::Image) {

				// When G-code preview is on, images are already rendered as burns on the material

				if (showGcodePreview) {

					continue;

				}

				QImage img = loadImageFromHref(shape.href);

				if (img.isNull()) {

					continue;

				}

				

				// Apply raster mode processing if enabled (same as 2D preview)

				if (shape.rasterModeOverride >= 0) {

					if (img.format() != QImage::Format_ARGB32 && img.format() != QImage::Format_ARGB32_Premultiplied && img.format() != QImage::Format_RGB32) {

						img = img.convertToFormat(QImage::Format_ARGB32);

					}

					

					// Apply preprocessing (brightness/contrast/sharpen/tone)

					laserapp::RasterToneSettings tone;

					tone.enabled = shape.rasterToneEnabled;

					tone.black = std::clamp(shape.rasterToneBlack, 0, 255);

					tone.white = std::clamp(shape.rasterToneWhite, 0, 255);

					tone.gamma100 = std::clamp(shape.rasterToneGamma100, 10, 500);

					img = laserapp::applyRasterPreprocess(std::move(img),

						shape.rasterAutoLevelOverride,

						shape.rasterBrightnessOverride,

						shape.rasterContrastOverride,

						shape.rasterSharpenOverride,

						shape.rasterDespeckleOverride,

						tone);

					

					// Apply threshold if enabled

					if (shape.rasterThresholdEnabled) {

						laserapp::RasterThresholdSettings ts;

						ts.enabled = true;

						ts.autoThreshold = shape.rasterThresholdAuto;

						ts.threshold = std::clamp(shape.rasterThresholdValue, 0, 255);

						img = laserapp::applyBinaryThreshold(std::move(img), ts, shape.rasterInvertOverride, nullptr);

					}

					

					// Apply the raster mode effect (dithering, line art, etc.)

					laserapp::RasterModeParams modeParams;

					modeParams.mode = shape.rasterModeOverride;

					modeParams.invert = shape.rasterInvertOverride;

					modeParams.thresholdValue = shape.rasterThresholdValue;

					modeParams.heightMapSteps = shape.rasterHeightMapStepsOverride;

					modeParams.powerLevels = shape.rasterPowerLevelsOverride;

					img = laserapp::applyRasterModeEffect(std::move(img), modeParams);

				}

				

				QRectF r = shape.rect.normalized();

				if (r.width() <= 0.0 || r.height() <= 0.0) {

					continue;

				}

				const QPointF tl(r.left(), r.top());

				const QPointF tr(r.right(), r.top());

				const QPointF br(r.right(), r.bottom());

				const QPointF bl(r.left(), r.bottom());



				const bool noTranslate = qFuzzyIsNull(shape.translate.x()) && qFuzzyIsNull(shape.translate.y());

				QTransform combined;

				if (noTranslate && shape.transform.isIdentity()) {

					combined = QTransform();

				} else {

					const QTransform translateM = QTransform::fromTranslate(shape.translate.x(), shape.translate.y());

					combined = translateM * shape.transform;

				}

				auto mapPt = [&](const QPointF &p) -> QPointF {

					return combined.isIdentity() ? p : combined.map(p);

				};



				const QPointF p00 = mapPt(tl);

				const QPointF p10 = mapPt(tr);

				const QPointF p11 = mapPt(br);

				const QPointF p01 = mapPt(bl);



				laserapp::Gl3DPreviewWindow::RasterQuad q;

				q.image = std::move(img);

				q.cropRect01 = shape.cropEnabled ? shape.cropRect01 : QRectF(0.0, 0.0, 1.0, 1.0);

				q.p00 = QVector3D(float(p00.x()), float(p00.y()), 0.0f);

				q.p10 = QVector3D(float(p10.x()), float(p10.y()), 0.0f);

				q.p11 = QVector3D(float(p11.x()), float(p11.y()), 0.0f);

				q.p01 = QVector3D(float(p01.x()), float(p01.y()), 0.0f);

				raster.push_back(std::move(q));

				continue;

			}



			QPainterPath scenePath = shapeToScenePath(shape);

			const QList<QPolygonF> polys = laserapp::pathPolygonsPreferFill(scenePath);

			for (QPolygonF poly : polys) {

				if (poly.size() < 2) continue;

				const bool isClosed = (poly.size() >= 4 && poly.first() == poly.last());

				if (isClosed) {

					poly.removeLast();

					if (poly.size() < 3) continue;

				}

				Path64 p;

				p.reserve(size_t(poly.size()));

				for (const QPointF &pt : poly) {

					p.push_back(Point64(mmToClip(pt.x()), mmToClip(pt.y())));

				}

				if (p.size() < 2) continue;

				if (isClosed) {

					sr.cutClosed.push_back(std::move(p));

				} else {

					sr.infillOpen.push_back(std::move(p));

				}

			}

		}



		laserapp::SlicesResult slices;

		slices.slices.push_back(std::move(sr));



		glMainWindow_->setShowGrid(true);

		laserapp::TriangleMesh workpieceMesh;

		if (showThickness && thickness > 0.0) {

			workpieceMesh = buildExtrudedWorkpieceMesh(workpiecePath, workRect, thickness);

		}

		glMainWindow_->setShowMesh(workpieceMesh.isValid());

		glMainWindow_->setMeshMm(workpieceMesh);

		glMainWindow_->setSlabThicknessMm(showThickness ? thickness : 0.0);

		glMainWindow_->setViewMode(laserapp::Gl3DPreviewWindow::ViewMode::Assembled);

		glMainWindow_->setSlices(slices, laserapp::SliceAxis::Z);

		glMainWindow_->setRasterQuads(raster);

	}


QImage MainWindow::generateMaterialPresetTexture(const QString &presetId, int size) {

		const int s = std::max(256, size);

		QImage img;

		if (presetId == QStringLiteral("wood_oak")) {

			img = laserapp::generateMaterialTexture(laserapp::MaterialType::Wood, s);

			img = applyTint(img, QColor(200, 150, 90), 0.35);

		} else if (presetId == QStringLiteral("wood_walnut")) {

			img = laserapp::generateMaterialTexture(laserapp::MaterialType::Wood, s);

			img = applyTint(img, QColor(110, 70, 40), 0.55);

		} else if (presetId == QStringLiteral("wood_maple")) {

			img = laserapp::generateMaterialTexture(laserapp::MaterialType::Wood, s);

			img = applyTint(img, QColor(235, 210, 170), 0.40);

		} else if (presetId == QStringLiteral("acrylic_clear")) {

			img = laserapp::generateMaterialTexture(laserapp::MaterialType::Acrylic, s);

			img = applyTint(img, QColor(235, 240, 250), 0.35);

		} else if (presetId == QStringLiteral("acrylic_black")) {

			img = laserapp::generateMaterialTexture(laserapp::MaterialType::Acrylic, s);

			img = applyTint(img, QColor(30, 30, 35), 0.80);

		} else if (presetId == QStringLiteral("slate")) {

			img = laserapp::generateMaterialTexture(laserapp::MaterialType::MDF, s);

			img = applyGrayscale(img, 0.85);

			img = applyTint(img, QColor(90, 100, 110), 0.35);

		} else if (presetId == QStringLiteral("cardboard")) {

			img = laserapp::generateMaterialTexture(laserapp::MaterialType::Cardboard, s);

			img = applyTint(img, QColor(190, 150, 95), 0.35);

		}

		return img;

	}

laserapp::TriangleMesh MainWindow::buildExtrudedWorkpieceMesh(const QPainterPath &shapePath, const QRectF &fallbackRect, double thickness) {

		laserapp::TriangleMesh mesh;

		if (thickness <= 0.0) return mesh;

		QPainterPath path = shapePath;

		if (path.isEmpty()) {

			QPainterPath rectPath;

			rectPath.addRect(fallbackRect);

			path = rectPath;

		}

		QVector<QPolygonF> polys = path.toFillPolygons();

		if (polys.isEmpty()) return mesh;

		const float zTop = 0.0f;

		const float zBot = float(-thickness);

		for (QPolygonF poly : polys) {

			if (poly.size() < 3) continue;

			if (poly.first() == poly.last()) poly.removeLast();

			if (poly.size() < 3) continue;

			if (polygonArea(poly) < 0.0) {

				std::reverse(poly.begin(), poly.end());

			}

			const int baseIndex = mesh.vertices.size();

			for (const QPointF &pt : poly) {

				mesh.vertices.push_back(QVector3D(float(pt.x()), float(pt.y()), zTop));

			}

			const int bottomIndex = mesh.vertices.size();

			for (const QPointF &pt : poly) {

				mesh.vertices.push_back(QVector3D(float(pt.x()), float(pt.y()), zBot));

			}

			QVector<int> tris = triangulatePolygon(poly);

			for (int i = 0; i + 2 < tris.size(); i += 3) {

				const int i0 = tris[i];

				const int i1 = tris[i + 1];

				const int i2 = tris[i + 2];

				mesh.indices.push_back(baseIndex + i0);

				mesh.indices.push_back(baseIndex + i1);

				mesh.indices.push_back(baseIndex + i2);

				mesh.indices.push_back(bottomIndex + i0);

				mesh.indices.push_back(bottomIndex + i2);

				mesh.indices.push_back(bottomIndex + i1);

			}

			const int n = poly.size();

			for (int i = 0; i < n; ++i) {

				const int j = (i + 1) % n;

				const int t0 = baseIndex + i;

				const int t1 = baseIndex + j;

				const int b0 = bottomIndex + i;

				const int b1 = bottomIndex + j;

				mesh.indices.push_back(t0);

				mesh.indices.push_back(t1);

				mesh.indices.push_back(b1);

				mesh.indices.push_back(t0);

				mesh.indices.push_back(b1);

				mesh.indices.push_back(b0);

			}

		}

		return mesh;

	}

laserapp::MaterialType MainWindow::guessMaterialTypeFromName(const QString &name) {

	const QString n = name.trimmed().toLower();

	if (n.contains("plywood")) return laserapp::MaterialType::Plywood;

	if (n.contains("mdf")) return laserapp::MaterialType::MDF;

	if (n.contains("acrylic")) return laserapp::MaterialType::Acrylic;

	if (n.contains("leather")) return laserapp::MaterialType::Leather;

	if (n.contains("cardboard")) return laserapp::MaterialType::Cardboard;

	if (n.contains("paper")) return laserapp::MaterialType::Paper;

	if (n.contains("wood")) return laserapp::MaterialType::Wood;

	return laserapp::MaterialType::Plywood;

}

QImage MainWindow::applyTint(QImage img,  const QColor &tint,  double strength) {

	if (img.isNull()) return img;

	img = img.convertToFormat(QImage::Format_ARGB32);

	strength = std::clamp(strength, 0.0, 1.0);

	for (int y = 0; y < img.height(); ++y) {

		QRgb *line = reinterpret_cast<QRgb *>(img.scanLine(y));

		for (int x = 0; x < img.width(); ++x) {

			const QColor c = QColor::fromRgb(line[x]);

			const int r = int(c.red() * (1.0 - strength) + tint.red() * strength);

			const int g = int(c.green() * (1.0 - strength) + tint.green() * strength);

			const int b = int(c.blue() * (1.0 - strength) + tint.blue() * strength);

			line[x] = qRgb(std::clamp(r, 0, 255), std::clamp(g, 0, 255), std::clamp(b, 0, 255));

		}

	}

	return img;

}

QImage MainWindow::applyGrayscale(QImage img,  double mix) {

	if (img.isNull()) return img;

	img = img.convertToFormat(QImage::Format_ARGB32);

	mix = std::clamp(mix, 0.0, 1.0);

	for (int y = 0; y < img.height(); ++y) {

		QRgb *line = reinterpret_cast<QRgb *>(img.scanLine(y));

		for (int x = 0; x < img.width(); ++x) {

			const QColor c = QColor::fromRgb(line[x]);

			const int gray = int(c.red() * 0.299 + c.green() * 0.587 + c.blue() * 0.114);

			const int r = int(c.red() * (1.0 - mix) + gray * mix);

			const int g = int(c.green() * (1.0 - mix) + gray * mix);

			const int b = int(c.blue() * (1.0 - mix) + gray * mix);

			line[x] = qRgb(std::clamp(r, 0, 255), std::clamp(g, 0, 255), std::clamp(b, 0, 255));

		}

	}

	return img;

}
