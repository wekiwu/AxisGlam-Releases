// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "shape_library_panel.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QPushButton>
#include <QLabel>
#include <QDir>
#include <QFileInfo>
#include <QDirIterator>
#include <QFileDialog>
#include <QCoreApplication>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QMimeData>
#include <QStandardPaths>
#include <QSvgRenderer>
#include <QPainter>
#include <QPixmap>
#include <QXmlStreamReader>
#include <QFile>
#include <QMessageBox>

namespace laserapp {

ShapeLibraryPanel::ShapeLibraryPanel(QWidget *parent)
	: QWidget(parent) {
	
	// Determine shape directories
	builtInShapesDir_ = QCoreApplication::applicationDirPath() + "/shapes";
	if (!QDir(builtInShapesDir_).exists()) {
		const QString appDir = QCoreApplication::applicationDirPath();
		const QStringList fallbacks = {
			appDir + "/../shapes",
			appDir + "/../../shapes"
		};
		for (const auto &candidate : fallbacks) {
			if (QDir(candidate).exists()) {
				builtInShapesDir_ = QDir(candidate).absolutePath();
				break;
			}
		}
	}
	customShapesDir_ = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/user_shapes";
	
	// Ensure custom shapes directory exists
	QDir().mkpath(customShapesDir_);
	
	// Enable drag-and-drop
	setAcceptDrops(true);
	
	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(8, 8, 8, 8);
	layout->setSpacing(8);
	
	// === Search Bar ===
	searchEdit_ = new QLineEdit(this);
	searchEdit_->setPlaceholderText("Search shapes...");
	searchEdit_->setStyleSheet(
		"QLineEdit { "
		"  background: rgba(0, 0, 0, 0.3); "
		"  border: 1px solid rgba(100, 180, 255, 0.3); "
		"  border-radius: 4px; "
		"  padding: 6px 8px; "
		"  color: #ddd; "
		"  font-size: 11px; "
		"} "
		"QLineEdit:focus { "
		"  border: 1px solid rgba(100, 180, 255, 0.6); "
		"}");
	layout->addWidget(searchEdit_);
	
	connect(searchEdit_, &QLineEdit::textChanged, this, &ShapeLibraryPanel::onSearchTextChanged);
	
	// === Category Filter ===
	auto *filterRow = new QHBoxLayout();
	filterRow->setSpacing(6);
	
	auto *catLabel = new QLabel("Category:", this);
	catLabel->setStyleSheet("QLabel { font-size: 10px; color: rgba(200, 200, 200, 0.8); }");
	filterRow->addWidget(catLabel);
	
	categoryCombo_ = new QComboBox(this);
	categoryCombo_->addItem("All");
	categoryCombo_->setStyleSheet(
		"QComboBox { "
		"  background: rgba(0, 0, 0, 0.3); "
		"  border: 1px solid rgba(100, 180, 255, 0.3); "
		"  border-radius: 4px; "
		"  padding: 4px 8px; "
		"  color: #ddd; "
		"  font-size: 10px; "
		"} "
		"QComboBox:hover { "
		"  border: 1px solid rgba(100, 180, 255, 0.5); "
		"} "
		"QComboBox::drop-down { border: none; width: 20px; } "
		"QComboBox::down-arrow { "
		"  image: none; "
		"  border-left: 3px solid transparent; "
		"  border-right: 3px solid transparent; "
		"  border-top: 4px solid rgba(100, 180, 255, 0.8); "
		"  width: 0; height: 0; margin-right: 6px; "
		"}");
	filterRow->addWidget(categoryCombo_);
	filterRow->addStretch();
	
	connect(categoryCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged), 
			this, &ShapeLibraryPanel::onCategoryChanged);
	
	layout->addLayout(filterRow);
	
	// === Shape Grid ===
	shapeList_ = new QListWidget(this);
	shapeList_->setViewMode(QListView::IconMode);
	shapeList_->setIconSize(QSize(56, 56));
	shapeList_->setGridSize(QSize(70, 80));
	shapeList_->setResizeMode(QListView::Adjust);
	shapeList_->setMovement(QListView::Static);
	shapeList_->setStyleSheet(
		"QListWidget { "
		"  background: rgba(0, 0, 0, 0.2); "
		"  border: 1px solid rgba(100, 180, 255, 0.2); "
		"  border-radius: 6px; "
		"  padding: 4px; "
		"} "
		"QListWidget::item { "
		"  background: rgba(0, 0, 0, 0.4); "
		"  border: 1px solid rgba(100, 180, 255, 0.15); "
		"  border-radius: 4px; "
		"  padding: 4px; "
		"  margin: 2px; "
		"} "
		"QListWidget::item:hover { "
		"  background: rgba(100, 180, 255, 0.15); "
		"  border: 1px solid rgba(100, 180, 255, 0.4); "
		"} "
		"QListWidget::item:selected { "
		"  background: rgba(100, 180, 255, 0.25); "
		"  border: 1px solid rgba(100, 180, 255, 0.6); "
		"}");

