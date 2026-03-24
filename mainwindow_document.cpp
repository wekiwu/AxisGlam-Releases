// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

// Document and file operations for MainWindow
// Extracted from main.cpp to improve compilation performance

#include "mainwindow.h"
#include "marketplace_export_dialog.h"

#include "order_cutting_dialog.h"
#include "project_serializer.h"
#include "cloud_ai_client.h"
#include "license_manager.h"
#include "dxf_import.h"
#include "hpgl_import.h"
#include "lightburn_import.h"
#include "xcs_import.h"
#include "pdf_import.h"
#include "ai_import.h"

#include "design_template_system.h"

// Qt includes for file and document operations
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QSaveFile>
#include <QTextStream>
#include <QImageReader>
#include <QImageWriter>
#include <QImage>
#include <QBuffer>
#include <QMessageBox>
#include <QInputDialog>
#include <QSettings>
#include <QDir>
#include <QStandardPaths>
#include <QCryptographicHash>
#include <QtConcurrent>
#include <QFutureWatcher>
#include <QDateTime>
#include <QSvgRenderer>
#include <QUrl>
#include <QThread>
#include <QScrollArea>
#include <QFormLayout>
#include <QCheckBox>
#include <QSpinBox>
#include <QDoubleSpinBox>
#include <QComboBox>
#include <QLabel>
#include <QPlainTextEdit>
#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QGridLayout>
#include <QLineEdit>
#include <QPushButton>
#include <QToolButton>
#include <QFrame>
#include "gcode_preview_view.h"

// Constants
static constexpr int kMaxRecentFiles = 10;
static constexpr const char *kDocumentUnitsKey = "laserappDocumentUnits";

// ============================================================
// DOCUMENT CREATION AND NEW DOCUMENT
// ============================================================

bool MainWindow::newDocumentFromTemplate() {

	const bool hasSingleTab = (projectTabs_.size() <= 1);

	const bool isEmptyStructured = structuredDoc_.has_value() && isDefaultSvgTemplatePlaceholderDoc();

	const bool isEmptyEditor = editor_ && (editor_->toPlainText().trimmed() == defaultSvgTemplate().trimmed());

	const bool isEmptyDoc = isEmptyStructured || isEmptyEditor;

	if (hasSingleTab && !dirty_ && currentPath_.isEmpty() && isEmptyDoc) {

		undoStack_.clear();

		if (editor_) {

			editor_->blockSignals(true);

			editor_->setPlainText(defaultSvgTemplate());

			editor_->blockSignals(false);

		}

		promptFitOnNextPreview_ = false;

		refreshPreview();

		setDirty(false);

		syncCurrentTabInfo();

		updateWindowTitleFromTab();

		statusBar()->showMessage("New document.", 1500);

		return true;

	}

	createNewTab();

	statusBar()->showMessage("New document.", 1500);

	return true;

}

// ============================================================
// TEMPLATE GALLERY
// ============================================================

void MainWindow::showTemplateGallery()
{
	// Lazy-initialize the template library
	if (!templateLibrary_) {
		templateLibrary_ = new laserapp::DesignTemplateLibrary();
		templateLibrary_->loadBuiltinTemplates();
	}

	QDialog dlg(this);
	dlg.setWindowTitle("New from Template");
	dlg.resize(720, 520);

	auto *root = new QVBoxLayout(&dlg);

	// ── Search + category row ────────────────────────────────
	auto *filterRow = new QHBoxLayout;
	auto *searchEdit = new QLineEdit;
	searchEdit->setPlaceholderText("Search templates\u2026");
	auto *catCombo = new QComboBox;
	catCombo->addItem("All Categories");
	for (const QString &cat : templateLibrary_->categories())
		catCombo->addItem(cat);
	filterRow->addWidget(searchEdit, 1);
	filterRow->addWidget(catCombo);
	root->addLayout(filterRow);

	// ── Scrollable card grid ─────────────────────────────────
	auto *scroll = new QScrollArea;
	scroll->setWidgetResizable(true);
	auto *gridWidget = new QWidget;
	auto *grid = new QGridLayout(gridWidget);
	grid->setSpacing(10);
	scroll->setWidget(gridWidget);
	root->addWidget(scroll, 1);

	// Tracks which template the user clicked
	const laserapp::DesignTemplate *selected = nullptr;

	auto populateGrid = [&](const QString &filterText, const QString &filterCat) {
		// Clear existing buttons
		while (QLayoutItem *item = grid->takeAt(0)) {
			if (item->widget()) item->widget()->deleteLater();
			delete item;
		}
		selected = nullptr;

		QVector<const laserapp::DesignTemplate *> items;
		if (!filterText.isEmpty()) {
			items = templateLibrary_->searchTemplates(filterText);
		} else if (filterCat == "All Categories") {
			// All templates
			for (const QString &cat : templateLibrary_->categories())
				items += templateLibrary_->templatesByCategory(cat);
		} else {
			items = templateLibrary_->templatesByCategory(filterCat);
		}

		int col = 0, row = 0;
		constexpr int kCols = 4;
		for (const laserapp::DesignTemplate *tmpl : items) {
			auto *btn = new QToolButton;
			btn->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
			btn->setFixedSize(150, 120);
			btn->setCheckable(true);

			// Build label: name + canvas size hint
			const QString label = QString("%1\n%2 \xc3\x97 %3 mm")
				.arg(tmpl->name)
				.arg(static_cast<int>(tmpl->canvasSize.width()))
				.arg(static_cast<int>(tmpl->canvasSize.height()));
			btn->setText(label);
			btn->setToolTip(tmpl->description);

			// Use thumbnail if available, otherwise a placeholder icon
			if (!tmpl->thumbnailPng.isEmpty()) {
				QPixmap pm;
				pm.loadFromData(tmpl->thumbnailPng, "PNG");
				btn->setIcon(QIcon(pm));
				btn->setIconSize(QSize(80, 60));
			} else {
				// Generic document icon placeholder
				QPixmap placeholder(80, 60);
				placeholder.fill(QColor(60, 60, 80));
				btn->setIcon(QIcon(placeholder));
				btn->setIconSize(QSize(80, 60));
			}

			const laserapp::DesignTemplate *tmplPtr = tmpl;
			connect(btn, &QToolButton::clicked, [&selected, tmplPtr, gridWidget]() {
				// Deselect all other buttons
				for (auto *sib : gridWidget->findChildren<QToolButton *>())
					sib->setChecked(false);
				selected = tmplPtr;
			});

			grid->addWidget(btn, row, col);
			if (++col >= kCols) { col = 0; ++row; }
		}
	};

	populateGrid(QString(), "All Categories");

	connect(searchEdit, &QLineEdit::textChanged, [&](const QString &text) {
		populateGrid(text, catCombo->currentText());
	});
	connect(catCombo, &QComboBox::currentTextChanged, [&](const QString &cat) {
		populateGrid(searchEdit->text(), cat);
	});

	// ── Button row ───────────────────────────────────────────
	auto *btnRow = new QHBoxLayout;
	auto *openBtn = new QPushButton("Open Template");
	openBtn->setDefault(true);
	auto *cancelBtn = new QPushButton("Cancel");
	btnRow->addStretch();
	btnRow->addWidget(cancelBtn);
	btnRow->addWidget(openBtn);
	root->addLayout(btnRow);

	connect(cancelBtn, &QPushButton::clicked, &dlg, &QDialog::reject);
	connect(openBtn, &QPushButton::clicked, &dlg, [&]() {
		if (selected) dlg.accept();
	});

	if (dlg.exec() != QDialog::Accepted || !selected)
		return;

	// Build a blank SVG sized to the template canvas
	const int w = static_cast<int>(selected->canvasSize.width());
	const int h = static_cast<int>(selected->canvasSize.height());
	const QString svgText = QString(
		"<svg xmlns=\"http://www.w3.org/2000/svg\" "
		"width=\"%1mm\" height=\"%2mm\" viewBox=\"0 0 %1 %2\" "
		"data-laserapp-layers=\"Engrave|#ffffff|engrave;Cut|#ff0000|cut\">\n"
		"</svg>\n").arg(w).arg(h);

	createNewTab();
	if (editor_) {
		editor_->blockSignals(true);
		editor_->setPlainText(svgText);
		editor_->blockSignals(false);
	}
	refreshPreview();
	setDirty(false);
	syncCurrentTabInfo();
	updateWindowTitleFromTab();

	QTimer::singleShot(0, this, [this] {
		if (zoomFitAction_) zoomFitAction_->trigger();
	});

	statusBar()->showMessage(QString("Template \"%1\" opened (%2\xc3\x97%3 mm).")
		.arg(selected->name).arg(w).arg(h), 3000);
}

// ============================================================
// FILE OPEN OPERATIONS
// ============================================================

void MainWindow::openFile() {

	const QString path = QFileDialog::getOpenFileName(
		this,
		"Open File",
		QString(),
		"AxisGlam / SVG / Images / LightBurn / XCS / DXF / HPGL / PDF/AI/EPS (*.axisglam *.laserapp *.svg *.png *.jpg *.jpeg *.bmp *.lbrn *.lbrn2 *.xcs *.dxf *.plt *.hpgl *.pdf *.ai *.eps);;AxisGlam Project (*.axisglam *.laserapp);;DXF Files (*.dxf);;LightBurn Files (*.lbrn *.lbrn2);;XCS Files (*.xcs);;HPGL/PLT Files (*.plt *.hpgl);;PDF/AI/EPS Files (*.pdf *.ai *.eps);;SVG Files (*.svg);;Image Files (*.png *.jpg *.jpeg *.bmp);;All Files (*.*)");

	if (path.isEmpty()) {
		return;
	}

	openFileInNewTab(path);

}


