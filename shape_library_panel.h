// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#ifndef SHAPE_LIBRARY_PANEL_H
#define SHAPE_LIBRARY_PANEL_H

#include <QWidget>
#include <QLineEdit>
#include <QListWidget>
#include <QComboBox>
#include <QString>
#include <QVector>
#include <QPainterPath>
#include <QIcon>
#include <QLabel>
#include <QStackedLayout>

namespace laserapp {

struct ShapeAsset {
	QString name;
	QString category;
	QString filePath;  // Absolute path to SVG file
	QString tags;      // Searchable tags
	bool isCustom;     // True if from user_shapes folder
	QIcon thumbnail;   // Cached thumbnail
	QPainterPath path; // Cached painter path
};

/**
 * @brief Modern shape library panel with search and custom assets support.
 * 
 * Features:
 * - Grid view with thumbnails
 * - Search by name/tags
 * - Category filtering
 * - Built-in shapes from shapes/ folder
 * - Custom user shapes from user_shapes/ folder
 * - Drag-and-drop to add custom SVGs
 */
class ShapeLibraryPanel : public QWidget {
	Q_OBJECT
public:
	explicit ShapeLibraryPanel(QWidget *parent = nullptr);
	
	/// Reload all shapes from disk
	void refreshLibrary();
	
	/// Get the currently selected shape asset (nullptr if none)
	const ShapeAsset* selectedShape() const;

signals:
	/// Emitted when user double-clicks a shape to insert it
	void shapeInsertRequested(const ShapeAsset &shape);

protected:
	void dragEnterEvent(QDragEnterEvent *event) override;
	void dropEvent(QDropEvent *event) override;

private slots:
	void onSearchTextChanged(const QString &text);
	void onCategoryChanged(int index);
	void onShapeDoubleClicked(QListWidgetItem *item);
	void onImportCustomShapeClicked();

private:
	void loadShapesFromDirectory(const QString &dirPath, bool isCustom);
	void rebuildShapeList();
	QIcon createThumbnail(const QString &svgPath, int size);
	QPainterPath loadPathFromSvg(const QString &svgPath);
	QString extractCategoryFromPath(const QString &filePath);
	
	QLineEdit *searchEdit_ = nullptr;
	QComboBox *categoryCombo_ = nullptr;
	QListWidget *shapeList_ = nullptr;
	QLabel *emptyLabel_ = nullptr;
	QStackedLayout *listStack_ = nullptr;
	
	QVector<ShapeAsset> allShapes_;
	QVector<ShapeAsset> filteredShapes_;
	
	QString builtInShapesDir_;
	QString customShapesDir_;
};

} // namespace laserapp

#endif // SHAPE_LIBRARY_PANEL_H