	auto *listContainer = new QWidget(this);
	listStack_ = new QStackedLayout(listContainer);
	listStack_->setContentsMargins(0, 0, 0, 0);
	listStack_->addWidget(shapeList_);

	emptyLabel_ = new QLabel("No shapes found.\nDrop SVGs here or use Import Custom SVG...", listContainer);
	emptyLabel_->setAlignment(Qt::AlignCenter);
	emptyLabel_->setStyleSheet(
		"QLabel { "
		"  color: rgba(180, 200, 220, 0.75); "
		"  font-size: 11px; "
		"  background: transparent; "
		"  padding: 12px; "
		"}");
	listStack_->addWidget(emptyLabel_);

	layout->addWidget(listContainer, 1);
	
	connect(shapeList_, &QListWidget::itemDoubleClicked, 
			this, &ShapeLibraryPanel::onShapeDoubleClicked);
	
	// === Import Button ===
	auto *importBtn = new QPushButton("Import Custom SVG...", this);
	importBtn->setStyleSheet(
		"QPushButton { "
		"  background: rgba(100, 180, 255, 0.15); "
		"  border: 1px solid rgba(100, 180, 255, 0.4); "
		"  border-radius: 5px; "
		"  padding: 8px 12px; "
		"  color: rgba(200, 220, 255, 0.95); "
		"  font-size: 11px; "
		"  font-weight: 600; "
		"} "
		"QPushButton:hover { "
		"  background: rgba(100, 180, 255, 0.25); "
		"  border: 1px solid rgba(100, 180, 255, 0.6); "
		"} "
		"QPushButton:pressed { "
		"  background: rgba(100, 180, 255, 0.35); "
		"}");
	layout->addWidget(importBtn);
	
	connect(importBtn, &QPushButton::clicked, this, &ShapeLibraryPanel::onImportCustomShapeClicked);
	
	// Initial load
	refreshLibrary();
}

void ShapeLibraryPanel::refreshLibrary() {
	allShapes_.clear();
	
	// Load built-in shapes
	loadShapesFromDirectory(builtInShapesDir_, false);
	
	// Load custom user shapes
	loadShapesFromDirectory(customShapesDir_, true);
	
	// Rebuild category list
	QSet<QString> categories;
	categories.insert("All");
	for (const auto &shape : allShapes_) {
		if (!shape.category.isEmpty()) {
			categories.insert(shape.category);
		}
	}
	
	categoryCombo_->clear();
	QStringList catList = categories.values();
	catList.sort();
	categoryCombo_->addItems(catList);
	
	// Rebuild display
	rebuildShapeList();
}

void ShapeLibraryPanel::loadShapesFromDirectory(const QString &dirPath, bool isCustom) {
	QDir dir(dirPath);
	if (!dir.exists()) return;
	
	QDirIterator it(dirPath, {"*.svg"}, QDir::Files, QDirIterator::Subdirectories);
	while (it.hasNext()) {
		const QFileInfo fileInfo(it.next());
		ShapeAsset asset;
		asset.filePath = fileInfo.absoluteFilePath();
		asset.name = fileInfo.baseName().replace('_', ' ').replace('-', ' ');
		asset.isCustom = isCustom;
		asset.category = isCustom ? "Custom" : extractCategoryFromPath(fileInfo.absoluteFilePath());
		asset.tags = asset.name.toLower();
		asset.thumbnail = createThumbnail(asset.filePath, 56);
		asset.path = loadPathFromSvg(asset.filePath);
		
		allShapes_.append(asset);
	}
}

QString ShapeLibraryPanel::extractCategoryFromPath(const QString &filePath) {
	// Extract category from folder structure: shapes/category/file.svg
	QFileInfo info(filePath);
	QDir parentDir = info.dir();
	QString parentName = parentDir.dirName();
	
	if (parentName != "shapes" && !parentName.isEmpty()) {
		return parentName.replace('_', ' ').replace('-', ' ');
	}
	
	return "General";
}

QIcon ShapeLibraryPanel::createThumbnail(const QString &svgPath, int size) {
	QSvgRenderer renderer(svgPath);
	if (!renderer.isValid()) {
		return QIcon();
	}
	
	QPixmap pixmap(size, size);
	pixmap.fill(Qt::transparent);
	
	QPainter painter(&pixmap);
	painter.setRenderHint(QPainter::Antialiasing);
	painter.setRenderHint(QPainter::SmoothPixmapTransform);
	
	// Center and fit the SVG
	QRectF defaultSize = renderer.viewBoxF();
	if (defaultSize.isEmpty()) {
		defaultSize = QRectF(0, 0, renderer.defaultSize().width(), renderer.defaultSize().height());
	}
	
	double scale = qMin(size / defaultSize.width(), size / defaultSize.height()) * 0.9;
	QRectF targetRect(0, 0, defaultSize.width() * scale, defaultSize.height() * scale);
	targetRect.moveCenter(QPointF(size / 2.0, size / 2.0));
	
	renderer.render(&painter, targetRect);
	
	return QIcon(pixmap);
}