bool MainWindow::openFilePath(const QString &path) {

	if (path.isEmpty()) {
		return false;
	}

	QString resolvedPath = path;

	QString ext = QFileInfo(resolvedPath).suffix().trimmed().toLower();

	bool isSvg = (ext == "svg" || ext == "laserapp" || ext == "axisglam");

	const bool isRaster = (ext == "png" || ext == "jpg" || ext == "jpeg" || ext == "bmp");

	const bool isLightBurn = (ext == "lbrn" || ext == "lbrn2");

	const bool isXcs = (ext == "xcs");

	const bool isDxf = (ext == "dxf");

	const bool isHpgl = (ext == "plt" || ext == "hpgl" || ext == "hp");

	const bool isVectorConvert = (ext == "pdf" || ext == "ai" || ext == "eps");

	if (isVectorConvert) {
		QFile file(resolvedPath);
		if (!file.open(QIODevice::ReadOnly)) {
			QMessageBox::critical(this, QStringLiteral("Open Failed"),
				QString("Failed to open file:\n%1").arg(resolvedPath));
			return false;
		}
		const QByteArray bytes = file.readAll();
		file.close();

		const auto extCopy = ext;
		const auto gcsCopy = lastGcodeSettings_;

		statusBar()->showMessage(QString("Importing %1...").arg(QFileInfo(resolvedPath).fileName()));

		// Run parsing in a background thread to avoid blocking the UI.
		struct VectorResult {
			laserapp::ParseResult parsed;
		};

		auto worker = [bytes, extCopy, gcsCopy]() -> VectorResult {
			VectorResult r;
			if (extCopy == "pdf") {
				laserapp::PdfImportOptions pdfOpts;
				pdfOpts.unitScale = 25.4 / 72.0; // PDF points → mm
				r.parsed = laserapp::tryParsePdfDocument(bytes, gcsCopy, pdfOpts);
			} else if (extCopy == "ai") {
				laserapp::AiImportOptions aiOpts;
				r.parsed = laserapp::tryParseAiDocument(bytes, gcsCopy, aiOpts);
			} else if (extCopy == "eps") {
				laserapp::AiImportOptions epsOpts;
				r.parsed = laserapp::tryParseEpsDocument(bytes, gcsCopy, epsOpts);
			}
			return r;
		};

		QFuture<VectorResult> future = QtConcurrent::run(worker);
		QFutureWatcher<VectorResult> *watcher = new QFutureWatcher<VectorResult>(this);

		connect(watcher, &QFutureWatcher<VectorResult>::finished, this, [this, watcher, resolvedPath]() {
			const auto result = watcher->future().result();

			if (!result.parsed.doc.has_value()) {
				QMessageBox::critical(this, QStringLiteral("Import Failed"),
					result.parsed.reason.isEmpty() ? QStringLiteral("Failed to import file.") : result.parsed.reason);
				threadSafeDeleteLater(watcher);
				return;
			}

			laserapp::SvgDocument doc = *result.parsed.doc;
			separateImageShapesIntoOwnLayers(doc);
			const bool scaled = maybePromptScaleToFitWorkspace(doc, "Open PDF/AI/EPS");
			const QString svgText = laserapp::documentToSvg(doc);
			editor_->blockSignals(true);
			editor_->setPlainText(svgText);
			editor_->blockSignals(false);
			currentPath_.clear();
			setDirty(true);
			promptFitOnNextPreview_ = false;
			showStructuredDoc(doc);
			preview_->fitInView(preview_->sceneRect(), Qt::KeepAspectRatio);
			statusBar()->showMessage(
				QString("Imported %1%2")
					.arg(QFileInfo(resolvedPath).fileName())
					.arg(scaled ? " (scaled)" : ""),
				4000);
			addToRecentFiles(resolvedPath);
			threadSafeDeleteLater(watcher);
		});

		watcher->setFuture(future);
		return true;
	}

	if (isRaster) {

		// Load and prepare the raster in a worker thread to avoid blocking the UI.
		struct LoadResult {

			bool ok = false;

			QImage img;

			QSize origSize;

			double wMm = 0.0;

			double hMm = 0.0;

			int dpi = 0;

			QString svgText;

			QString error;

		};

		const auto pathCopy = path;

		const auto gcodeSettingsCopy = lastGcodeSettings_;

		// First, attempt to show a small cached thumbnail
		const int thumbMaxDim = 256;

		const QFileInfo pathFi(path);

		const QString cacheBase = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);

		const QString thumbDir = QDir(cacheBase).filePath("axisglam_thumbs");

		QDir().mkpath(thumbDir);

		const QString keyStr = path + "|" + QString::number(pathFi.lastModified().toMSecsSinceEpoch());

		const QByteArray keyHash = QCryptographicHash::hash(keyStr.toUtf8(), QCryptographicHash::Sha1).toHex();

		const QString thumbPath = QDir(thumbDir).filePath(QStringLiteral("%1.png").arg(QString::fromUtf8(keyHash)));

		QString initialHref;

		if (QFileInfo::exists(thumbPath)) {

			QFile f(thumbPath);

			if (f.open(QIODevice::ReadOnly)) {
				const QByteArray png = f.readAll();

				initialHref = QStringLiteral("data:image/png;base64,") + QString::fromUtf8(png.toBase64());

			}

		}

		if (initialHref.isEmpty()) {

			// Decode a tiny thumbnail synchronously (fast) and cache it.
			QElapsedTimer t; t.start();

			QImageReader thumbReader(path);

			thumbReader.setAutoTransform(true);

			const QSize o = thumbReader.size();

			if (o.isValid()) {

				int w = o.width();

				int h = o.height();

				if (w > thumbMaxDim || h > thumbMaxDim) {

					if (w >= h) {
						const double scale = static_cast<double>(thumbMaxDim) / static_cast<double>(w);

						w = thumbMaxDim;

						h = std::max(1, static_cast<int>(std::ceil(h * scale)));

					} else {
						const double scale = static_cast<double>(thumbMaxDim) / static_cast<double>(h);

						h = thumbMaxDim;

						w = std::max(1, static_cast<int>(std::ceil(w * scale)));

					}

				}

				thumbReader.setScaledSize(QSize(qBound(1, w, thumbMaxDim), qBound(1, h, thumbMaxDim)));

			} else {
				thumbReader.setScaledSize(QSize(thumbMaxDim, thumbMaxDim));
			}

			QImage thumbImg = thumbReader.read();

			if (!thumbImg.isNull()) {

				QByteArray png;

				QBuffer buf(&png);

				buf.open(QIODevice::WriteOnly);

				QImageWriter w(&buf, "PNG");

				if (w.write(thumbImg)) {
					// Save to cache asynchronously
					QFile out(thumbPath);

					if (out.open(QIODevice::WriteOnly)) out.write(png);

					initialHref = QStringLiteral("data:image/png;base64,") + QString::fromUtf8(png.toBase64());

				}

			}

		}

		// If we produced an initial thumbnail href, set an immediate preview using it.
		if (!initialHref.isEmpty()) {

			laserapp::SvgDocument docThumb;

			docThumb.width = QString::number(100.0, 'f', 3);

			docThumb.height = QString::number(100.0, 'f', 3);

			docThumb.viewBox = QString("0 0 %1 %2").arg(docThumb.width, docThumb.height);

			laserapp::SvgLayer layerThumb;

			layerThumb.name = "Image";

			docThumb.layers.push_back(layerThumb);

			laserapp::SvgShape shapeThumb;

			shapeThumb.type = laserapp::SvgShapeType::Image;

			shapeThumb.rect = QRectF(0, 0, 100.0, 100.0);

			shapeThumb.href = initialHref;

			docThumb.shapes.push_back(shapeThumb);

			const QString svgThumb = laserapp::documentToSvg(docThumb);

			editor_->blockSignals(true);

			editor_->setPlainText(svgThumb);

			editor_->blockSignals(false);

			promptFitOnNextPreview_ = true;

			refreshPreview();

		}

		statusBar()->showMessage("Loading image...");

#ifdef QT_DEBUG
		qDebug() << "openFilePath: launching worker for" << pathCopy;
#endif

		auto worker = [pathCopy, gcodeSettingsCopy]() -> LoadResult {

			LoadResult r;

			QImageReader reader(pathCopy);

			reader.setAutoTransform(true);

			const int maxDim = 2048;

			const QSize origSize = reader.size();

			if (origSize.isValid()) {
				int w = origSize.width();

				int h = origSize.height();

				if (w > maxDim || h > maxDim) {

					if (w >= h) {
						const double scale = static_cast<double>(maxDim) / static_cast<double>(w);

						w = maxDim;

						h = std::max(1, static_cast<int>(std::ceil(h * scale)));

					} else {
						const double scale = static_cast<double>(maxDim) / static_cast<double>(h);

						h = maxDim;

						w = std::max(1, static_cast<int>(std::ceil(w * scale)));

					}

				}

				reader.setScaledSize(QSize(qBound(1, w, maxDim), qBound(1, h, maxDim)));

			} else {
				reader.setScaledSize(QSize(maxDim, maxDim));
			}

			QImage img = reader.read();

			if (img.isNull()) {
				r.ok = false;

				r.error = reader.errorString();

				return r;

			}

			// Use image's embedded DPI if available, otherwise default to 96
			int dpi = 96;

			const int dpmX = img.dotsPerMeterX();

			const int dpmY = img.dotsPerMeterY();

			if (dpmX > 0 && dpmY > 0) {
				dpi = std::max(1, static_cast<int>(std::round((dpmX + dpmY) / 2.0 / 39.3701)));
			}

			const double mmPerPixel = 25.4 / static_cast<double>(dpi);

			const double wMm = (origSize.isValid() ? origSize.width() : img.width()) * mmPerPixel;

			const double hMm = (origSize.isValid() ? origSize.height() : img.height()) * mmPerPixel;

			laserapp::SvgDocument doc;

			doc.width = QString::number(wMm, 'f', 3);

			doc.height = QString::number(hMm, 'f', 3);

			doc.viewBox = QString("0 0 %1 %2").arg(QString::number(wMm, 'f', 3), QString::number(hMm, 'f', 3));

			laserapp::SvgLayer layer;

			layer.name = "Image";

			layer.color = Qt::white;

			layer.opType = laserapp::LayerOperationType::Engrave;

			layer.feedRateMmPerMin = gcodeSettingsCopy.feedRateMmPerMin;

			layer.powerS = gcodeSettingsCopy.powerS;

			layer.passes = 1;

			doc.layers.push_back(layer);

			laserapp::SvgShape shape;

			shape.type = laserapp::SvgShapeType::Image;

			shape.layerIndex = 0;

			shape.rect = QRectF(0, 0, wMm, hMm);

			// Convert image to data URI for portability
			QByteArray imgData;
			QBuffer imgBuffer(&imgData);
			imgBuffer.open(QIODevice::WriteOnly);
			if (!img.save(&imgBuffer, "PNG")) {
				r.ok = false;
				r.error = "Failed to encode image to PNG";
				return r;
			}
			const QString base64 = imgData.toBase64();
			shape.href = QString("data:image/png;base64,%1").arg(base64);

			doc.shapes.push_back(shape);

			r.ok = true;

			r.img = std::move(img);

			r.origSize = origSize;

			r.wMm = wMm;

			r.hMm = hMm;

			r.dpi = dpi;

			r.svgText = laserapp::documentToSvg(doc);

			return r;

		};

		QFuture<LoadResult> future = QtConcurrent::run(worker);

		QFutureWatcher<LoadResult> *watcher = new QFutureWatcher<LoadResult>(this);

		connect(watcher, &QFutureWatcher<LoadResult>::finished, this, [this, watcher, path]() {

			const auto result = watcher->future().result();

#ifdef QT_DEBUG
			qDebug() << "watcher: result.ok=" << result.ok;
#endif

			if (!result.ok) {
				QMessageBox::critical(this, "Open Failed", QString("Failed to read image:\n%1\n\n%2").arg(path, result.error));

				threadSafeDeleteLater(watcher);

				return;

			}

			editor_->blockSignals(true);

			editor_->setPlainText(result.svgText);

			editor_->blockSignals(false);

			currentPath_.clear();

			setDirty(true);

			promptFitOnNextPreview_ = true;

			refreshPreview();

			statusBar()->showMessage(QString("Loaded image %1 (%2×%3 px, %4×%5 mm @ %6 DPI)")
				.arg(QFileInfo(path).fileName())
				.arg(result.origSize.isValid() ? result.origSize.width() : result.img.width())
				.arg(result.origSize.isValid() ? result.origSize.height() : result.img.height())
				.arg(QString::number(result.wMm, 'f', 1))
				.arg(QString::number(result.hMm, 'f', 1))
				.arg(result.dpi),
				4000);

			addToRecentFiles(path);

			threadSafeDeleteLater(watcher);

		});

		watcher->setFuture(future);

		return true;

	}

	// For SVG and project files
	if (isSvg) {

		QFile file(resolvedPath);

		if (!file.open(QIODevice::ReadOnly)) {
			QMessageBox::critical(this, "Open Failed", QString("Failed to read file:\n%1").arg(resolvedPath));

			return false;

		}

		const QByteArray bytes = file.readAll();

		// Detect JSON project format (.laserapp files saved as structured projects)
		if ((ext == QStringLiteral("laserapp") || ext == QStringLiteral("axisglam")) && bytes.trimmed().startsWith('{')) {
			auto deserializeResult = laserapp::deserializeProject(bytes);

			if (!deserializeResult.error.isEmpty()) {
				QMessageBox::critical(this, "Open Failed",
					QString("Failed to deserialize project:\n%1").arg(deserializeResult.error));
				return false;
			}

			if (!deserializeResult.doc.has_value()) {
				QMessageBox::critical(this, "Open Failed", "Project file contains no document.");
				return false;
			}

			laserapp::SvgDocument doc = *deserializeResult.doc;
			currentPath_ = resolvedPath;

			// Apply layer visibility/locked states from metadata
			const auto &metadata = deserializeResult.metadata;
			for (int i = 0; i < metadata.layerVisibleStates.size() && i < doc.layers.size(); i++) {
				doc.layers[i].visible = metadata.layerVisibleStates[i];
			}
			for (int i = 0; i < metadata.layerLockedStates.size() && i < doc.layers.size(); i++) {
				doc.layers[i].locked = metadata.layerLockedStates[i];
			}

			// Convert document to SVG text for the editor
			const QString svgText = laserapp::documentToSvg(doc);
			editor_->blockSignals(true);
			editor_->setPlainText(svgText);
			editor_->blockSignals(false);

			setDirty(false);
			promptFitOnNextPreview_ = false;
			// Use the deserialized document directly instead of re-parsing
			// SVG text via refreshPreview(). Re-parsing bakes transforms into
			// geometry which can alter shape sizes/positions.
			showStructuredDoc(doc);

			// Restore viewport and UI state from metadata
			applyProjectMetadataToCurrent(metadata);

			// Keep physical output scale consistent with project document units.
			// Project files authored in AxisGlam are unit-aware (mm/inches), so
			// stale machine-level mmPerSvgUnit values should not leak into reloads.
			if (metadata.documentUnits.compare(QStringLiteral("inches"), Qt::CaseInsensitive) == 0) {
				lastGcodeSettings_.mmPerSvgUnit = 25.4;
			} else {
				lastGcodeSettings_.mmPerSvgUnit = 1.0;
			}

			// If the project contains 3D scene data, create a companion 3D tab
#if !defined(__ANDROID__)
			if (!deserializeResult.scene3dData.isEmpty()) {
				auto scene3dDoc = laserapp::Scene3dDocument::deserialize(deserializeResult.scene3dData);
				if (scene3dDoc.objectCount() > 0) {
					const QString title3d = QFileInfo(resolvedPath).completeBaseName() + QStringLiteral(" (3D)");
					const int idx3d = createNew3dTab(title3d);
					if (idx3d >= 0 && idx3d < projectTabs_.size()) {
						projectTabs_[idx3d].payload = deserializeResult.scene3dData;
						projectTabs_[idx3d].liveScene3dDoc = scene3dDoc;
						projectTabs_[idx3d].liveScene3dSnapshot = deserializeResult.scene3dData;
						scene3dDoc_ = scene3dDoc;
						lastScene3dSnapshot_ = deserializeResult.scene3dData;
						update3dCanvasFromScene();
					}
				}
			}
#endif

			statusBar()->showMessage(QString("Opened %1").arg(QFileInfo(resolvedPath).fileName()), 3000);
			addToRecentFiles(resolvedPath);
			return true;
		}

		// Plain SVG file
		const QString content = QString::fromUtf8(bytes);

		editor_->blockSignals(true);

		editor_->setPlainText(content);

		editor_->blockSignals(false);

		currentPath_ = resolvedPath;

		setDirty(false);

		promptFitOnNextPreview_ = true;

		refreshPreview();

		statusBar()->showMessage(QString("Loaded %1").arg(QFileInfo(resolvedPath).fileName()), 5000);

		addToRecentFiles(resolvedPath);

		return true;

	}

	if (isLightBurn) {
		QFile file(resolvedPath);
		if (!file.open(QIODevice::ReadOnly)) {
			QMessageBox::critical(this, "Open Failed", QString("Failed to open file:\n%1").arg(resolvedPath));
			return false;
		}
		const QByteArray bytes = file.readAll();
		const QString baseDir = QFileInfo(resolvedPath).absoluteDir().absolutePath();
		auto parsed = laserapp::tryParseLightBurnProjectXml(bytes, baseDir, lastGcodeSettings_);
		if (!parsed.doc.has_value()) {
			QMessageBox::critical(this, "Import Failed", parsed.reason.isEmpty() ? "Failed to import LightBurn project." : parsed.reason);
			return false;
		}
		laserapp::SvgDocument doc = *parsed.doc;
		separateImageShapesIntoOwnLayers(doc);
		const bool scaled = maybePromptScaleToFitWorkspace(doc, "Open LightBurn");
		const QString svgText = laserapp::documentToSvg(doc);
		editor_->blockSignals(true);
		editor_->setPlainText(svgText);
		editor_->blockSignals(false);
		currentPath_.clear();
		setDirty(true);
		promptFitOnNextPreview_ = false;
		showStructuredDoc(doc);
		preview_->fitInView(preview_->sceneRect(), Qt::KeepAspectRatio);
		statusBar()->showMessage(QString("Imported %1%2")
			.arg(QFileInfo(resolvedPath).fileName())
			.arg(scaled ? " (scaled)" : ""),
			4000);
		addToRecentFiles(resolvedPath);
		return true;
	}

	if (isHpgl) {
		QFile file(resolvedPath);
		if (!file.open(QIODevice::ReadOnly)) {
			QMessageBox::critical(this, "Open Failed", QString("Failed to open file:\n%1").arg(resolvedPath));
			return false;
		}
		const QByteArray bytes = file.readAll();
		laserapp::HpglImportOptions options;
		options.unitsPerInch = 1016;
		options.flipY = false;
		auto parsed = laserapp::tryParseHpgl(bytes, lastGcodeSettings_, options);
		if (!parsed.doc.has_value()) {
			QMessageBox::critical(this, "Import Failed", parsed.reason.isEmpty() ? "Failed to import HPGL." : parsed.reason);
			return false;
		}
		laserapp::SvgDocument doc = *parsed.doc;
		separateImageShapesIntoOwnLayers(doc);
		const bool scaled = maybePromptScaleToFitWorkspace(doc, "Open HPGL");
		const QString svgText = laserapp::documentToSvg(doc);
		editor_->blockSignals(true);
		editor_->setPlainText(svgText);
		editor_->blockSignals(false);
		currentPath_.clear();
		setDirty(true);
		promptFitOnNextPreview_ = false;
		showStructuredDoc(doc);
		preview_->fitInView(preview_->sceneRect(), Qt::KeepAspectRatio);
		statusBar()->showMessage(QString("Imported %1%2")
			.arg(QFileInfo(resolvedPath).fileName())
			.arg(scaled ? " (scaled)" : ""),
			4000);
		addToRecentFiles(resolvedPath);
		return true;
	}

	if (isXcs) {
		QFile file(resolvedPath);
		if (!file.open(QIODevice::ReadOnly)) {
			QMessageBox::critical(this, "Open Failed", QString("Failed to open file:\n%1").arg(resolvedPath));
			return false;
		}
		const QByteArray bytes = file.readAll();
		const QString baseDir = QFileInfo(resolvedPath).dir().absolutePath();
		const auto parsed = laserapp::tryParseXcsProjectJson(bytes, baseDir, lastGcodeSettings_);
		if (!parsed.doc.has_value()) {
			QMessageBox::critical(this, "XCS Import Failed",
				QString("Failed to parse XCS file:\n%1\n\nReason: %2")
					.arg(resolvedPath, parsed.reason));
			return false;
		}
		laserapp::SvgDocument xcsDoc = parsed.doc.value();
		separateImageShapesIntoOwnLayers(xcsDoc);
		const QString svgText = laserapp::documentToSvg(xcsDoc);
		editor_->blockSignals(true);
		editor_->setPlainText(svgText);
		editor_->blockSignals(false);
		currentPath_.clear();
		setDirty(true);
		promptFitOnNextPreview_ = false;
		showStructuredDoc(xcsDoc);
		preview_->fitInView(preview_->sceneRect(), Qt::KeepAspectRatio);
		statusBar()->showMessage(QString("Imported %1")
			.arg(QFileInfo(resolvedPath).fileName()),
			4000);
		addToRecentFiles(resolvedPath);
		return true;
	}

	if (isDxf) {
		QSettings settings;
		bool flipY = settings.value("Import/DXF/flipY", true).toBool();

		{
			QMessageBox mb(this);
			mb.setIcon(QMessageBox::Question);
			mb.setWindowTitle("Open DXF");
			mb.setText("DXF import options:");
			auto *cb = new QCheckBox("Flip Y (DXF Y-up)");
			cb->setChecked(flipY);
			mb.setCheckBox(cb);
			mb.setStandardButtons(QMessageBox::Ok | QMessageBox::Cancel);
			mb.setDefaultButton(QMessageBox::Ok);
			if (mb.exec() != QMessageBox::Ok) {
				return false;
			}
			flipY = cb->isChecked();
			settings.setValue("Import/DXF/flipY", flipY);
		}

		QFile file(resolvedPath);
		if (!file.open(QIODevice::ReadOnly)) {
			QMessageBox::critical(this, "Open Failed", QString("Failed to open file:\n%1").arg(resolvedPath));
			return false;
		}
		const QByteArray bytes = file.readAll();

		laserapp::DxfImportOptions options;
		options.flipY = flipY;
		auto parsed = laserapp::tryParseDxfAscii(bytes, lastGcodeSettings_, options);
		if (!parsed.doc.has_value()) {
			QMessageBox::critical(this, "Import Failed", parsed.reason.isEmpty() ? "Failed to import DXF." : parsed.reason);
			return false;
		}

		laserapp::SvgDocument doc = *parsed.doc;

		// Bake all shape transforms and the auto-scale directly into path
		// coordinates.  The DXF parser sets a Y-flip transform whose
		// composition with translate doesn't match the Translate*Transform
		// order used by shapeToScenePath, so we flatten everything here.
		{
			// Helper: correct scene-space transform for a shape.
			// SvgShape semantics: scene(p) = transform.map(p) + translate
			auto sceneTransform = [](const laserapp::SvgShape &s) {
				QTransform m = s.transform;
				m.setMatrix(m.m11(), m.m12(), m.m13(),
							m.m21(), m.m22(), m.m23(),
							s.translate.x(), s.translate.y(), m.m33());
				return m;
			};

			// 1. Compute correct bounds.
			QRectF b;
			for (const auto &shape : doc.shapes) {
				if (shape.type != laserapp::SvgShapeType::Path) continue;
				const QRectF r = sceneTransform(shape).mapRect(
					shape.path.boundingRect());
				if (!r.isValid()) continue;
				b = b.isNull() ? r : b.united(r);
			}

			// 2. Build the auto-scale transform that maps bounds → workspace.
			// Qt convention: (A * B).map(p) = B(A(p)), so A is applied first.
			const QRectF work = workAreaRect();
			QTransform scaleT; // identity = no additional scaling
			if (b.isValid() && !b.isEmpty() && !work.isEmpty()) {
				const QRectF target = work.adjusted(
					kWorkAreaMarginMm, kWorkAreaMarginMm,
					-kWorkAreaMarginMm, -kWorkAreaMarginMm);
				const qreal s = qMin(target.width() / b.width(),
									 target.height() / b.height());
				// translate first, then scale: (T * S).map(p) = S(T(p)) = s*(p - origin)
				scaleT = QTransform::fromTranslate(-b.left(), -b.top());
				scaleT = scaleT * QTransform::fromScale(s, s);
				const QRectF b2 = scaleT.mapRect(b);
				const QPointF delta = target.center() - b2.center();
				// then translate to center: map(p) = s*(p - origin) + delta
				scaleT = scaleT * QTransform::fromTranslate(delta.x(), delta.y());

				doc.width  = QString::number(work.width(), 'f', 3);
				doc.height = QString::number(work.height(), 'f', 3);
				doc.viewBox = QString("0 0 %1 %2")
					.arg(QString::number(work.width(), 'f', 3),
						 QString::number(work.height(), 'f', 3));
			}

			// 3. Bake each shape's transform + translate + scaleT directly
			//    into its path data and reset transform/translate to identity.
			//    finalT.map(p) = scaleT(scene(p))
			//    In Qt: (scene * scaleT).map(p) = scaleT(scene(p))
			for (auto &shape : doc.shapes) {
				if (shape.type != laserapp::SvgShapeType::Path) continue;
				const QTransform finalT = sceneTransform(shape) * scaleT;
				shape.path = finalT.map(shape.path);
				shape.transform = QTransform(); // identity
				shape.translate = QPointF(0, 0);
			}
		}

		const QString svgText = laserapp::documentToSvg(doc);

		editor_->blockSignals(true);
		editor_->setPlainText(svgText);
		editor_->blockSignals(false);

		currentPath_.clear();
		setDirty(true);
		promptFitOnNextPreview_ = false;
		showStructuredDoc(doc);
		preview_->fitInView(preview_->sceneRect(), Qt::KeepAspectRatio);

		statusBar()->showMessage(QString("Imported %1 (scaled to workspace)")
			.arg(QFileInfo(resolvedPath).fileName()),
			4000);
		addToRecentFiles(resolvedPath);
		return true;
	}

	QMessageBox::warning(this, "Unsupported Format", QString("File format not supported:\n%1").arg(path));

	return false;

}

