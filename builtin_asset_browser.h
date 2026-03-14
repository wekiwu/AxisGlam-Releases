// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include <QWidget>
#include <QJsonArray>
#include <QJsonObject>
#include <QPixmap>
#include <QVector>

class QLineEdit;
class QLabel;
class QListWidget;
class QListWidgetItem;
class QToolButton;
class QHBoxLayout;
class QTimer;

namespace laserapp {

class CloudLibraryClient;

class BuiltinAssetBrowser : public QWidget {
	Q_OBJECT
public:
	explicit BuiltinAssetBrowser(QWidget *parent = nullptr);

	void setCloudClient(CloudLibraryClient *client);

signals:
	void assetInsertRequested(const QJsonObject &asset);

public slots:
	void refresh();

private:
	void buildCategoryBar();
	void rebuildGrid();
	void onCategoryClicked(const QString &catId);
	void onSearchChanged();
	void onItemClicked(QListWidgetItem *item);
	void populateGrid(const QJsonArray &items);
	QPixmap renderSvgThumbnail(const QString &svgMarkup, int size) const;

	CloudLibraryClient *client_ = nullptr;
	QLineEdit *searchEdit_ = nullptr;
	QLabel *countLabel_ = nullptr;
	QHBoxLayout *categoryBar_ = nullptr;
	QListWidget *grid_ = nullptr;
	QLabel *statusLabel_ = nullptr;
	QTimer *searchTimer_ = nullptr;
	QString activeCategory_;
	QJsonArray allItems_;
	QJsonArray categoryMeta_;
};

} // namespace laserapp