QPainterPath ShapeLibraryPanel::loadPathFromSvg(const QString &svgPath) {
	// Simple SVG path extraction - for more complex SVGs, you may need a full parser
	QPainterPath path;
	
	QFile file(svgPath);
	if (!file.open(QIODevice::ReadOnly)) {
		return path;
	}
	
	QXmlStreamReader xml(&file);
	while (!xml.atEnd()) {
		xml.readNext();
		if (xml.isStartElement() && xml.name() == QLatin1String("path")) {
			QString d = xml.attributes().value("d").toString();
			// Note: You may want to use a proper SVG path parser here
			// For now, this is a placeholder - the actual rendering uses QSvgRenderer
		}
	}
	
	// For now, return empty path - the SVG file itself will be used for rendering
	return path;
}

void ShapeLibraryPanel::rebuildShapeList() {
	shapeList_->clear();
	filteredShapes_.clear();
	
	QString searchText = searchEdit_->text().toLower();
	QString selectedCategory = categoryCombo_->currentText();
	
	for (const ShapeAsset &shape : allShapes_) {
		// Filter by search
		if (!searchText.isEmpty() && !shape.tags.contains(searchText)) {
			continue;
		}
		
		// Filter by category
		if (selectedCategory != "All" && shape.category != selectedCategory) {
			continue;
		}
		
		filteredShapes_.append(shape);
		
		auto *item = new QListWidgetItem(shape.thumbnail, shape.name);
		item->setData(Qt::UserRole, filteredShapes_.size() - 1);  // Store index
		item->setToolTip(QString("%1\nCategory: %2%3")
			.arg(shape.name)
			.arg(shape.category)
			.arg(shape.isCustom ? "\n(Custom)" : ""));
		shapeList_->addItem(item);
	}

	if (listStack_) {
		listStack_->setCurrentWidget(filteredShapes_.isEmpty() ? static_cast<QWidget*>(emptyLabel_) : static_cast<QWidget*>(shapeList_));
	}
}

const ShapeAsset* ShapeLibraryPanel::selectedShape() const {
	auto *item = shapeList_->currentItem();
	if (!item) return nullptr;
	
	int idx = item->data(Qt::UserRole).toInt();
	if (idx < 0 || idx >= filteredShapes_.size()) return nullptr;
	
	return &filteredShapes_[idx];
}

void ShapeLibraryPanel::onSearchTextChanged(const QString &text) {
	Q_UNUSED(text);
	rebuildShapeList();
}

void ShapeLibraryPanel::onCategoryChanged(int index) {
	Q_UNUSED(index);
	rebuildShapeList();
}

void ShapeLibraryPanel::onShapeDoubleClicked(QListWidgetItem *item) {
	int idx = item->data(Qt::UserRole).toInt();
	if (idx < 0 || idx >= filteredShapes_.size()) return;
	
	emit shapeInsertRequested(filteredShapes_[idx]);
}

void ShapeLibraryPanel::onImportCustomShapeClicked() {
	QStringList files = QFileDialog::getOpenFileNames(
		this,
		"Import Custom SVG Shapes",
		QString(),
		"SVG Files (*.svg);;All Files (*.*)"
	);
	
	for (const QString &file : files) {
		QFileInfo srcInfo(file);
		QString destPath = customShapesDir_ + "/" + srcInfo.fileName();
		
		// Copy to custom shapes directory
		if (QFile::exists(destPath)) {
			QFile::remove(destPath);  // Overwrite existing
		}
		
		if (QFile::copy(file, destPath)) {
			// Successfully imported
		}
	}
	
	if (!files.isEmpty()) {
		refreshLibrary();
		QMessageBox::information(this, "Import Complete", 
			QString("Successfully imported %1 shape(s) to your custom library.").arg(files.size()));
	}
}

void ShapeLibraryPanel::dragEnterEvent(QDragEnterEvent *event) {
	if (event->mimeData()->hasUrls()) {
		// Check if any URLs are SVG files
		for (const QUrl &url : event->mimeData()->urls()) {
			if (url.toLocalFile().endsWith(".svg", Qt::CaseInsensitive)) {
				event->acceptProposedAction();
				return;
			}
		}
	}
}

void ShapeLibraryPanel::dropEvent(QDropEvent *event) {
	QStringList imported;
	
	for (const QUrl &url : event->mimeData()->urls()) {
		QString filePath = url.toLocalFile();
		if (!filePath.endsWith(".svg", Qt::CaseInsensitive)) continue;
		
		QFileInfo srcInfo(filePath);
		QString destPath = customShapesDir_ + "/" + srcInfo.fileName();
		
		if (QFile::exists(destPath)) {
			QFile::remove(destPath);
		}
		
		if (QFile::copy(filePath, destPath)) {
			imported.append(srcInfo.fileName());
		}
	}
	
	if (!imported.isEmpty()) {
		refreshLibrary();
		event->acceptProposedAction();
	}
}

} // namespace laserapp