// ============================================================
// FILE SAVE OPERATIONS
// ============================================================

bool MainWindow::save() {

	if (!LicenseManager::instance().isLicensed() && !LicenseManager::instance().isTrialActive()) {
		QMessageBox::warning(this, QStringLiteral("License Required"),
			QStringLiteral("Saving requires a valid license. Please activate your license or start a trial."));
		return false;
	}

	if (currentPath_.isEmpty()) {
		return saveAs();
	}

	QSaveFile file(currentPath_);

	if (!file.open(QIODevice::WriteOnly)) {
		QMessageBox::critical(this, "Save Failed", QString("Failed to write file:\n%1").arg(currentPath_));

		return false;

	}

	QByteArray bytes;

	const QString ext = QFileInfo(currentPath_).suffix().trimmed().toLower();

	if (ext == "laserapp" || ext == "axisglam") {

		// Save as enhanced project format with metadata
		if (structuredDoc_.has_value()) {

			laserapp::SvgDocument doc = *structuredDoc_;

			if (doc.width.isEmpty() || doc.height.isEmpty()) {

				const QRectF wa = preview_ ? preview_->workAreaRect() : workAreaRect();

				if (doc.width.isEmpty()) doc.width = QString::number(wa.width(), 'g', 12) + "mm";

				if (doc.height.isEmpty()) doc.height = QString::number(wa.height(), 'g', 12) + "mm";

				if (doc.viewBox.isEmpty()) {
					doc.viewBox = QString("0 0 %1 %2")
						.arg(QString::number(wa.width(), 'g', 12))
						.arg(QString::number(wa.height(), 'g', 12));
				}

			}

			// Create metadata from current state
			laserapp::ProjectMetadata metadata = laserapp::createDefaultMetadata();

			metadata.documentUnits = (documentUnits_ == DocumentUnits::Inches) ? "inches" : "mm";

			metadata.activeLayerIndex = activeLayerIndex_;

			metadata.showPropertiesPanel = showPropertiesPanel_;

			if (preview_) {

				metadata.viewportCenter = preview_->mapToScene(preview_->viewport()->rect().center());

				metadata.viewportScale = preview_->transform().m11();

				metadata.selectedShapeIndices = preview_->selectedShapeIndices();

				// Capture all tool and grid settings
				metadata.activeTool = static_cast<int>(preview_->tool());

				metadata.snapToObjectsEnabled = preview_->isSnapToObjectsEnabled();

				metadata.snapDistanceMm = preview_->snapDistanceMm();

				metadata.snapDiagnosticsEnabled = preview_->isSnapDiagnosticsEnabled();

				metadata.gridEnabled = preview_->isGridEnabled();

				metadata.gridStepMm = preview_->gridStep();

				metadata.gridStyle = preview_->gridStyle();

				metadata.gridOpacity = preview_->gridOpacity();

				metadata.gridGlowIntensity = preview_->gridGlowIntensity();

				metadata.gridColor = preview_->gridColor();

				metadata.kerfPreviewEnabled = preview_->isKerfPreviewEnabled();

				metadata.pathOrderVisible = preview_->isPathOrderVisible();

				metadata.externalPreviewsVisible = preview_->externalPreviewsVisible();

				metadata.fullPixmapOnDemand = preview_->fullPixmapOnDemand();

				// Tool settings
				metadata.toolStrokeWidthMm = preview_->newShapeStrokeWidthMm();

				metadata.toolPencilPointSpacingMm = preview_->pencilPointSpacingMm();

				metadata.toolPencilSimplifyMm = preview_->pencilSimplifyMm();

				metadata.toolPencilCloseDistanceMm = preview_->pencilAutoCloseDistanceMm();

				metadata.toolTextFontSize = preview_->defaultTextSize();

			}

			// Capture layer visibility and locked states
			for (const auto &layer : doc.layers) {
				metadata.layerVisibleStates.append(layer.visible);

				metadata.layerLockedStates.append(layer.locked);

			}

			// Capture dock visibility
			if (layersDock_) metadata.layersDockVisible = layersDock_->isVisible();

			if (operationsDock_) metadata.operationsDockVisible = operationsDock_->isVisible();

			// Gather optional 3D scene data from companion 3D tab
			QByteArray scene3dData;
#if !defined(__ANDROID__)
			if (scene3dDoc_.has_value() && scene3dDoc_->objectCount() > 0) {
				scene3dData = scene3dDoc_->serialize();
			} else {
				// Check if any 3D tab has scene data
				for (const auto &tab : projectTabs_) {
					if (tab.tabType == TabType::Design3D && tab.liveScene3dDoc.has_value()
						&& tab.liveScene3dDoc->objectCount() > 0) {
						scene3dData = tab.liveScene3dDoc->serialize();
						break;
					}
				}
			}
#endif

			bytes = laserapp::serializeProject(doc, metadata, scene3dData);

		} else {
			// Fallback: save as plain SVG if not structured
			bytes = editor_->toPlainText().toUtf8();

		}

	} else {
		// Save as plain SVG for .svg extension
		if (structuredDoc_.has_value()) {

			laserapp::SvgDocument doc = *structuredDoc_;

			if (doc.width.isEmpty() || doc.height.isEmpty()) {

				const QRectF wa = preview_ ? preview_->workAreaRect() : workAreaRect();

				if (doc.width.isEmpty()) doc.width = QString::number(wa.width(), 'g', 12) + "mm";

				if (doc.height.isEmpty()) doc.height = QString::number(wa.height(), 'g', 12) + "mm";

				if (doc.viewBox.isEmpty()) {
					doc.viewBox = QString("0 0 %1 %2")
						.arg(QString::number(wa.width(), 'g', 12))
						.arg(QString::number(wa.height(), 'g', 12));
				}

			}

			bytes = laserapp::documentToSvg(doc).toUtf8();

		} else {
			bytes = editor_->toPlainText().toUtf8();
		}

	}

	if (bytes.isEmpty()) {
		file.cancelWriting();

		QMessageBox::critical(this, "Save Failed", "Document is empty.");

		return false;

	}

	if (file.write(bytes) != bytes.size()) {
		file.cancelWriting();

		QMessageBox::critical(this, "Save Failed", "Failed while writing the file. Check disk space and permissions.");

		return false;

	}

	if (!file.commit()) {
		file.cancelWriting();

		QMessageBox::critical(this, "Save Failed", "Failed to finalize the save. The file may be locked.");

		return false;

	}

	setDirty(false);

	const QString fileName = QFileInfo(currentPath_).fileName();

	const QString fileSize = QString::number(bytes.size() / 1024.0, 'f', 1);

	statusBar()->showMessage(QString("Saved %1 (%2 KB)").arg(fileName, fileSize), 3000);

	addToRecentFiles(currentPath_);

	return true;

}

bool MainWindow::saveAs() {

	if (!LicenseManager::instance().isLicensed() && !LicenseManager::instance().isTrialActive()) {
		QMessageBox::warning(this, QStringLiteral("License Required"),
			QStringLiteral("Saving requires a valid license. Please activate your license or start a trial."));
		return false;
	}

	QString suggested = currentPath_;

	if (suggested.trimmed().isEmpty()) {
		suggested = QStringLiteral("drawing.axisglam");
	}

	QString selectedFilter;

	QString path = QFileDialog::getSaveFileName(
		this,
		"Save Project As",
		suggested,
		"AxisGlam Project (*.axisglam *.laserapp);;SVG Files (*.svg);;All Files (*.*)",
		&selectedFilter);

	if (path.isEmpty()) {
		return false;
	}

	if (QFileInfo(path).suffix().trimmed().isEmpty()) {
		path += QStringLiteral(".axisglam");
	}

	currentPath_ = path;

	return save();

}

void MainWindow::saveProjectToCloud() {

	if (!LicenseManager::instance().isLicensed() && !LicenseManager::instance().isTrialActive()) {
		QMessageBox::warning(this, QStringLiteral("License Required"),
			QStringLiteral("Cloud save requires a valid license. Please activate your license or start a trial."));
		return;
	}

	if (!structuredDoc_.has_value()) {
		QMessageBox::warning(this, QStringLiteral("Cloud Save"),
			QStringLiteral("Cloud save requires a structured project document."));
		return;
	}

	laserapp::SvgDocument doc = *structuredDoc_;
	if (doc.width.isEmpty() || doc.height.isEmpty()) {
		const QRectF wa = preview_ ? preview_->workAreaRect() : workAreaRect();
		if (doc.width.isEmpty()) doc.width = QString::number(wa.width(), 'g', 12) + QStringLiteral("mm");
		if (doc.height.isEmpty()) doc.height = QString::number(wa.height(), 'g', 12) + QStringLiteral("mm");
		if (doc.viewBox.isEmpty()) {
			doc.viewBox = QStringLiteral("0 0 %1 %2")
				.arg(QString::number(wa.width(), 'g', 12))
				.arg(QString::number(wa.height(), 'g', 12));
		}
	}

	laserapp::ProjectMetadata metadata = buildProjectMetadataForCurrent(doc);

	QByteArray scene3dData;
#if !defined(__ANDROID__)
	if (scene3dDoc_.has_value() && scene3dDoc_->objectCount() > 0) {
		scene3dData = scene3dDoc_->serialize();
	} else {
		for (const auto &tab : projectTabs_) {
			if (tab.tabType == TabType::Design3D && tab.liveScene3dDoc.has_value()
				&& tab.liveScene3dDoc->objectCount() > 0) {
				scene3dData = tab.liveScene3dDoc->serialize();
				break;
			}
		}
	}
#endif

	const QByteArray bytes = laserapp::serializeProject(doc, metadata, scene3dData);
	if (bytes.isEmpty()) {
		QMessageBox::critical(this, QStringLiteral("Cloud Save Failed"),
			QStringLiteral("Project data is empty and cannot be uploaded."));
		return;
	}

	QString defaultName = QFileInfo(currentPath_).completeBaseName();
	if (defaultName.trimmed().isEmpty()) {
		defaultName = QStringLiteral("project-%1").arg(QDateTime::currentDateTimeUtc().toString(QStringLiteral("yyyyMMdd-HHmmss")));
	}

	bool ok = false;
	const QString projectName = QInputDialog::getText(
		this,
		QStringLiteral("Save Project to Cloud"),
		QStringLiteral("Project name:"),
		QLineEdit::Normal,
		defaultName,
		&ok).trimmed();

	if (!ok || projectName.isEmpty()) {
		return;
	}

	statusBar()->showMessage(QStringLiteral("Saving project to cloud..."), 2000);
	QString error;
	if (!laserapp::cloud_ai::saveProject(projectName, bytes, &error)) {
		QMessageBox::critical(this, QStringLiteral("Cloud Save Failed"),
			error.isEmpty() ? QStringLiteral("Failed to save project to cloud.") : error);
		return;
	}

	statusBar()->showMessage(QStringLiteral("Saved '%1' to cloud.").arg(projectName), 4000);
}

void MainWindow::openProjectFromCloud() {

	statusBar()->showMessage(QStringLiteral("Fetching cloud projects..."), 1500);
	const auto listResult = laserapp::cloud_ai::listProjects();
	if (!listResult.error.isEmpty()) {
		QMessageBox::critical(this, QStringLiteral("Cloud Open Failed"), listResult.error);
		return;
	}

	if (listResult.projects.isEmpty()) {
		QMessageBox::information(this, QStringLiteral("Cloud Projects"),
			QStringLiteral("No cloud projects found for this account."));
		return;
	}

	QStringList labels;
	labels.reserve(listResult.projects.size());
	for (const auto &p : listResult.projects) {
		const QString sizeText = p.bytes > 0 ? QStringLiteral(" (%1 KB)").arg(QString::number(double(p.bytes) / 1024.0, 'f', 1)) : QString();
		labels.push_back(p.name + sizeText);
	}

	bool ok = false;
	const QString chosen = QInputDialog::getItem(
		this,
		QStringLiteral("Open Project from Cloud"),
		QStringLiteral("Select a project:"),
		labels,
		0,
		false,
		&ok);

	if (!ok || chosen.isEmpty()) {
		return;
	}

	int selectedIndex = labels.indexOf(chosen);
	if (selectedIndex < 0 || selectedIndex >= listResult.projects.size()) {
		selectedIndex = 0;
	}

	const auto &selected = listResult.projects[selectedIndex];
	const auto loadResult = laserapp::cloud_ai::loadProject(selected.projectId);
	if (!loadResult.error.isEmpty()) {
		QMessageBox::critical(this, QStringLiteral("Cloud Open Failed"), loadResult.error);
		return;
	}

	if (!loadResult.data.trimmed().startsWith('{')) {
		QMessageBox::critical(this, QStringLiteral("Cloud Open Failed"),
			QStringLiteral("Cloud project data is not a valid AxisGlam project."));
		return;
	}

	auto deserializeResult = laserapp::deserializeProject(loadResult.data);
	if (!deserializeResult.error.isEmpty()) {
		QMessageBox::critical(this, QStringLiteral("Cloud Open Failed"),
			QStringLiteral("Failed to deserialize cloud project:\n%1").arg(deserializeResult.error));
		return;
	}

	if (!deserializeResult.doc.has_value()) {
		QMessageBox::critical(this, QStringLiteral("Cloud Open Failed"),
			QStringLiteral("Cloud project contains no document data."));
		return;
	}

	laserapp::SvgDocument doc = *deserializeResult.doc;
	currentPath_.clear();

	const auto &metadata = deserializeResult.metadata;
	for (int i = 0; i < metadata.layerVisibleStates.size() && i < doc.layers.size(); i++) {
		doc.layers[i].visible = metadata.layerVisibleStates[i];
	}
	for (int i = 0; i < metadata.layerLockedStates.size() && i < doc.layers.size(); i++) {
		doc.layers[i].locked = metadata.layerLockedStates[i];
	}

	const QString svgText = laserapp::documentToSvg(doc);
	editor_->blockSignals(true);
	editor_->setPlainText(svgText);
	editor_->blockSignals(false);

	setDirty(false);
	promptFitOnNextPreview_ = false;
	showStructuredDoc(doc);
	applyProjectMetadataToCurrent(metadata);

	if (metadata.documentUnits.compare(QStringLiteral("inches"), Qt::CaseInsensitive) == 0) {
		lastGcodeSettings_.mmPerSvgUnit = 25.4;
	} else {
		lastGcodeSettings_.mmPerSvgUnit = 1.0;
	}

#if !defined(__ANDROID__)
	if (!deserializeResult.scene3dData.isEmpty()) {
		auto scene3dDoc = laserapp::Scene3dDocument::deserialize(deserializeResult.scene3dData);
		if (scene3dDoc.objectCount() > 0) {
			const QString title3d = selected.name + QStringLiteral(" (3D)");
			const int idx3d = createNew3dTab(title3d);
			if (idx3d >= 0 && idx3d < projectTabs_.size()) {
				projectTabs_[idx3d].payload = deserializeResult.scene3dData;
				projectTabs_[idx3d].liveScene3dDoc = scene3dDoc;
				projectTabs_[idx3d].liveScene3dSnapshot = deserializeResult.scene3dData;
				scene3dDoc_ = scene3dDoc;
				lastScene3dSnapshot_ = deserializeResult.scene3dData;
				update3dCanvasFromScene();
			}
		}
	}
#endif

	syncCurrentTabInfo();
	updateWindowTitleFromTab();
	statusBar()->showMessage(QStringLiteral("Opened cloud project '%1'.").arg(selected.name), 4000);
}

