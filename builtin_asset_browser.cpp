// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "builtin_asset_browser.h"
#include "cloud_library_client.h"

#include <QHBoxLayout>
#include <QJsonDocument>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QListWidgetItem>
#include <QPainter>
#include <QSvgRenderer>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

namespace laserapp {

BuiltinAssetBrowser::BuiltinAssetBrowser(QWidget *parent)
	: QWidget(parent),
	  searchTimer_(new QTimer(this))
{
	searchTimer_->setSingleShot(true);
	searchTimer_->setInterval(250);
	connect(searchTimer_, &QTimer::timeout, this, &BuiltinAssetBrowser::onSearchChanged);

	auto *root = new QVBoxLayout(this);
	root->setContentsMargins(6, 6, 6, 6);
	root->setSpacing(6);

	// Search row
	auto *searchRow = new QHBoxLayout;
	searchRow->setSpacing(4);
	searchEdit_ = new QLineEdit(this);
	searchEdit_->setPlaceholderText(QStringLiteral("Search shapes, icons..."));
	searchEdit_->setClearButtonEnabled(true);
	connect(searchEdit_, &QLineEdit::textChanged, this, [this]() {
		searchTimer_->start();
	});
	searchRow->addWidget(searchEdit_, 1);
	countLabel_ = new QLabel(this);
	countLabel_->setStyleSheet(QStringLiteral("color: #64748b; font-size: 11px;"));
	searchRow->addWidget(countLabel_);
	root->addLayout(searchRow);

	// Category bar (scrollable pills)
	auto *catWidget = new QWidget(this);
	categoryBar_ = new QHBoxLayout(catWidget);
	categoryBar_->setContentsMargins(0, 0, 0, 0);
	categoryBar_->setSpacing(4);
	categoryBar_->addStretch();
	root->addWidget(catWidget);

	// Grid
	grid_ = new QListWidget(this);
	grid_->setViewMode(QListWidget::IconMode);
	grid_->setIconSize(QSize(64, 64));
	grid_->setGridSize(QSize(80, 90));
	grid_->setResizeMode(QListWidget::Adjust);
	grid_->setMovement(QListWidget::Static);
	grid_->setSelectionMode(QListWidget::SingleSelection);
	grid_->setDragEnabled(false);
	grid_->setWordWrap(true);
	grid_->setSpacing(4);
	grid_->setStyleSheet(QStringLiteral(
		"QListWidget { background: transparent; border: none; }"
		"QListWidget::item { background: rgba(30,41,59,0.7); border-radius: 6px; padding: 4px; }"
		"QListWidget::item:hover { background: rgba(56,189,248,0.15); }"
		"QListWidget::item:selected { background: rgba(56,189,248,0.25); border: 1px solid #38bdf8; }"
	));
	connect(grid_, &QListWidget::itemClicked, this, &BuiltinAssetBrowser::onItemClicked);
	root->addWidget(grid_, 1);

	// Status
	statusLabel_ = new QLabel(this);
	statusLabel_->setStyleSheet(QStringLiteral("color: #94a3b8; font-size: 11px;"));
	statusLabel_->setAlignment(Qt::AlignCenter);
	root->addWidget(statusLabel_);
}

void BuiltinAssetBrowser::setCloudClient(CloudLibraryClient *client) {
	if (client_ == client)
		return;

	if (client_) {
		disconnect(client_, &CloudLibraryClient::builtinAssetsFetched, this, nullptr);
	}
	client_ = client;
	if (client_) {
		connect(client_, &CloudLibraryClient::builtinAssetsFetched,
			this, [this](const QJsonArray &items, int total, const QJsonArray &categories) {
				allItems_ = items;
				categoryMeta_ = categories;
				buildCategoryBar();
				populateGrid(items);
				countLabel_->setText(QStringLiteral("%1 assets").arg(total));
				statusLabel_->clear();
			});
	}
}

void BuiltinAssetBrowser::refresh() {
	if (!client_) {
		statusLabel_->setText(QStringLiteral("Not connected"));
		return;
	}
	statusLabel_->setText(QStringLiteral("Loading..."));
	grid_->clear();
	client_->fetchBuiltinAssets(searchEdit_->text().trimmed(), activeCategory_);
}

void BuiltinAssetBrowser::buildCategoryBar() {
	// Clear existing buttons
	while (categoryBar_->count() > 1) {
		auto *item = categoryBar_->takeAt(0);
		if (item->widget())
			item->widget()->deleteLater();
		delete item;
	}

	// "All" button
	auto *allBtn = new QToolButton(this);
	allBtn->setText(QStringLiteral("All"));
	allBtn->setCheckable(true);
	allBtn->setChecked(activeCategory_.isEmpty() || activeCategory_ == QStringLiteral("all"));
	allBtn->setStyleSheet(QStringLiteral(
		"QToolButton { background: rgba(30,41,59,0.8); color: #cbd5e1; border: 1px solid #334155;"
		" border-radius: 10px; padding: 2px 10px; font-size: 11px; }"
		"QToolButton:checked { background: #38bdf8; color: #0f172a; border-color: #38bdf8; }"
		"QToolButton:hover { background: rgba(56,189,248,0.2); }"
	));
	connect(allBtn, &QToolButton::clicked, this, [this]() { onCategoryClicked(QString()); });
	categoryBar_->insertWidget(categoryBar_->count() - 1, allBtn);

	// Dynamic category buttons
	for (int i = 0; i < categoryMeta_.size(); ++i) {
		const QJsonObject cat = categoryMeta_[i].toObject();
		const QString catId = cat.value(QStringLiteral("id")).toString();
		const int count = cat.value(QStringLiteral("count")).toInt();

		auto *btn = new QToolButton(this);
		btn->setText(QStringLiteral("%1 (%2)").arg(
			catId.left(1).toUpper() + catId.mid(1), QString::number(count)));
		btn->setCheckable(true);
		btn->setChecked(catId == activeCategory_);
		btn->setStyleSheet(allBtn->styleSheet());
		connect(btn, &QToolButton::clicked, this, [this, catId]() { onCategoryClicked(catId); });
		categoryBar_->insertWidget(categoryBar_->count() - 1, btn);
	}
}

void BuiltinAssetBrowser::onCategoryClicked(const QString &catId) {
	activeCategory_ = catId;
	rebuildGrid();
}

void BuiltinAssetBrowser::rebuildGrid() {
	if (!client_)
		return;
	statusLabel_->setText(QStringLiteral("Searching..."));
	client_->fetchBuiltinAssets(searchEdit_->text().trimmed(), activeCategory_);
}

void BuiltinAssetBrowser::onSearchChanged() {
	rebuildGrid();
}

void BuiltinAssetBrowser::onItemClicked(QListWidgetItem *item) {
	if (!item)
		return;
	const QJsonObject asset = item->data(Qt::UserRole).toJsonObject();
	if (!asset.isEmpty()) {
		emit assetInsertRequested(asset);
	}
}

void BuiltinAssetBrowser::populateGrid(const QJsonArray &items) {
	grid_->clear();
	for (int i = 0; i < items.size(); ++i) {
		const QJsonObject asset = items[i].toObject();
		const QString name = asset.value(QStringLiteral("name")).toString();
		const bool isText = asset.value(QStringLiteral("isText")).toBool();

		auto *item = new QListWidgetItem(grid_);
		item->setText(name);
		item->setData(Qt::UserRole, asset);
		item->setToolTip(name);

		if (!isText) {
			const QString svgMarkup = asset.value(QStringLiteral("svg")).toString();
			if (!svgMarkup.isEmpty()) {
				item->setIcon(QIcon(renderSvgThumbnail(svgMarkup, 64)));
			}
		} else {
			// Text preset — show "T" icon
			QPixmap px(64, 64);
			px.fill(Qt::transparent);
			QPainter p(&px);
			p.setRenderHint(QPainter::Antialiasing, true);
			p.setPen(QColor(56, 189, 248));
			QFont f;
			f.setPixelSize(36);
			f.setBold(true);
			p.setFont(f);
			p.drawText(px.rect(), Qt::AlignCenter, QStringLiteral("T"));
			p.end();
			item->setIcon(QIcon(px));
		}
	}
	countLabel_->setText(QStringLiteral("%1 assets").arg(items.size()));
}

QPixmap BuiltinAssetBrowser::renderSvgThumbnail(const QString &svgMarkup, int size) const {
	const QString fullSvg = QStringLiteral(
		"<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 48 48\" width=\"%1\" height=\"%1\">"
		"%2</svg>")
		.arg(size)
		.arg(QString(svgMarkup).replace(QStringLiteral("currentColor"), QStringLiteral("#38bdf8")));

	QPixmap px(size, size);
	px.fill(Qt::transparent);

	QSvgRenderer renderer(fullSvg.toUtf8());
	if (renderer.isValid()) {
		QPainter p(&px);
		p.setRenderHint(QPainter::Antialiasing, true);
		renderer.render(&p);
		p.end();
	}
	return px;
}

} // namespace laserapp