void MainWindow::renameProjectInCloud() {

	const auto listResult = laserapp::cloud_ai::listProjects();
	if (!listResult.error.isEmpty()) {
		QMessageBox::critical(this, QStringLiteral("Rename Cloud Project"), listResult.error);
		return;
	}

	if (listResult.projects.isEmpty()) {
		QMessageBox::information(this, QStringLiteral("Rename Cloud Project"),
			QStringLiteral("No cloud projects found for this account."));
		return;
	}

	QStringList names;
	names.reserve(listResult.projects.size());
	for (const auto &p : listResult.projects) {
		names.push_back(p.name);
	}

	bool ok = false;
	const QString chosen = QInputDialog::getItem(
		this,
		QStringLiteral("Rename Cloud Project"),
		QStringLiteral("Select a project to rename:"),
		names,
		0,
		false,
		&ok);

	if (!ok || chosen.isEmpty()) {
		return;
	}

	const int idx = names.indexOf(chosen);
	if (idx < 0 || idx >= listResult.projects.size()) {
		return;
	}

	const auto &selected = listResult.projects[idx];
	const QString newName = QInputDialog::getText(
		this,
		QStringLiteral("Rename Cloud Project"),
		QStringLiteral("New project name:"),
		QLineEdit::Normal,
		selected.name,
		&ok).trimmed();

	if (!ok || newName.isEmpty()) {
		return;
	}

	QString error;
	if (!laserapp::cloud_ai::renameProject(selected.projectId, newName, &error)) {
		const bool nameConflict = error.contains(QStringLiteral("already exists"), Qt::CaseInsensitive);
		if (nameConflict) {
			const QString suggested = QStringLiteral("%1-%2")
				.arg(newName)
				.arg(QDateTime::currentDateTimeUtc().toString(QStringLiteral("yyyyMMdd-HHmmss")));
			if (QMessageBox::question(
					this,
					QStringLiteral("Rename Cloud Project"),
					QStringLiteral("A project with that name already exists. Try '%1' instead?").arg(suggested),
					QMessageBox::Yes | QMessageBox::No,
					QMessageBox::Yes) == QMessageBox::Yes) {
				if (!laserapp::cloud_ai::renameProject(selected.projectId, suggested, &error)) {
					QMessageBox::critical(this, QStringLiteral("Rename Cloud Project"),
						error.isEmpty() ? QStringLiteral("Failed to rename cloud project.") : error);
					return;
				}
				statusBar()->showMessage(QStringLiteral("Renamed cloud project to '%1'.").arg(suggested), 4000);
				return;
			}
		}

		QMessageBox::critical(this, QStringLiteral("Rename Cloud Project"),
			error.isEmpty() ? QStringLiteral("Failed to rename cloud project.") : error);
		return;
	}

	statusBar()->showMessage(QStringLiteral("Renamed cloud project to '%1'.").arg(newName), 4000);
}

void MainWindow::duplicateProjectInCloud() {

	const auto listResult = laserapp::cloud_ai::listProjects();
	if (!listResult.error.isEmpty()) {
		QMessageBox::critical(this, QStringLiteral("Duplicate Cloud Project"), listResult.error);
		return;
	}

	if (listResult.projects.isEmpty()) {
		QMessageBox::information(this, QStringLiteral("Duplicate Cloud Project"),
			QStringLiteral("No cloud projects found for this account."));
		return;
	}

	QStringList names;
	names.reserve(listResult.projects.size());
	for (const auto &p : listResult.projects) {
		names.push_back(p.name);
	}

	bool ok = false;
	const QString chosen = QInputDialog::getItem(
		this,
		QStringLiteral("Duplicate Cloud Project"),
		QStringLiteral("Select a project to duplicate:"),
		names,
		0,
		false,
		&ok);

	if (!ok || chosen.isEmpty()) {
		return;
	}

	const int idx = names.indexOf(chosen);
	if (idx < 0 || idx >= listResult.projects.size()) {
		return;
	}

	const auto &selected = listResult.projects[idx];
	const QString defaultName = selected.name + QStringLiteral("-copy");
	const QString newName = QInputDialog::getText(
		this,
		QStringLiteral("Duplicate Cloud Project"),
		QStringLiteral("Duplicate project name:"),
		QLineEdit::Normal,
		defaultName,
		&ok).trimmed();

	if (!ok || newName.isEmpty()) {
		return;
	}

	QString error;
	if (!laserapp::cloud_ai::duplicateProject(selected.projectId, newName, &error)) {
		const bool nameConflict = error.contains(QStringLiteral("already exists"), Qt::CaseInsensitive);
		if (nameConflict) {
			const QString suggested = QStringLiteral("%1-%2")
				.arg(newName)
				.arg(QDateTime::currentDateTimeUtc().toString(QStringLiteral("yyyyMMdd-HHmmss")));
			if (QMessageBox::question(
					this,
					QStringLiteral("Duplicate Cloud Project"),
					QStringLiteral("A project with that name already exists. Create '%1' instead?").arg(suggested),
					QMessageBox::Yes | QMessageBox::No,
					QMessageBox::Yes) == QMessageBox::Yes) {
				if (!laserapp::cloud_ai::duplicateProject(selected.projectId, suggested, &error)) {
					QMessageBox::critical(this, QStringLiteral("Duplicate Cloud Project"),
						error.isEmpty() ? QStringLiteral("Failed to duplicate cloud project.") : error);
					return;
				}
				statusBar()->showMessage(QStringLiteral("Duplicated cloud project as '%1'.").arg(suggested), 4000);
				return;
			}
		}

		QMessageBox::critical(this, QStringLiteral("Duplicate Cloud Project"),
			error.isEmpty() ? QStringLiteral("Failed to duplicate cloud project.") : error);
		return;
	}

	statusBar()->showMessage(QStringLiteral("Duplicated cloud project as '%1'.").arg(newName), 4000);
}

void MainWindow::deleteProjectFromCloud() {

	const auto listResult = laserapp::cloud_ai::listProjects();
	if (!listResult.error.isEmpty()) {
		QMessageBox::critical(this, QStringLiteral("Delete Cloud Project"), listResult.error);
		return;
	}

	if (listResult.projects.isEmpty()) {
		QMessageBox::information(this, QStringLiteral("Delete Cloud Project"),
			QStringLiteral("No cloud projects found for this account."));
		return;
	}

	QStringList names;
	names.reserve(listResult.projects.size());
	for (const auto &p : listResult.projects) {
		names.push_back(p.name);
	}

	bool ok = false;
	const QString chosen = QInputDialog::getItem(
		this,
		QStringLiteral("Delete Cloud Project"),
		QStringLiteral("Select a project to delete:"),
		names,
		0,
		false,
		&ok);

	if (!ok || chosen.isEmpty()) {
		return;
	}

	const int idx = names.indexOf(chosen);
	if (idx < 0 || idx >= listResult.projects.size()) {
		return;
	}

	const auto &selected = listResult.projects[idx];
	if (QMessageBox::question(
			this,
			QStringLiteral("Delete Cloud Project"),
			QStringLiteral("Delete cloud project '%1'? This cannot be undone.").arg(selected.name),
			QMessageBox::Yes | QMessageBox::No,
			QMessageBox::No) != QMessageBox::Yes) {
		return;
	}

	QString error;
	if (!laserapp::cloud_ai::deleteProject(selected.projectId, &error)) {
		QMessageBox::critical(this, QStringLiteral("Delete Cloud Project"),
			error.isEmpty() ? QStringLiteral("Failed to delete cloud project.") : error);
		return;
	}

	statusBar()->showMessage(QStringLiteral("Deleted cloud project '%1'.").arg(selected.name), 4000);
}

// ============================================================
// RECENT FILES MANAGEMENT
// ============================================================

QStringList MainWindow::loadRecentFiles() {

	QSettings s("AxisGlam", "AxisGlam");

	return s.value("recentFiles", QStringList()).toStringList();

}

void MainWindow::saveRecentFiles(const QStringList &files) {

	QSettings s("AxisGlam", "AxisGlam");

	s.setValue("recentFiles", files);

}

void MainWindow::addToRecentFiles(const QString &path) {

	if (path.isEmpty()) return;

	QStringList recent = loadRecentFiles();

	// Remove duplicates (case-insensitive on Windows)
	recent.removeAll(path);

	for (int i = recent.size() - 1; i >= 0; --i) {

		if (QFileInfo(recent[i]).absoluteFilePath().compare(
			QFileInfo(path).absoluteFilePath(), Qt::CaseInsensitive) == 0) {
			recent.removeAt(i);
		}

	}

	recent.prepend(path);

	while (recent.size() > kMaxRecentFiles) {
		recent.removeLast();
	}

	saveRecentFiles(recent);

}

void MainWindow::updateRecentFilesMenu() {

	if (!recentFilesMenu_) return;

	recentFilesMenu_->clear();

	QStringList recent = loadRecentFiles();

	if (recent.isEmpty()) {

		auto *emptyAction = recentFilesMenu_->addAction("(No recent files)");

		emptyAction->setEnabled(false);

		return;

	}

	for (int i = 0; i < recent.size(); ++i) {

		const QString &path = recent[i];

		QFileInfo fileInfo(path);

		const QString fileName = fileInfo.fileName();

		const QString modified = fileInfo.exists()
			? fileInfo.lastModified().toString("MMM dd, yyyy")
			: "(missing)";

		const QString display = QString("&%1  %2").arg(i + 1).arg(fileName);

		auto *action = recentFilesMenu_->addAction(display);

		action->setToolTip(QString("%1\n%2").arg(path, modified));

		if (!fileInfo.exists()) action->setEnabled(false);

		connect(action, &QAction::triggered, this, [this, path]() {
			openRecentFile(path);
		});

	}

	recentFilesMenu_->addSeparator();

	auto *clearAction = recentFilesMenu_->addAction("Clear Recent Files");

	connect(clearAction, &QAction::triggered, this, [this]() {
		saveRecentFiles({});

		statusBar()->showMessage("Recent files cleared.", 2000);

	});

}

void MainWindow::openRecentFile(const QString &path) {

	if (!QFileInfo::exists(path)) {
		QMessageBox::warning(this, "File Not Found",
			QString("The file no longer exists:\n%1").arg(path));

		// Remove from recent files
		QStringList recent = loadRecentFiles();

		recent.removeAll(path);

		saveRecentFiles(recent);

		return;

	}

	openFileInNewTab(path);

}

// ============================================================
// SVG IMPORT/EXPORT OPERATIONS
// ============================================================

void MainWindow::importSvgIntoNewLayer() {

	if (!structuredDoc_.has_value()) {
		statusBar()->showMessage("Import requires structured edit (simple SVG).", 5000);

		return;

	}

	const QString path = QFileDialog::getOpenFileName(
		this,
		"Import Into New Layer",
		QFileInfo(currentPath_).absolutePath(),
		"Supported Files (*.svg *.dxf *.xcs *.lbrn *.lbrn2 *.plt *.hpgl *.pdf *.ai *.eps *.png *.jpg *.jpeg *.bmp);;Vector Files (*.svg *.dxf *.xcs *.lbrn *.lbrn2 *.plt *.hpgl *.pdf *.ai *.eps);;Image Files (*.png *.jpg *.jpeg *.bmp);;SVG Files (*.svg);;DXF Files (*.dxf);;XCS Files (*.xcs);;LightBurn Files (*.lbrn *.lbrn2);;HPGL/PLT Files (*.plt *.hpgl);;PDF/AI/EPS Files (*.pdf *.ai *.eps);;All Files (*.*)");

	if (path.isEmpty()) {
		return;
	}

	QFile f(path);

	if (!f.open(QIODevice::ReadOnly)) {
		QMessageBox::critical(this, "Import Failed", QString("Failed to read file:\n%1").arg(path));

		return;

	}

	const QByteArray fileBytes = f.readAll();

	const QString ext = QFileInfo(path).suffix().trimmed().toLower();

	// --- Raster image import path ---
	if (ext == "png" || ext == "jpg" || ext == "jpeg" || ext == "bmp") {
		importImageAtPath(path);
		return;
	}

	// --- PDF/AI/EPS import path ---
	if (ext == "pdf" || ext == "ai" || ext == "eps") {
		laserapp::ParseResult parsed;
		QString formatName;
		if (ext == "pdf") {
			laserapp::PdfImportOptions pdfOpts;
			pdfOpts.unitScale = 25.4 / 72.0;
			parsed = laserapp::tryParsePdfDocument(fileBytes, lastGcodeSettings_, pdfOpts);
			formatName = QStringLiteral("PDF");
		} else if (ext == "ai") {
			laserapp::AiImportOptions aiOpts;
			parsed = laserapp::tryParseAiDocument(fileBytes, lastGcodeSettings_, aiOpts);
			formatName = QStringLiteral("AI");
		} else {
			laserapp::AiImportOptions epsOpts;
			parsed = laserapp::tryParseEpsDocument(fileBytes, lastGcodeSettings_, epsOpts);
			formatName = QStringLiteral("EPS");
		}

		if (!parsed.doc.has_value()) {
			QMessageBox::critical(this, "Import Failed",
				parsed.reason.isEmpty()
					? QString("Failed to import %1 file.").arg(formatName)
					: parsed.reason);
			return;
		}

		laserapp::SvgDocument after = *structuredDoc_;
		const int existingLayerCount = after.layers.size();
		const auto &importDoc = *parsed.doc;

		if (importDoc.layers.isEmpty()) {
			laserapp::SvgLayer newLayer;
			newLayer.name = uniqueLayerName(QFileInfo(path).completeBaseName());
			newLayer.color = nextLayerColor(after.layers.size());
			after.layers.push_back(newLayer);
		} else {
			for (const auto &importLayer : importDoc.layers) {
				laserapp::SvgLayer newLayer = importLayer;
				newLayer.name = uniqueLayerName(importLayer.name.isEmpty()
					? QFileInfo(path).completeBaseName() : importLayer.name);
				after.layers.push_back(newLayer);
			}
		}

		QVector<int> newIndices;
		newIndices.reserve(importDoc.shapes.size());
		for (auto shape : importDoc.shapes) {
			if (importDoc.layers.isEmpty()) {
				shape.layerIndex = existingLayerCount;
			} else {
				const int li = std::clamp(shape.layerIndex, 0, int(importDoc.layers.size()) - 1);
				shape.layerIndex = existingLayerCount + li;
			}
			newIndices.push_back(after.shapes.size());
			after.shapes.push_back(std::move(shape));
		}

		pendingReselectIndices_ = newIndices;
		separateImageShapesIntoOwnLayers(after);
		undoStack_.push(new ReplaceDocumentCommand(this,
			QString("Import %1 Into New Layer").arg(formatName), *structuredDoc_, after));
		setDirty(true);
		statusBar()->showMessage(QString("Imported %1: %2 (%3 shapes)")
			.arg(formatName, QFileInfo(path).fileName())
			.arg(importDoc.shapes.size()), 5000);
		return;
	}

	// --- DXF import path ---
	if (ext == "dxf") {
		QSettings settings;
		bool flipY = settings.value("Import/DXF/flipY", true).toBool();
		{
			QMessageBox mb(this);
			mb.setIcon(QMessageBox::Question);
			mb.setWindowTitle("Import DXF");
			mb.setText("DXF import options:");
			auto *cb = new QCheckBox("Flip Y (DXF Y-up)");
			cb->setChecked(flipY);
			mb.setCheckBox(cb);
			mb.setStandardButtons(QMessageBox::Ok | QMessageBox::Cancel);
			mb.setDefaultButton(QMessageBox::Ok);
			if (mb.exec() != QMessageBox::Ok) return;
			flipY = cb->isChecked();
			settings.setValue("Import/DXF/flipY", flipY);
		}

		laserapp::DxfImportOptions options;
		options.flipY = flipY;
		auto parsed = laserapp::tryParseDxfAscii(fileBytes, lastGcodeSettings_, options);
		if (!parsed.doc.has_value()) {
			QMessageBox::critical(this, "Import Failed",
				parsed.reason.isEmpty() ? "Failed to import DXF." : parsed.reason);
			return;
		}

		// Merge DXF shapes into current document
		laserapp::SvgDocument after = *structuredDoc_;
		const int existingLayerCount = after.layers.size();
		const auto &importDoc = *parsed.doc;

		if (importDoc.layers.isEmpty()) {
			laserapp::SvgLayer newLayer;
			newLayer.name = uniqueLayerName(QFileInfo(path).completeBaseName());
			newLayer.color = nextLayerColor(after.layers.size());
			after.layers.push_back(newLayer);
		} else {
			for (const auto &importLayer : importDoc.layers) {
				laserapp::SvgLayer newLayer = importLayer;
				newLayer.name = uniqueLayerName(importLayer.name.isEmpty()
					? QFileInfo(path).completeBaseName() : importLayer.name);
				after.layers.push_back(newLayer);
			}
		}

		QVector<int> newIndices;
		newIndices.reserve(importDoc.shapes.size());
		for (auto shape : importDoc.shapes) {
			if (importDoc.layers.isEmpty()) {
				shape.layerIndex = existingLayerCount;
			} else {
				const int li = std::clamp(shape.layerIndex, 0, int(importDoc.layers.size()) - 1);
				shape.layerIndex = existingLayerCount + li;
			}
			newIndices.push_back(after.shapes.size());
			after.shapes.push_back(std::move(shape));
		}

		pendingReselectIndices_ = newIndices;
		undoStack_.push(new ReplaceDocumentCommand(this, "Import DXF Into New Layer", *structuredDoc_, after));
		setDirty(true);
		statusBar()->showMessage(QString("Imported DXF: %1 (%2 shapes)")
			.arg(QFileInfo(path).fileName())
			.arg(importDoc.shapes.size()), 5000);
		return;
	}

	// --- XCS / LightBurn / HPGL import path ---
	if (ext == "xcs" || ext == "lbrn" || ext == "lbrn2" || ext == "plt" || ext == "hpgl" || ext == "hp") {
		laserapp::ParseResult parsed;
		QString formatName;
		if (ext == "xcs") {
			const QString baseDir = QFileInfo(path).dir().absolutePath();
			parsed = laserapp::tryParseXcsProjectJson(fileBytes, baseDir, lastGcodeSettings_);
			formatName = QStringLiteral("XCS");
		} else if (ext == "lbrn" || ext == "lbrn2") {
			const QString baseDir = QFileInfo(path).absoluteDir().absolutePath();
			parsed = laserapp::tryParseLightBurnProjectXml(fileBytes, baseDir, lastGcodeSettings_);
			formatName = QStringLiteral("LightBurn");
		} else {
			laserapp::HpglImportOptions hpglOpts;
			hpglOpts.unitsPerInch = 1016;
			hpglOpts.flipY = false;
			parsed = laserapp::tryParseHpgl(fileBytes, lastGcodeSettings_, hpglOpts);
			formatName = QStringLiteral("HPGL");
		}

		if (!parsed.doc.has_value()) {
			QMessageBox::critical(this, "Import Failed",
				parsed.reason.isEmpty()
					? QString("Failed to import %1 file.").arg(formatName)
					: parsed.reason);
			return;
		}

		laserapp::SvgDocument after = *structuredDoc_;
		const int existingLayerCount = after.layers.size();
		const auto &importDoc = *parsed.doc;

		if (importDoc.layers.isEmpty()) {
			laserapp::SvgLayer newLayer;
			newLayer.name = uniqueLayerName(QFileInfo(path).completeBaseName());
			newLayer.color = nextLayerColor(after.layers.size());
			after.layers.push_back(newLayer);
		} else {
			for (const auto &importLayer : importDoc.layers) {
				laserapp::SvgLayer newLayer = importLayer;
				newLayer.name = uniqueLayerName(importLayer.name.isEmpty()
					? QFileInfo(path).completeBaseName() : importLayer.name);
				after.layers.push_back(newLayer);
			}
		}

		QVector<int> newIndices;
		newIndices.reserve(importDoc.shapes.size());
		for (auto shape : importDoc.shapes) {
			if (importDoc.layers.isEmpty()) {
				shape.layerIndex = existingLayerCount;
			} else {
				const int li = std::clamp(shape.layerIndex, 0, int(importDoc.layers.size()) - 1);
				shape.layerIndex = existingLayerCount + li;
			}
			newIndices.push_back(after.shapes.size());
			after.shapes.push_back(std::move(shape));
		}

		pendingReselectIndices_ = newIndices;
		separateImageShapesIntoOwnLayers(after);
		undoStack_.push(new ReplaceDocumentCommand(this,
			QString("Import %1 Into New Layer").arg(formatName), *structuredDoc_, after));
		setDirty(true);
		statusBar()->showMessage(QString("Imported %1: %2 (%3 shapes)")
			.arg(formatName, QFileInfo(path).fileName())
			.arg(importDoc.shapes.size()), 5000);
		return;
	}

	// --- SVG import path ---
	const QByteArray &svg = fileBytes;

	// Prompt import options
	QDialog optDlg(this);

	optDlg.setWindowTitle("Import Options");

	QVBoxLayout *optLayout = new QVBoxLayout(&optDlg);

	QCheckBox *cbHeur = new QCheckBox("Enable import heuristics (background removal & suppression)");

	cbHeur->setChecked(true);

	QCheckBox *cbOverlay = new QCheckBox("Show import debug overlay (suppressed areas)");

	cbOverlay->setChecked(false);

	optLayout->addWidget(cbHeur);

	optLayout->addWidget(cbOverlay);

	QDialogButtonBox *bbs = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);

	optLayout->addWidget(bbs);

	connect(bbs, &QDialogButtonBox::accepted, &optDlg, &QDialog::accept);

	connect(bbs, &QDialogButtonBox::rejected, &optDlg, &QDialog::reject);

	if (optDlg.exec() != QDialog::Accepted) {
		return;
	}

	auto parsed = laserapp::tryParseStructuredSvg(svg, laserapp::StructuredSvgMode::StrictPreviewOnly, cbHeur->isChecked());

	if (cbOverlay->isChecked() && (!parsed.suppressedRects.isEmpty() || !parsed.suppressedMessages.isEmpty())) {

		preview_->setImportDebugOverlayRects(parsed.suppressedRects, parsed.suppressedMessages);

		statusBar()->showMessage("Import debug overlay data available (feature disabled)", 5000);
		return;

	} else {
		preview_->clearImportDebugOverlay();
		// If StrictPreviewOnly failed (SVG uses masks/filters/clipPath),
		// parsed.doc is empty and we fall through to the raster import path
		// below.  BestEffortEditable would strip masks/clips and produce
		// broken shapes, so we intentionally skip it.
	}

	if (!parsed.doc.has_value() || parsed.doc->shapes.isEmpty()) {

		// SVG uses masks/filters/clipPath.  Build a hybrid import:
		//   • Raster layer  – full SVG rendered via QSvgRenderer (correct visual).
		//   • Editable paths – non-image shapes from BestEffortEditable parse.
		auto bestEffort = laserapp::tryParseStructuredSvg(
			svg, laserapp::StructuredSvgMode::BestEffortEditable, cbHeur->isChecked());

		const QByteArray imageOnlySvg = laserapp::buildImageOnlySvg(svg);
		QSvgRenderer r(imageOnlySvg);

		if (!r.isValid() &&
			(!bestEffort.doc.has_value() || bestEffort.doc->shapes.isEmpty())) {
			QMessageBox::information(this, "Import SVG", "Could not parse SVG or convert to raster.");
			return;
		}

		laserapp::SvgDocument after = *structuredDoc_;
		const int existingLayerCount = after.layers.size();
		QVector<int> newIndices;

		// --- raster image layer (from QSvgRenderer) ---
		if (r.isValid()) {
			const QSize svgSize = r.defaultSize().isEmpty() ? QSize(1024, 1024) : r.defaultSize();
			const QSize renderSize(svgSize.width() * 3, svgSize.height() * 3);
			QImage img(renderSize, QImage::Format_ARGB32);
			img.fill(Qt::transparent);
			QPainter painter(&img);
			r.render(&painter);
			painter.end();

			if (!img.isNull()) {
				const double mmPx = 25.4 / 96.0;

				laserapp::SvgLayer imgLayer;
				imgLayer.name = uniqueLayerName(QFileInfo(path).completeBaseName());
				imgLayer.color = Qt::white;
				imgLayer.opType = laserapp::LayerOperationType::Engrave;
				imgLayer.engraveMode = laserapp::EngraveMode::Fill;
				after.layers.push_back(imgLayer);

				laserapp::SvgShape imgShape;
				imgShape.type = laserapp::SvgShapeType::Image;
				imgShape.layerIndex = after.layers.size() - 1;
				imgShape.rect = QRectF(0, 0, svgSize.width() * mmPx, svgSize.height() * mmPx);

				QByteArray imgData;
				QBuffer buffer(&imgData);
				buffer.open(QIODevice::WriteOnly);
				if (!img.save(&buffer, "PNG")) {
					qWarning() << "Failed to encode image to PNG during import";
					return;
				}
				imgShape.href = QStringLiteral("data:image/png;base64,%1")
					.arg(QString::fromLatin1(imgData.toBase64()));

				newIndices.push_back(after.shapes.size());
				after.shapes.push_back(imgShape);
			}
		}

		// --- editable non-image shapes from best-effort parse ---
		if (bestEffort.doc.has_value()) {
			const auto &bDoc = *bestEffort.doc;
			const int pathLayerBase = after.layers.size();

			// Add best-effort layers
			if (bDoc.layers.isEmpty()) {
				laserapp::SvgLayer newLayer;
				newLayer.name = uniqueLayerName(QStringLiteral("Paths"));
				newLayer.color = nextLayerColor(after.layers.size());
				after.layers.push_back(newLayer);
			} else {
				for (const auto &importLayer : bDoc.layers) {
					laserapp::SvgLayer newLayer = importLayer;
					newLayer.name = uniqueLayerName(importLayer.name.isEmpty()
						? QFileInfo(path).completeBaseName() : importLayer.name);
					after.layers.push_back(newLayer);
				}
			}

			for (auto shape : bDoc.shapes) {
				if (shape.type == laserapp::SvgShapeType::Image)
					continue;   // raster layer covers images
				if (bDoc.layers.isEmpty()) {
					shape.layerIndex = pathLayerBase;
				} else {
					const int li = std::clamp(shape.layerIndex, 0,
						int(bDoc.layers.size()) - 1);
					shape.layerIndex = pathLayerBase + li;
				}
				newIndices.push_back(after.shapes.size());
				after.shapes.push_back(std::move(shape));
			}
		}

		if (newIndices.isEmpty()) {
			QMessageBox::information(this, "Import SVG", "No importable content found.");
			return;
		}

		pendingReselectIndices_ = newIndices;
		undoStack_.push(new ReplaceDocumentCommand(this, "Import SVG Into New Layer", *structuredDoc_, after));
		setDirty(true);
		statusBar()->showMessage(QString("Imported SVG (hybrid): %1")
			.arg(QFileInfo(path).fileName()), 5000);
		return;

	}

	// Merge parsed SVG shapes into the current document as new layer(s)
	laserapp::SvgDocument after = *structuredDoc_;

	// Determine the base layer index for imported shapes
	const int existingLayerCount = after.layers.size();

	// Add imported layers (or create a single new layer if the import has none)
	const auto &importDoc = *parsed.doc;
	if (importDoc.layers.isEmpty()) {
		laserapp::SvgLayer newLayer;
		newLayer.name = uniqueLayerName(QFileInfo(path).completeBaseName());
		newLayer.color = Qt::cyan;
		after.layers.push_back(newLayer);
	} else {
		for (const auto &importLayer : importDoc.layers) {
			laserapp::SvgLayer newLayer = importLayer;
			newLayer.name = uniqueLayerName(importLayer.name.isEmpty()
				? QFileInfo(path).completeBaseName() : importLayer.name);
			after.layers.push_back(newLayer);
		}
	}

	// Add all imported shapes, re-indexing their layer to the new layers
	QVector<int> newIndices;
	newIndices.reserve(importDoc.shapes.size());
	for (auto shape : importDoc.shapes) {
		// Re-index: if the import had layers, offset by existingLayerCount;
		// if it had no layers, all shapes go to the single new layer.
		if (importDoc.layers.isEmpty()) {
			shape.layerIndex = existingLayerCount;
		} else {
			const int importLayerIdx = std::clamp(shape.layerIndex, 0, int(importDoc.layers.size()) - 1);
			shape.layerIndex = existingLayerCount + importLayerIdx;
		}
		newIndices.push_back(after.shapes.size());
		after.shapes.push_back(std::move(shape));
	}

	pendingReselectIndices_ = newIndices;
	separateImageShapesIntoOwnLayers(after);
	undoStack_.push(new ReplaceDocumentCommand(this, "Import SVG Into New Layer", *structuredDoc_, after));
	setDirty(true);

	statusBar()->showMessage(QString("Imported SVG: %1 (%2 shapes)")
		.arg(QFileInfo(path).fileName())
		.arg(importDoc.shapes.size()), 5000);

}

void MainWindow::importSvgIntoNewLayer(const QString &path, bool heuristics) {
	if (!structuredDoc_.has_value()) {
		statusBar()->showMessage("Import requires structured edit (simple SVG).", 5000);
		return;
	}

	const QString cleanPath = path.trimmed();
	if (cleanPath.isEmpty()) {
		statusBar()->showMessage("Import failed: empty path.", 4000);
		return;
	}

	QFile f(cleanPath);
	if (!f.open(QIODevice::ReadOnly)) {
		QMessageBox::critical(this, "Import Failed", QString("Failed to read file:\n%1").arg(cleanPath));
		return;
	}

	const QByteArray fileBytes = f.readAll();
	const QString ext = QFileInfo(cleanPath).suffix().trimmed().toLower();

	if (ext == "png" || ext == "jpg" || ext == "jpeg" || ext == "bmp" || ext == "webp" || ext == "gif" || ext == "tif" || ext == "tiff") {
		importImageAtPath(cleanPath);
		return;
	}

	auto parsed = laserapp::tryParseStructuredSvg(fileBytes, laserapp::StructuredSvgMode::StrictPreviewOnly, heuristics);
	if (!parsed.doc.has_value() || parsed.doc->shapes.isEmpty()) {
		statusBar()->showMessage("Import failed: unsupported SVG content for direct install.", 5000);
		return;
	}

	laserapp::SvgDocument after = *structuredDoc_;
	const int existingLayerCount = after.layers.size();
	const auto &importDoc = *parsed.doc;

	if (importDoc.layers.isEmpty()) {
		laserapp::SvgLayer newLayer;
		newLayer.name = uniqueLayerName(QFileInfo(cleanPath).completeBaseName());
		newLayer.color = Qt::cyan;
		after.layers.push_back(newLayer);
	} else {
		for (const auto &importLayer : importDoc.layers) {
			laserapp::SvgLayer newLayer = importLayer;
			newLayer.name = uniqueLayerName(importLayer.name.isEmpty()
				? QFileInfo(cleanPath).completeBaseName() : importLayer.name);
			after.layers.push_back(newLayer);
		}
	}

	QVector<int> newIndices;
	newIndices.reserve(importDoc.shapes.size());
	for (auto shape : importDoc.shapes) {
		if (importDoc.layers.isEmpty()) {
			shape.layerIndex = existingLayerCount;
		} else {
			const int importLayerIdx = std::clamp(shape.layerIndex, 0, int(importDoc.layers.size()) - 1);
			shape.layerIndex = existingLayerCount + importLayerIdx;
		}
		newIndices.push_back(after.shapes.size());
		after.shapes.push_back(std::move(shape));
	}

	pendingReselectIndices_ = newIndices;
	separateImageShapesIntoOwnLayers(after);
	undoStack_.push(new ReplaceDocumentCommand(this, "Import SVG Into New Layer", *structuredDoc_, after));
	setDirty(true);

	statusBar()->showMessage(QString("Imported SVG: %1 (%2 shapes)")
		.arg(QFileInfo(cleanPath).fileName())
		.arg(importDoc.shapes.size()), 5000);
}

void MainWindow::importSvgFromString(const QString &svgString, const QString &undoLabel) {
	if (!structuredDoc_.has_value()) {
		statusBar()->showMessage(QStringLiteral("Import requires structured edit (simple SVG)."), 5000);
		return;
	}
	if (svgString.trimmed().isEmpty()) {
		statusBar()->showMessage(QStringLiteral("Import failed: empty SVG data."), 4000);
		return;
	}

	const QByteArray fileBytes = svgString.toUtf8();
	auto parsed = laserapp::tryParseStructuredSvg(fileBytes, laserapp::StructuredSvgMode::StrictPreviewOnly, false);
	if (!parsed.doc.has_value() || parsed.doc->shapes.isEmpty()) {
		statusBar()->showMessage(QStringLiteral("Import failed: unsupported SVG content."), 5000);
		return;
	}

	laserapp::SvgDocument after = *structuredDoc_;
	const int existingLayerCount = after.layers.size();
	const auto &importDoc = *parsed.doc;

	if (importDoc.layers.isEmpty()) {
		laserapp::SvgLayer newLayer;
		newLayer.name = uniqueLayerName(undoLabel);
		newLayer.color = Qt::cyan;
		after.layers.push_back(newLayer);
	} else {
		for (const auto &importLayer : importDoc.layers) {
			laserapp::SvgLayer newLayer = importLayer;
			newLayer.name = uniqueLayerName(importLayer.name.isEmpty() ? undoLabel : importLayer.name);
			after.layers.push_back(newLayer);
		}
	}

	QVector<int> newIndices;
	newIndices.reserve(importDoc.shapes.size());
	for (auto shape : importDoc.shapes) {
		if (importDoc.layers.isEmpty()) {
			shape.layerIndex = existingLayerCount;
		} else {
			const int importLayerIdx = std::clamp(shape.layerIndex, 0, int(importDoc.layers.size()) - 1);
			shape.layerIndex = existingLayerCount + importLayerIdx;
		}
		newIndices.push_back(after.shapes.size());
		after.shapes.push_back(std::move(shape));
	}

	pendingReselectIndices_ = newIndices;
	separateImageShapesIntoOwnLayers(after);
	undoStack_.push(new ReplaceDocumentCommand(this, undoLabel, *structuredDoc_, after));
	setDirty(true);

	statusBar()->showMessage(QStringLiteral("%1: %2 shapes imported.")
		.arg(undoLabel).arg(importDoc.shapes.size()), 5000);
}

QString MainWindow::exportSelectedShapesToSvgString() const {
	if (!structuredDoc_.has_value() || lastSelectionIndices_.isEmpty()) {
		return QString();
	}

	laserapp::SvgDocument tmp = *structuredDoc_;
	tmp.shapes.clear();
	for (int idx : lastSelectionIndices_) {
		if (idx >= 0 && idx < structuredDoc_->shapes.size()) {
			tmp.shapes.push_back(structuredDoc_->shapes[idx]);
		}
	}

	if (tmp.shapes.isEmpty()) {
		return QString();
	}

	return laserapp::documentToSvg(tmp);
}

void MainWindow::importImageIntoNewLayer() {

	if (!structuredDoc_.has_value()) {
		statusBar()->showMessage("Import requires structured edit (simple SVG).", 5000);

		return;

	}

	const QString path = QFileDialog::getOpenFileName(
		this,
		"Import Image Into New Layer",
		QFileInfo(currentPath_).absolutePath(),
		"Image Files (*.png *.jpg *.jpeg *.bmp);;All Files (*.*)");

	if (path.isEmpty()) {
		return;
	}

	importImageAtPath(path);
}

void MainWindow::importImageIntoNewLayer(const QString &path) {
	if (!structuredDoc_.has_value()) {
		statusBar()->showMessage("Import requires structured edit (simple SVG).", 5000);
		return;
	}

	const QString cleanPath = path.trimmed();
	if (cleanPath.isEmpty()) {
		return;
	}

	importImageAtPath(cleanPath);
}

void MainWindow::exportSvgTextOutlined(bool forceSavePath) {
	Q_UNUSED(forceSavePath);

	if (!structuredDoc_.has_value()) {
		statusBar()->showMessage("Export requires structured edit (simple SVG).", 5000);
		return;
	}

	QString suggested;
	if (currentPath_.trimmed().isEmpty()) {
		suggested = "drawing_outlined.svg";
	} else {
		const QFileInfo fi(currentPath_);
		const QString dir = fi.absolutePath();
		const QString base = fi.completeBaseName().trimmed().isEmpty() ? QString("drawing") : fi.completeBaseName();
		suggested = QDir(dir).filePath(QString("%1_outlined.svg").arg(base));
	}

	const QString path = QFileDialog::getSaveFileName(
		this,
		"Export SVG (Text to Outline)",
		suggested,
		"SVG Files (*.svg);;All Files (*.*)");

	if (path.isEmpty()) {
		return;
	}

	int converted = 0;
	int skipped = 0;
	const laserapp::SvgDocument baked = bakeAllTextToOutlines(*structuredDoc_, &converted, &skipped);
	const QByteArray bytes = laserapp::documentToSvg(baked).toUtf8();

	QSaveFile file(path);
	if (!file.open(QIODevice::WriteOnly)) {
		QMessageBox::critical(this, "Export Failed", QString("Failed to write file:\n%1").arg(path));
		return;
	}

	if (file.write(bytes) != bytes.size() || !file.commit()) {
		QMessageBox::critical(this, "Export Failed",
			QString("Failed while writing the file:\n%1\n\nCheck disk space and file permissions.").arg(path));
		return;
	}

	statusBar()->showMessage(QString("Outlined SVG exported (%1 text, %2 skipped).")
		.arg(converted).arg(skipped), 5000);
	addToRecentFiles(path);
}

void MainWindow::exportSvg() {
	if (!structuredDoc_.has_value()) {
		statusBar()->showMessage("Export requires structured edit (simple SVG).", 5000);
		return;
	}

	QString suggested;
	if (currentPath_.trimmed().isEmpty()) {
		suggested = QStringLiteral("drawing.svg");
	} else {
		const QFileInfo fi(currentPath_);
		const QString dir = fi.absolutePath();
		const QString base = fi.completeBaseName().trimmed().isEmpty() ? QStringLiteral("drawing") : fi.completeBaseName();
		suggested = QDir(dir).filePath(QStringLiteral("%1.svg").arg(base));
	}

	const QString path = QFileDialog::getSaveFileName(
		this,
		QStringLiteral("Export SVG"),
		suggested,
		QStringLiteral("SVG Files (*.svg);;All Files (*.*)"));

	if (path.isEmpty()) {
		return;
	}

	const QByteArray bytes = laserapp::documentToSvg(*structuredDoc_).toUtf8();
	QSaveFile file(path);
	if (!file.open(QIODevice::WriteOnly)) {
		QMessageBox::critical(this, QStringLiteral("Export Failed"), QStringLiteral("Failed to write file:\n%1").arg(path));
		return;
	}

	if (file.write(bytes) != bytes.size() || !file.commit()) {
		QMessageBox::critical(this, QStringLiteral("Export Failed"),
			QStringLiteral("Failed while writing the file:\n%1\n\nCheck disk space and file permissions.").arg(path));
		return;
	}

	statusBar()->showMessage(QStringLiteral("SVG exported."), 5000);
	addToRecentFiles(path);
}

void MainWindow::showOrderCuttingDialog() {
	const laserapp::SvgDocument *doc = structuredDoc_.has_value() ? &(*structuredDoc_) : nullptr;
	OrderCuttingDialog dlg(doc, this);
	dlg.exec();
}

void MainWindow::openMarketplaceExportDialog() {
	MarketplaceExportDialog dlg(structuredDoc_, this);
	dlg.exec();
}

void MainWindow::exportSelectionToSvg() {

	if (!structuredDoc_.has_value() || !preview_ || !preview_->isStructuredMode()) {
		statusBar()->showMessage("Export Selection requires structured edit (simple SVG).", 5000);
		return;
	}

	QVector<int> selected = preview_->selectedShapeIndices();
	if (selected.isEmpty()) {
		statusBar()->showMessage("Select one or more objects first.", 3000);
		return;
	}

	std::sort(selected.begin(), selected.end());
	selected.erase(std::unique(selected.begin(), selected.end()), selected.end());

	laserapp::SvgDocument outDoc = *structuredDoc_;
	outDoc.shapes.clear();

	auto resolveSourceLayerIndex = [this](const laserapp::SvgShape &shape) -> int {
		if (!structuredDoc_.has_value() || structuredDoc_->layers.isEmpty()) {
			return 0;
		}
		if (shape.layerIndex >= 0 && shape.layerIndex < structuredDoc_->layers.size()) {
			return shape.layerIndex;
		}
		QColor candidate = shape.style.stroke;
		if (!candidate.isValid() || candidate == QColor(Qt::transparent) || shape.style.strokeWidth <= 0.0) {
			candidate = shape.style.fill;
		}
		if (candidate.isValid() && candidate != QColor(Qt::transparent)) {
			for (int layerIdx = 0; layerIdx < structuredDoc_->layers.size(); ++layerIdx) {
				if (structuredDoc_->layers[layerIdx].color == candidate) {
					return layerIdx;
				}
			}
		}
		int fallbackLayer = activeLayerIndex_;
		if (fallbackLayer < 0 || fallbackLayer >= structuredDoc_->layers.size()) {
			fallbackLayer = 0;
		}
		return fallbackLayer;
	};

	QSet<int> usedLayerIndices;
	for (int idx : selected) {
		if (idx < 0 || idx >= structuredDoc_->shapes.size()) {
			continue;
		}
		laserapp::SvgShape shape = structuredDoc_->shapes[idx];
		shape.layerIndex = resolveSourceLayerIndex(shape);
		outDoc.shapes.push_back(std::move(shape));
		usedLayerIndices.insert(outDoc.shapes.back().layerIndex);
	}

	if (outDoc.shapes.isEmpty()) {
		statusBar()->showMessage("Selection is empty or invalid.", 3000);
		return;
	}

	QVector<laserapp::SvgLayer> remappedLayers;
	QHash<int, int> layerRemap;
	for (int oldLayerIdx = 0; oldLayerIdx < structuredDoc_->layers.size(); ++oldLayerIdx) {
		if (!usedLayerIndices.contains(oldLayerIdx)) {
			continue;
		}
		layerRemap.insert(oldLayerIdx, remappedLayers.size());
		remappedLayers.push_back(structuredDoc_->layers[oldLayerIdx]);
	}

	if (remappedLayers.isEmpty()) {
		laserapp::SvgLayer fallbackLayer;
		fallbackLayer.name = QStringLiteral("Layer 1");
		fallbackLayer.color = QColor(Qt::white);
		remappedLayers.push_back(fallbackLayer);
	}

	outDoc.layers = remappedLayers;
	for (auto &shape : outDoc.shapes) {
		shape.layerIndex = layerRemap.value(shape.layerIndex, 0);
	}

	QString suggested;
	if (currentPath_.trimmed().isEmpty()) {
		suggested = QStringLiteral("selection.svg");
	} else {
		const QFileInfo fi(currentPath_);
		const QString dir = fi.absolutePath();
		const QString base = fi.completeBaseName().trimmed().isEmpty() ? QStringLiteral("drawing") : fi.completeBaseName();
		suggested = QDir(dir).filePath(QStringLiteral("%1_selection.svg").arg(base));
	}

	const QString path = QFileDialog::getSaveFileName(
		this,
		QStringLiteral("Export Selection to SVG"),
		suggested,
		QStringLiteral("SVG Files (*.svg);;All Files (*.*)"));

	if (path.isEmpty()) {
		return;
	}

	const QByteArray bytes = laserapp::documentToSvg(outDoc).toUtf8();
	QSaveFile file(path);
	if (!file.open(QIODevice::WriteOnly)) {
		QMessageBox::critical(this, QStringLiteral("Export Failed"), QStringLiteral("Failed to write file:\n%1").arg(path));
		return;
	}

	if (file.write(bytes) != bytes.size() || !file.commit()) {
		QMessageBox::critical(this, QStringLiteral("Export Failed"),
			QStringLiteral("Failed while writing the file:\n%1\n\nCheck disk space and file permissions.").arg(path));
		return;
	}

	statusBar()->showMessage(QStringLiteral("Selection exported to SVG."), 5000);
	addToRecentFiles(path);
}

// ============================================================
// DATA MERGE (CSV) OPERATIONS
// ============================================================

void MainWindow::dataMergeCsv() {
	REQUIRE_LICENSE()

	if (!structuredDoc_.has_value() || !preview_ || !preview_->isStructuredMode()) {
		statusBar()->showMessage("Data Merge requires structured edit (simple SVG).", 5000);

		return;

	}

	QVector<int> sel = preview_->selectedShapeIndices();

	if (sel.isEmpty()) {
		statusBar()->showMessage("Select one or more text objects first.", 5000);

		return;

	}

	std::sort(sel.begin(), sel.end());

	sel.erase(std::unique(sel.begin(), sel.end()), sel.end());

	QVector<int> textIndices;

	for (int idx : sel) {

		if (idx < 0 || idx >= structuredDoc_->shapes.size()) continue;

		if (structuredDoc_->shapes[idx].type == laserapp::SvgShapeType::Text) textIndices.push_back(idx);

	}

	if (textIndices.isEmpty()) {
		statusBar()->showMessage("Select one or more text objects first.", 5000);

		return;

	}

	QSettings s;

	const QString lastPath = s.value(QStringLiteral("VariableText/lastCsvPath"), QString()).toString();

	const QString path = QFileDialog::getOpenFileName(this, QStringLiteral("Open CSV"), lastPath, QStringLiteral("CSV Files (*.csv);;All Files (*.*)"));

	if (path.trimmed().isEmpty()) return;

	s.setValue(QStringLiteral("VariableText/lastCsvPath"), path);

	QFile f(path);

	if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) {
		QMessageBox::warning(this, QStringLiteral("Data Merge (CSV)"), QStringLiteral("Could not open CSV file."));

		return;

	}

	QTextStream ts(&f);

	QStringList lines;

	while (!ts.atEnd()) {

		const QString ln = ts.readLine();

		if (!ln.trimmed().isEmpty()) lines.push_back(ln);

	}

	if (lines.size() < 2) {
		QMessageBox::warning(this, QStringLiteral("Data Merge (CSV)"), QStringLiteral("CSV must contain a header row and at least one data row."));

		return;

	}

	const QStringList headersRaw = parseCsvLine(lines[0]);

	QStringList headers;

	headers.reserve(headersRaw.size());

	for (int i = 0; i < headersRaw.size(); ++i) {

		QString h = headersRaw[i].trimmed();

		if (h.isEmpty()) h = QStringLiteral("col%1").arg(i + 1);

		headers.push_back(h);

	}

	struct Row { QHash<QString, QString> m; };

	QVector<Row> rows;

	for (int li = 1; li < lines.size(); ++li) {

		const QStringList cols = parseCsvLine(lines[li]);

		Row r;

		for (int ci = 0; ci < headers.size(); ++ci) {
			r.m.insert(headers[ci], (ci < cols.size()) ? cols[ci] : QString());
		}

		rows.push_back(std::move(r));

	}

	if (rows.isEmpty()) {
		QMessageBox::warning(this, QStringLiteral("Data Merge (CSV)"), QStringLiteral("No data rows found in CSV."));

		return;

	}

	const int totalRowsBeforeFilters = rows.size();
	bool matchAnyFilters = false;
	const QVector<CsvFilterCondition> savedFilters = loadVariableTextFilters(&matchAnyFilters);
	if (!savedFilters.isEmpty()) {
		QVector<Row> filteredRows;
		filteredRows.reserve(rows.size());
		for (const Row &row : rows) {
			if (csvRowMatchesFilters(row.m, savedFilters, matchAnyFilters)) {
				filteredRows.push_back(row);
			}
		}
		rows = filteredRows;
	}

	if (rows.isEmpty()) {
		QMessageBox::warning(this, QStringLiteral("Data Merge (CSV)"), QStringLiteral("No rows matched the active Variable Text filters."));
		return;
	}

	statusBar()->showMessage(QString("Data merge complete: %1 of %2 rows processed.").arg(rows.size()).arg(totalRowsBeforeFilters), 3000);

	setDirty(true);

}

// ============================================================
// SCALE TO FIT WORKSPACE
// ============================================================

bool MainWindow::maybePromptScaleToFitWorkspace(laserapp::SvgDocument &doc, const QString &title) {
	auto boundsFromDoc = [&](bool onlyOutputEnabled, bool *anyOut) -> QRectF {
		QRectF b;
		bool any = false;
		for (const auto &shape : doc.shapes) {
			if (onlyOutputEnabled && !shape.outputEnabled) continue;
			const QRectF r = shapeToScenePath(shape).boundingRect();
			if (!r.isValid()) continue;
			b = any ? b.united(r) : r;
			any = true;
		}
		if (anyOut) *anyOut = any;
		return b;
	};

	bool anyOut = false;
	const QRectF bOut = boundsFromDoc(true, &anyOut);
	const QRectF bAll = boundsFromDoc(false, nullptr);
	const QRectF b = anyOut ? bOut : bAll;

	if (!b.isValid() || b.isEmpty()) {
		return false;
	}

	const QRectF work = workAreaRect();
	const QRectF target = work.adjusted(
		kWorkAreaMarginMm, kWorkAreaMarginMm,
		-kWorkAreaMarginMm, -kWorkAreaMarginMm);

	const qreal eps = 1e-6;
	const QRectF workEps = work.adjusted(-eps, -eps, eps, eps);
	const bool exceeds = (b.width() > work.width() + eps) || (b.height() > work.height() + eps) || !workEps.contains(b);

	if (!exceeds) {
		return false;
	}

	const auto res = QMessageBox::question(
		this,
		title,
		QString("Artwork is outside the %1mm \u00d7 %2mm workspace.\n\nResize to fit workspace?")
			.arg(QString::number(workAreaRect().width(), 'g', 12))
			.arg(QString::number(workAreaRect().height(), 'g', 12)),
		QMessageBox::Yes | QMessageBox::No,
		QMessageBox::Yes);

	if (res != QMessageBox::Yes) {
		return false;
	}

	const qreal s = qMin(target.width() / b.width(), target.height() / b.height());
	QTransform t;
	t.translate(-b.left(), -b.top());
	t.scale(s, s);
	const QRectF b2 = t.mapRect(b);
	const QPointF delta = target.center() - b2.center();
	t = QTransform::fromTranslate(delta.x(), delta.y()) * t;
	applyGlobalTransformToDocument(doc, t);

	if (statusBar()) {
		statusBar()->showMessage(
			QString("Scaled artwork to fit %1mm \u00d7 %2mm workspace.")
				.arg(QString::number(workAreaRect().width(), 'g', 12))
				.arg(QString::number(workAreaRect().height(), 'g', 12)),
			2500);
	}

	return true;
}

// ============================================================
// DOCUMENT STATE MANAGEMENT
// ============================================================

bool MainWindow::openFileAtPath(const QString &path) {

	return openFileInNewTab(path);

}

void MainWindow::setDirty(bool dirty) {

	dirty_ = dirty;

	syncCurrentTabInfo();

	updateWindowTitleFromTab();

	if (saveAction_) saveAction_->setEnabled(dirty_);

}

// ============================================================
// DOCUMENT UNITS
// ============================================================

void MainWindow::loadDocumentUnits() {

	QSettings s;

	const int v = s.value(kDocumentUnitsKey, 0).toInt();

	documentUnits_ = (v == 1) ? DocumentUnits::Inches : DocumentUnits::Millimeters;

	if (unitsMmAction_) unitsMmAction_->setChecked(documentUnits_ == DocumentUnits::Millimeters);

	if (unitsInAction_) unitsInAction_->setChecked(documentUnits_ == DocumentUnits::Inches);

}


void MainWindow::applyDocument(const laserapp::SvgDocument &doc, bool markDirty) {
	structuredDoc_ = doc;
	
	// IMPORTANT: Do NOT reconstruct the SVG via documentToSvg() here!
	// Round-tripping the SVG can corrupt path data (path d="" attributes).
	// Instead, we preserve the original editor text and only update the internal model.
	// For display, we use the structured shapes directly (via showStructuredDoc).
	// The editor text will only be updated if the user explicitly edits/saves the document.
	
	if (markDirty) {
		setDirty(true);
	}
	
	// IMPORTANT: For internal edits (move/rotate/flip/etc.), don't round-trip through
	// SVG parsing. Re-parsing bakes transforms and can drop shapes on edge-cases.
	showStructuredDoc(*structuredDoc_);
	
	// Keep Run Job state + bounds overlay in sync even if the Run Job dock is hidden.
	// Defer the expensive recompute to avoid blocking the UI during large imports.
	refreshRunJobDock(false);
	QTimer::singleShot(500, this, [this]() {
		refreshRunJobDock(true);
	});
}

bool MainWindow::maybeSave() {

	if (!dirty_) {

		return true;

	}

	const auto result = QMessageBox::warning(

		this,

		"Unsaved Changes",

		"The document has unsaved changes. Save them?",

		QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel,

		QMessageBox::Save);



	if (result == QMessageBox::Cancel) {

		return false;

	}

	if (result == QMessageBox::Discard) {

		return true;

	}

	return save();

}


bool MainWindow::isDefaultSvgTemplatePlaceholderDoc() const {
	if (!structuredDoc_) {
		return false;
	}
	return isDefaultSvgTemplatePlaceholderDoc(*structuredDoc_);
}

bool MainWindow::isDefaultSvgTemplatePlaceholderDoc(const laserapp::SvgDocument &doc) {

	auto isNear = [](double a, double b, double eps = 1e-3) -> bool {

		return std::abs(a - b) <= eps;

	};

	auto nearPt = [&](const QPointF &p, double x, double y, double eps = 1e-3) -> bool {

		return isNear(p.x(), x, eps) && isNear(p.y(), y, eps);

	};

	auto nearTfIdentity = [](const QTransform &t) -> bool {

		return t.isIdentity();

	};

	auto isRect = [&](const laserapp::SvgShape &s) -> bool {

		if (s.type != laserapp::SvgShapeType::Rect) return false;

		if (!nearPt(s.translate, 0.0, 0.0)) return false;

		if (!nearTfIdentity(s.transform)) return false;

		return isNear(s.rect.x(), 20.0) && isNear(s.rect.y(), 20.0) && isNear(s.rect.width(), 360.0) && isNear(s.rect.height(), 360.0);

	};

	auto isCircle = [&](const laserapp::SvgShape &s) -> bool {

		if (s.type != laserapp::SvgShapeType::Circle) return false;

		if (!nearPt(s.translate, 0.0, 0.0)) return false;

		if (!nearTfIdentity(s.transform)) return false;

		return nearPt(s.p1, 200.0, 200.0) && isNear(s.rect.width(), 40.0);

	};

	if (doc.shapes.size() != 2) return false;

	const auto &s0 = doc.shapes[0];

	const auto &s1 = doc.shapes[1];

	return (isRect(s0) && isCircle(s1)) || (isRect(s1) && isCircle(s0));

}


laserapp::SvgDocument MainWindow::buildExportDocWithVariableText(int *serialUsedOut) {

	if (serialUsedOut) *serialUsedOut = 0;

	laserapp::SvgDocument out = *structuredDoc_;

	int serialNext = std::max(0, varTextGlobalSerialNext_);

	int used = 0;

	for (int i = 0; i < out.shapes.size(); ++i) {

		auto &s = out.shapes[i];

		if (s.type != laserapp::SvgShapeType::Text) continue;

		if (!s.varTextEnabled) continue;

		QString layerName;

		if (s.layerIndex >= 0 && s.layerIndex < out.layers.size()) {

			layerName = out.layers[s.layerIndex].name.trimmed();

			if (layerName.isEmpty()) layerName = QString("Layer %1").arg(s.layerIndex + 1);

		}

		int assignedSerial = s.varTextSerialStart;

		const QString templ = s.varTextTemplate.trimmed().isEmpty() ? s.text : s.varTextTemplate;

		const bool wantsSerial = s.varTextSerialEnabled && (templ.contains(QStringLiteral("{serial}")) || templ.contains(QStringLiteral("{n}")));

		if (wantsSerial) {

			assignedSerial = serialNext;

			serialNext += std::max(1, s.varTextSerialStep);

			++used;

		}

		s.text = resolveVariableTextForExport(s, assignedSerial, layerName);

	}

	if (serialUsedOut) *serialUsedOut = used;

	if (used > 0) {

		varTextGlobalSerialNext_ = serialNext;

		QSettings qs;

		qs.setValue(QStringLiteral("VariableText/serialNext"), varTextGlobalSerialNext_);

	}

	return out;

}


QString MainWindow::applyCommonPlaceholders(QString templ, const laserapp::SvgShape &shape, const laserapp::SvgDocument &doc, const QHash<QString, QString> *rowMap) const {

	const QDateTime now = QDateTime::currentDateTime();

	templ.replace(QStringLiteral("{date}"), now.date().toString(Qt::ISODate));

	templ.replace(QStringLiteral("{time}"), now.time().toString(QStringLiteral("HH:mm")));

	templ.replace(QStringLiteral("{datetime}"), now.toString(Qt::ISODate));

	templ.replace(QStringLiteral("{id}"), shape.id);

	QString layerName;

	if (shape.layerIndex >= 0 && shape.layerIndex < doc.layers.size()) {

		layerName = doc.layers[shape.layerIndex].name.trimmed();

		if (layerName.isEmpty()) layerName = QString("Layer %1").arg(shape.layerIndex + 1);

	}

	templ.replace(QStringLiteral("{layer}"), layerName);

	if (!currentPath_.trimmed().isEmpty()) {

		QFileInfo fi(currentPath_);

		templ.replace(QStringLiteral("{filename}"), fi.completeBaseName());

	}

	if (rowMap) {

		for (auto it = rowMap->begin(); it != rowMap->end(); ++it) {

			templ.replace(QStringLiteral("{") + it.key() + QStringLiteral("}"), it.value());

		}

	}

	return templ;

}

// ============================================================
// LAYER NAME UTILITY
// ============================================================

QString MainWindow::uniqueLayerName(const QString &baseName) const {

	QString name = baseName.trimmed();

	if (name.isEmpty()) {

		name = "Imported";

	}

	if (!structuredDoc_.has_value()) {

		return name;

	}

	const auto &layers = structuredDoc_->layers;

	auto exists = [&](const QString &n) {

		for (const auto &l : layers) {

			if (l.name.trimmed().compare(n.trimmed(), Qt::CaseInsensitive) == 0) {

				return true;

			}

		}

		return false;

	};

	if (!exists(name)) {

		return name;

	}

	for (int i = 2; i < 1000; ++i) {

		const QString candidate = QString("%1 (%2)").arg(name).arg(i);

		if (!exists(candidate)) {

			return candidate;

		}

	}

	return name + QStringLiteral(" (999+)");

}

// ============================================================
// IMAGE/PATH LAYER SEPARATION
// ============================================================

void MainWindow::separateImageShapesIntoOwnLayers(laserapp::SvgDocument &doc) const {
	// Scan each layer for mixed content (both image and non-image shapes).
	// For any such layer, move the image shapes to a new dedicated layer.
	const int originalLayerCount = doc.layers.size();
	for (int li = 0; li < originalLayerCount; ++li) {
		bool hasImages = false;
		bool hasNonImages = false;
		for (const auto &shape : doc.shapes) {
			if (shape.layerIndex != li) continue;
			if (shape.type == laserapp::SvgShapeType::Image) {
				hasImages = true;
			} else {
				hasNonImages = true;
			}
			if (hasImages && hasNonImages) break;
		}
		if (!hasImages || !hasNonImages) continue;

		// Create a new layer for the images
		laserapp::SvgLayer imgLayer = doc.layers[li];
		const QString baseName = imgLayer.name.trimmed().isEmpty()
			? QString("Layer %1").arg(li + 1) : imgLayer.name;
		imgLayer.name = uniqueLayerName(doc.layers, QString("%1 (Image)").arg(baseName));
		imgLayer.color = nextLayerColor(doc.layers.size());
		imgLayer.opType = laserapp::LayerOperationType::Engrave;
		imgLayer.engraveMode = laserapp::EngraveMode::Fill;
		const int newLayerIndex = doc.layers.size();
		doc.layers.push_back(imgLayer);

		// Move image shapes to the new layer
		for (auto &shape : doc.shapes) {
			if (shape.layerIndex == li && shape.type == laserapp::SvgShapeType::Image) {
				shape.layerIndex = newLayerIndex;
			}
		}
	}
}

// ============================================================
// FILE PATH OPERATIONS
// ============================================================


// ============================================================
// Variable Text Resolution (Extracted from main.cpp)
// ============================================================

QString MainWindow::resolveVariableTextForExport(const laserapp::SvgShape &shape, int assignedSerial, const QString &layerName) const {
	const QString templ = shape.varTextEnabled
		? (shape.varTextTemplate.trimmed().isEmpty() ? shape.text : shape.varTextTemplate)
		: shape.text;
	if (!shape.varTextEnabled) {
		return templ;
	}
	QString out = templ;
	const QDateTime now = QDateTime::currentDateTime();
	out.replace(QStringLiteral("{date}"), now.date().toString(Qt::ISODate));
	out.replace(QStringLiteral("{time}"), now.time().toString(QStringLiteral("HH:mm")));
	out.replace(QStringLiteral("{datetime}"), now.toString(Qt::ISODate));
	out.replace(QStringLiteral("{layer}"), layerName);
	out.replace(QStringLiteral("{id}"), shape.id);
	if (!currentPath_.trimmed().isEmpty()) {
		QFileInfo fi(currentPath_);
		out.replace(QStringLiteral("{filename}"), fi.completeBaseName());
	}
	if (shape.varTextSerialEnabled) {
		const QString ns = padSerialValue(assignedSerial, shape.varTextSerialDigits);
		out.replace(QStringLiteral("{serial}"), ns);
		out.replace(QStringLiteral("{n}"), ns);
	}
	return out;
}

QString MainWindow::padSerialValue(int value, int digits) const {
	return QString::number(value).rightJustified(std::max(1, digits), '0');
}

QStringList MainWindow::parseCsvLine(const QString &line) {
	QStringList result;
	QString current;
	bool inQuotes = false;
	for (int i = 0; i < line.size(); ++i) {
		QChar c = line[i];
		if (c == '"') {
			if (inQuotes && i + 1 < line.size() && line[i + 1] == '"') {
				current += '"';
				++i;
			} else {
				inQuotes = !inQuotes;
			}
		} else if (c == ',' && !inQuotes) {
			result.append(current);
			current.clear();
		} else {
			current += c;
		}
	}
	result.append(current);
	return result;
}

QVector<MainWindow::CsvFilterCondition> MainWindow::loadVariableTextFilters(bool *matchAnyOut) const {
	if (matchAnyOut) {
		*matchAnyOut = false;
	}

	QSettings settings;
	const QByteArray raw = settings.value(QStringLiteral("VariableText/filtersJson")).toByteArray();
	if (raw.trimmed().isEmpty()) {
		return {};
	}

	const QJsonDocument doc = QJsonDocument::fromJson(raw);
	if (!doc.isObject()) {
		return {};
	}

	const QJsonObject root = doc.object();
	if (matchAnyOut) {
		*matchAnyOut = root.value(QStringLiteral("matchAny")).toBool(false);
	}

	QVector<CsvFilterCondition> filters;
	const QJsonArray items = root.value(QStringLiteral("filters")).toArray();
	filters.reserve(items.size());
	for (const QJsonValue &value : items) {
		if (!value.isObject()) {
			continue;
		}
		const QJsonObject obj = value.toObject();
		CsvFilterCondition condition;
		condition.field = obj.value(QStringLiteral("field")).toString().trimmed();
		condition.op = obj.value(QStringLiteral("op")).toString().trimmed();
		condition.value = obj.value(QStringLiteral("value")).toString();
		if (condition.field.isEmpty() || condition.op.isEmpty()) {
			continue;
		}
		filters.push_back(condition);
	}

	return filters;
}

void MainWindow::saveVariableTextFilters(const QVector<CsvFilterCondition> &filters, bool matchAny) const {
	QJsonArray items;
	for (const CsvFilterCondition &condition : filters) {
		if (condition.field.trimmed().isEmpty() || condition.op.trimmed().isEmpty()) {
			continue;
		}
		QJsonObject obj;
		obj.insert(QStringLiteral("field"), condition.field.trimmed());
		obj.insert(QStringLiteral("op"), condition.op.trimmed());
		obj.insert(QStringLiteral("value"), condition.value);
		items.push_back(obj);
	}

	QJsonObject root;
	root.insert(QStringLiteral("matchAny"), matchAny);
	root.insert(QStringLiteral("filters"), items);

	QSettings settings;
	settings.setValue(QStringLiteral("VariableText/filtersJson"), QJsonDocument(root).toJson(QJsonDocument::Compact));
}

bool MainWindow::csvRowMatchesFilters(const QHash<QString, QString> &row, const QVector<CsvFilterCondition> &filters, bool matchAny) const {
	if (filters.isEmpty()) {
		return true;
	}

	auto asNumber = [](const QString &text, double *valueOut) {
		bool ok = false;
		const double value = text.trimmed().toDouble(&ok);
		if (valueOut) {
			*valueOut = value;
		}
		return ok;
	};

	auto matchesOne = [&](const CsvFilterCondition &condition) {
		const QString actual = row.value(condition.field);
		const QString op = condition.op.trimmed();
		const QString expected = condition.value;
		const Qt::CaseSensitivity cs = Qt::CaseInsensitive;

		if (op == QStringLiteral("is_empty")) {
			return actual.trimmed().isEmpty();
		}
		if (op == QStringLiteral("is_not_empty")) {
			return !actual.trimmed().isEmpty();
		}
		if (op == QStringLiteral("contains")) {
			return actual.contains(expected, cs);
		}
		if (op == QStringLiteral("not_contains")) {
			return !actual.contains(expected, cs);
		}
		if (op == QStringLiteral("starts_with")) {
			return actual.startsWith(expected, cs);
		}
		if (op == QStringLiteral("ends_with")) {
			return actual.endsWith(expected, cs);
		}
		if (op == QStringLiteral("eq")) {
			return actual.compare(expected, cs) == 0;
		}
		if (op == QStringLiteral("neq")) {
			return actual.compare(expected, cs) != 0;
		}

		double actualNum = 0.0;
		double expectedNum = 0.0;
		if (!asNumber(actual, &actualNum) || !asNumber(expected, &expectedNum)) {
			return false;
		}

		if (op == QStringLiteral("lt")) {
			return actualNum < expectedNum;
		}
		if (op == QStringLiteral("lte")) {
			return actualNum <= expectedNum;
		}
		if (op == QStringLiteral("gt")) {
			return actualNum > expectedNum;
		}
		if (op == QStringLiteral("gte")) {
			return actualNum >= expectedNum;
		}

		return false;
	};

	if (matchAny) {
		for (const CsvFilterCondition &condition : filters) {
			if (matchesOne(condition)) {
				return true;
			}
		}
		return false;
	}

	for (const CsvFilterCondition &condition : filters) {
		if (!matchesOne(condition)) {
			return false;
		}
	}
	return true;
}

QVector<int> MainWindow::filterCsvRowIndices(const QVector<QHash<QString, QString>> &rows, const QVector<CsvFilterCondition> &filters, bool matchAny) const {
	QVector<int> indices;
	indices.reserve(rows.size());
	for (int i = 0; i < rows.size(); ++i) {
		if (csvRowMatchesFilters(rows[i], filters, matchAny)) {
			indices.push_back(i);
		}
	}
	return indices;
}

bool MainWindow::promptGcodeSettings(laserapp::GcodeSettings &settings) {

	QDialog dlg(this);
	dlg.setWindowTitle("G-code Settings (GRBL)");
	auto *outer = new QVBoxLayout(&dlg);
	outer->setContentsMargins(10, 10, 10, 10);
	outer->setSpacing(10);

	auto *scroll = new QScrollArea(&dlg);
	scroll->setWidgetResizable(true);
	auto *content = new QWidget(scroll);
	scroll->setWidget(content);
	outer->addWidget(scroll, 1);

	auto *form = new QFormLayout(content);
	form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);

	auto *m4 = new QCheckBox("Use M4 (dynamic power)", content);
	m4->setChecked(settings.useM4DynamicPower);
	m4->setEnabled(settings.machineType == laserapp::MachineType::GrblLaser);
	form->addRow("", m4);

	auto *invertY = new QCheckBox("Invert Y (SVG down \xe2\x86\x92 machine up)", content);
	invertY->setChecked(settings.invertY);
	form->addRow("", invertY);

	auto *circleSeg = new QSpinBox(content);
	circleSeg->setRange(12, 720);
	circleSeg->setValue(settings.circleSegments);
	form->addRow("Circle segments", circleSeg);

	auto *simp = new QDoubleSpinBox(content);
	simp->setDecimals(4);
	simp->setRange(0.0, 100.0);
	simp->setValue(settings.simplifyEpsilon);
	form->addRow("Simplify (mm)", simp);

	auto *arcOpt = new QCheckBox("Convert G1 arc runs to G2/G3", content);
	arcOpt->setChecked(settings.enableArcOptimize);
	arcOpt->setToolTip("Merges collinear-arc polyline segments into native G2/G3 arc commands.\n"
	                   "Reduces file size and improves motion quality on arc-heavy designs.");
	form->addRow("Arc optimize", arcOpt);

	auto *arcTol = new QDoubleSpinBox(content);
	arcTol->setDecimals(4);
	arcTol->setRange(0.001, 1.0);
	arcTol->setSingleStep(0.005);
	arcTol->setSuffix(" mm");
	arcTol->setValue(settings.arcOptimizeTolerance);
	arcTol->setToolTip("Maximum allowed deviation from the best-fit circle (mm). 0.02 mm is a safe default.");
	auto *arcTolLabel = new QLabel("Arc fit tolerance", content);
	arcTol->setEnabled(settings.enableArcOptimize);
	arcTolLabel->setEnabled(settings.enableArcOptimize);
	form->addRow(arcTolLabel, arcTol);
	QObject::connect(arcOpt, &QCheckBox::toggled, &dlg, [arcTol, arcTolLabel](bool checked) {
		arcTol->setEnabled(checked);
		arcTolLabel->setEnabled(checked);
	});

	auto *pathOpt = new QComboBox(content);
	pathOpt->addItem("Off", int(laserapp::PathOptimizeMode::Off));
	pathOpt->addItem("Greedy (fast)", int(laserapp::PathOptimizeMode::Greedy));
	pathOpt->addItem("Greedy + 2-opt (better)", int(laserapp::PathOptimizeMode::GreedyTwoOpt));
	pathOpt->addItem("Multi-start + 2-opt (best)", int(laserapp::PathOptimizeMode::MultiStartTwoOpt));
	pathOpt->addItem("Exact TSP (small jobs)", int(laserapp::PathOptimizeMode::ExactTsp));
	pathOpt->addItem("Greedy look-ahead (slower)", int(laserapp::PathOptimizeMode::GreedyLookahead));
	pathOpt->setCurrentIndex(pathOpt->findData(int(settings.pathOptimizeMode)));
	if (pathOpt->currentIndex() < 0) pathOpt->setCurrentIndex(1);
	form->addRow("Path optimization", pathOpt);

	auto *multiStarts = new QSpinBox(content);
	multiStarts->setRange(1, 64);
	multiStarts->setValue(std::clamp(settings.pathOptimizeMultiStarts, 1, 64));
	auto *multiStartsLabel = new QLabel("Multi-start tries", content);
	form->addRow(multiStartsLabel, multiStarts);

	auto *exactMax = new QSpinBox(content);
	exactMax->setRange(4, 24);
	exactMax->setValue(std::clamp(settings.pathOptimizeExactMaxShapes, 4, 24));
	exactMax->setToolTip("Max shapes for exact TSP (Held-Karp). Values above 20 use significant memory.");
	auto *exactMaxLabel = new QLabel("Exact TSP max shapes", content);
	form->addRow(exactMaxLabel, exactMax);

	auto *lookahead = new QSpinBox(content);
	lookahead->setRange(1, 3);
	lookahead->setValue(std::clamp(settings.pathOptimizeLookahead > 0 ? settings.pathOptimizeLookahead : 2, 1, 3));
	lookahead->setToolTip("Look-ahead depth: 1 = fast, 3 = slow but better. Evaluates next k moves.");
	auto *lookaheadLabel = new QLabel("Look-ahead depth (k)", content);
	form->addRow(lookaheadLabel, lookahead);

	auto *optReverse = new QCheckBox("Allow reversing paths (when optimizing)", content);
	optReverse->setChecked(settings.optimizeAllowReverse);
	form->addRow("", optReverse);

	auto *optInnerFirst = new QCheckBox("Cut inner holes before outer boundaries", content);
	optInnerFirst->setChecked(settings.optimizeInnerBeforeOuter);
	optInnerFirst->setToolTip("Prevents parts from moving during cutting by completing inner holes first");
	form->addRow("", optInnerFirst);

	auto *passesPerShape = new QCheckBox("Complete all passes per shape", content);
	passesPerShape->setChecked(settings.passesPerShape);
	form->addRow("", passesPerShape);

	auto *maxOnSec = new QDoubleSpinBox(content);
	maxOnSec->setDecimals(1);
	maxOnSec->setRange(0.0, 36000.0);
	maxOnSec->setSingleStep(1.0);
	maxOnSec->setSuffix(" s");
	maxOnSec->setValue(settings.maxContinuousLaserOnSec);
	form->addRow("Max continuous laser on", maxOnSec);

	form->addRow(new QLabel("<b>Custom G-code</b>", content), new QWidget(content));

	auto *startGcodeEdit = new QPlainTextEdit(content);
	startGcodeEdit->setPlaceholderText(QStringLiteral("Optional start G-code (one command per line)"));
	startGcodeEdit->setPlainText(settings.startGcode);
	startGcodeEdit->setMinimumHeight(80);
	form->addRow("Start G-code", startGcodeEdit);

	auto *endGcodeEdit = new QPlainTextEdit(content);
	endGcodeEdit->setPlaceholderText(QStringLiteral("Optional end G-code (one command per line)"));
	endGcodeEdit->setPlainText(settings.endGcode);
	endGcodeEdit->setMinimumHeight(80);
	form->addRow("End G-code", endGcodeEdit);

	auto *fillBidi = new QCheckBox("Fill scan: forward + back (faster)", content);
	fillBidi->setChecked(settings.fillBidirectional);
	form->addRow("", fillBidi);

	// --- Job Origin & Start From ---
	form->addRow(new QLabel("<b>Job Origin / Start Position</b>", content), new QWidget(content));

	auto *startFrom = new QComboBox(content);
	startFrom->addItem("Absolute Coords", int(laserapp::StartFrom::AbsoluteCoords));
	startFrom->addItem("Current Position", int(laserapp::StartFrom::CurrentPosition));
	startFrom->addItem("User Origin", int(laserapp::StartFrom::UserOrigin));
	startFrom->setCurrentIndex(startFrom->findData(int(settings.startFrom)));
	if (startFrom->currentIndex() < 0) startFrom->setCurrentIndex(0);
	startFrom->setToolTip("Absolute: use machine coords. Current: laser head is at job origin. User: custom origin.");
	form->addRow("Start From", startFrom);

	auto *jobOrigin = new QComboBox(content);
	jobOrigin->addItem("Top-Left", int(laserapp::JobOrigin::TopLeft));
	jobOrigin->addItem("Top-Center", int(laserapp::JobOrigin::Top));
	jobOrigin->addItem("Top-Right", int(laserapp::JobOrigin::TopRight));
	jobOrigin->addItem("Center-Left", int(laserapp::JobOrigin::Left));
	jobOrigin->addItem("Center", int(laserapp::JobOrigin::Center));
	jobOrigin->addItem("Center-Right", int(laserapp::JobOrigin::Right));
	jobOrigin->addItem("Bottom-Left", int(laserapp::JobOrigin::BottomLeft));
	jobOrigin->addItem("Bottom-Center", int(laserapp::JobOrigin::Bottom));
	jobOrigin->addItem("Bottom-Right", int(laserapp::JobOrigin::BottomRight));
	jobOrigin->setCurrentIndex(jobOrigin->findData(int(settings.jobOrigin)));
	if (jobOrigin->currentIndex() < 0) jobOrigin->setCurrentIndex(4); // Center default
	jobOrigin->setToolTip("Which corner/center of the job bounds is aligned to the start position.");
	form->addRow("Job Origin", jobOrigin);

	auto *userOriginX = new QDoubleSpinBox(content);
	userOriginX->setDecimals(3);
	userOriginX->setRange(-10000.0, 10000.0);
	userOriginX->setValue(settings.userOriginX);
	userOriginX->setSuffix(" mm");
	auto *userOriginY = new QDoubleSpinBox(content);
	userOriginY->setDecimals(3);
	userOriginY->setRange(-10000.0, 10000.0);
	userOriginY->setValue(settings.userOriginY);
	userOriginY->setSuffix(" mm");
	auto *userOriginLayout = new QHBoxLayout();
	userOriginLayout->addWidget(new QLabel("X:", content));
	userOriginLayout->addWidget(userOriginX);
	userOriginLayout->addWidget(new QLabel("Y:", content));
	userOriginLayout->addWidget(userOriginY);
	userOriginLayout->addStretch(1);
	auto *userOriginLabel = new QLabel("User Origin", content);
	form->addRow(userOriginLabel, userOriginLayout);

	auto updateUserOriginVisibility = [&]() {
		bool showUserOrigin = (laserapp::StartFrom(startFrom->currentData().toInt()) == laserapp::StartFrom::UserOrigin);
		userOriginLabel->setVisible(showUserOrigin);
		userOriginX->setVisible(showUserOrigin);
		userOriginY->setVisible(showUserOrigin);
		bool showJobOrigin = (laserapp::StartFrom(startFrom->currentData().toInt()) != laserapp::StartFrom::AbsoluteCoords);
		jobOrigin->setEnabled(showJobOrigin);
	};
	QObject::connect(startFrom, &QComboBox::currentIndexChanged, &dlg, [&](int) { updateUserOriginVisibility(); });
	updateUserOriginVisibility();

	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
	outer->addWidget(buttons);
	QObject::connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
	QObject::connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);

	auto setRowVisible = [&](QWidget *label, QWidget *field, bool visible) {
		if (label) label->setVisible(visible);
		if (field) field->setVisible(visible);
	};
	auto updatePathOptEnables = [&]() {
		const auto mode = laserapp::PathOptimizeMode(pathOpt->currentData().toInt());
		const bool showMulti = (mode == laserapp::PathOptimizeMode::MultiStartTwoOpt);
		const bool showExact = (mode == laserapp::PathOptimizeMode::ExactTsp);
		const bool showLookahead = (mode == laserapp::PathOptimizeMode::GreedyLookahead);
		const bool optEnabled = (mode != laserapp::PathOptimizeMode::Off);
		setRowVisible(multiStartsLabel, multiStarts, showMulti);
		setRowVisible(exactMaxLabel, exactMax, showExact);
		setRowVisible(lookaheadLabel, lookahead, showLookahead);
		optReverse->setEnabled(optEnabled);
		optInnerFirst->setEnabled(optEnabled);
	};
	QObject::connect(pathOpt, &QComboBox::currentIndexChanged, &dlg, [&](int) { updatePathOptEnables(); });
	updatePathOptEnables();

	applyCompactValueInputs(content);

	if (dlg.exec() != QDialog::Accepted) {
		return false;
	}

	settings.useM4DynamicPower = m4->isChecked();
	settings.invertY = invertY->isChecked();
	settings.circleSegments = circleSeg->value();
	settings.simplifyEpsilon = simp->value();
	settings.enableArcOptimize = arcOpt->isChecked();
	settings.arcOptimizeTolerance = arcTol->value();
	settings.pathOptimizeMode = laserapp::PathOptimizeMode(pathOpt->currentData().toInt());
	settings.pathOptimizeMultiStarts = multiStarts->value();
	settings.pathOptimizeExactMaxShapes = exactMax->value();
	settings.pathOptimizeLookahead = lookahead->value();
	settings.optimizeAllowReverse = optReverse->isChecked();
	settings.optimizeInnerBeforeOuter = optInnerFirst->isChecked();
	settings.passesPerShape = passesPerShape->isChecked();
	settings.maxContinuousLaserOnSec = maxOnSec->value();
	settings.startGcode = startGcodeEdit->toPlainText();
	settings.endGcode = endGcodeEdit->toPlainText();
	settings.fillBidirectional = fillBidi->isChecked();
	settings.startFrom = laserapp::StartFrom(startFrom->currentData().toInt());
	settings.jobOrigin = laserapp::JobOrigin(jobOrigin->currentData().toInt());
	settings.userOriginX = userOriginX->value();
	settings.userOriginY = userOriginY->value();
	saveMachineType();
	return true;
}

void MainWindow::setDocumentUnits(DocumentUnits u) {

		documentUnits_ = u;

		if (unitsMmAction_) unitsMmAction_->setChecked(documentUnits_ == DocumentUnits::Millimeters);

		if (unitsInAction_) unitsInAction_->setChecked(documentUnits_ == DocumentUnits::Inches);

		// Update suffixes on transform spin boxes to match active unit.
		const QString suffix = (documentUnits_ == DocumentUnits::Inches)
			? QStringLiteral(" in") : QStringLiteral(" mm");
		for (auto *spin : {selXSpin_, selYSpin_, selWidthSpin_, selHeightSpin_}) {
			if (spin) spin->setSuffix(suffix);
		}

		if (filletRadiusSpin_) {
			filletRadiusSpin_->setSuffix(suffix);
		}

		if (measureStatusLabel_) {
			measureStatusLabel_->setText(QString("Measure: %1 %2")
				.arg(0.0, 0, 'f', 3)
				.arg(statusUnitSuffix()));
		}

		QSettings s;

		s.setValue(kDocumentUnitsKey, (documentUnits_ == DocumentUnits::Inches) ? 1 : 0);

	}
