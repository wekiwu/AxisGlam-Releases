// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "materials_library_compartment.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QStyle>
#include <QApplication>

MaterialsLibraryCompartment::MaterialsLibraryCompartment(QWidget *parent)
	: CanvasCompartment(parent)
{
	setCompartmentStyle("Materials Library", QColor(100, 180, 255), 340, 650);
	createContent();
}

void MaterialsLibraryCompartment::setPanelWidget(QWidget *panel) {
	if (!panel || panelWidget_ == panel) return;

	auto *layout = contentLayout();
	QWidget *titleLabel = nullptr;
	while (QLayoutItem *item = layout->takeAt(0)) {
		if (auto *w = item->widget()) {
			if (w->objectName() == QStringLiteral("CompartmentTitle")) {
				titleLabel = w;
			} else if (w != panel) {
				w->setParent(nullptr);
				w->deleteLater();
			}
		}
		delete item;
	}

	if (titleLabel) {
		layout->addWidget(titleLabel);
		layout->addSpacing(2);
	}

	panelWidget_ = panel;
	panelWidget_->setParent(getContentWidget());
	panelWidget_->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
	panelWidget_->setMinimumHeight(200);
	panelWidget_->setVisible(true);
	panelWidget_->show();
	layout->addWidget(panelWidget_, 1);
	layout->invalidate();
	getContentWidget()->updateGeometry();
}

void MaterialsLibraryCompartment::createContent() {
	auto *layout = contentLayout();
	layout->setSpacing(8);
	layout->setContentsMargins(8, 8, 8, 8);

	// === Search & Filter Row ===
	auto *filterRow = new QWidget(getContentWidget());
	auto *filterLayout = new QHBoxLayout(filterRow);
	filterLayout->setContentsMargins(4, 4, 4, 4);
	filterLayout->setSpacing(6);
	filterRow->setStyleSheet("background-color: rgba(50,100,150,0.1); border-radius: 4px; border: 1px solid rgba(100,180,255,0.15);");

	materialsSearchEdit_ = new QLineEdit(filterRow);
	materialsSearchEdit_->setPlaceholderText(QStringLiteral("🔍 Search..."));
	materialsSearchEdit_->setClearButtonEnabled(true);
	materialsSearchEdit_->setMaximumHeight(28);
	materialsSearchEdit_->setStyleSheet(
		"QLineEdit { "
		"  border: 1px solid rgba(100,150,200,0.4); "
		"  border-radius: 3px; "
		"  padding: 4px; "
		"  background-color: rgba(30,60,100,0.3); "
		"} "
		"QLineEdit:focus { "
		"  border: 1px solid rgba(100,180,255,0.6); "
		"  background-color: rgba(30,60,100,0.5); "
		"}"
	);

	materialsCategoryCombo_ = new QComboBox(filterRow);
	materialsCategoryCombo_->setMaximumHeight(28);
	materialsCategoryCombo_->setMaximumWidth(120);
	materialsCategoryCombo_->setStyleSheet(
		"QComboBox { "
		"  border: 1px solid rgba(100,150,200,0.4); "
		"  border-radius: 3px; "
		"  padding: 4px; "
		"  background-color: rgba(30,60,100,0.3); "
		"} "
		"QComboBox:hover { "
		"  border: 1px solid rgba(100,180,255,0.5); "
		"}"
	);

	materialsClearFilterButton_ = new QToolButton(filterRow);
	materialsClearFilterButton_->setText("✕");
	materialsClearFilterButton_->setToolTip(QStringLiteral("Clear filters"));
	materialsClearFilterButton_->setAutoRaise(true);
	materialsClearFilterButton_->setMaximumSize(28, 28);

	filterLayout->addWidget(materialsSearchEdit_, 1);
	filterLayout->addWidget(materialsCategoryCombo_);
	filterLayout->addWidget(materialsClearFilterButton_);
	layout->addWidget(filterRow, 0);

	// === Materials List ===
	materialsList_ = new QListWidget(getContentWidget());
	materialsList_->setSelectionMode(QAbstractItemView::ExtendedSelection);
	materialsList_->setIconSize(QSize(40, 40));
	materialsList_->setUniformItemSizes(true);
	materialsList_->setSpacing(4);
	materialsList_->setStyleSheet(
		"QListWidget { "
		"  border: 1px solid rgba(100,150,200,0.3); "
		"  border-radius: 3px; "
		"  background-color: rgba(30,60,100,0.2); "
		"} "
		"QListWidget::item:selected { "
		"  background-color: rgba(100,180,255,0.4); "
		"}"
	);
	layout->addWidget(materialsList_, 1);

	// === Action Buttons Row ===
	auto *actionsRow = new QWidget(getContentWidget());
	auto *actionsLayout = new QHBoxLayout(actionsRow);
	actionsLayout->setContentsMargins(0, 0, 0, 0);
	actionsLayout->setSpacing(6);

	const QString btnStyle =
		"QToolButton { "
		"  border: 1px solid rgba(100,200,255,0.3); "
		"  border-radius: 3px; "
		"  padding: 4px 8px; "
		"  background-color: rgba(100,200,255,0.15); "
		"} "
		"QToolButton:hover { "
		"  background-color: rgba(100,200,255,0.25); "
		"  border: 1px solid rgba(100,200,255,0.5); "
		"} "
		"QToolButton:pressed { "
		"  background-color: rgba(100,200,255,0.35); "
		"}";

	addMaterialButton_ = new QToolButton(actionsRow);
	addMaterialButton_->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
	addMaterialButton_->setAutoRaise(false);
	addMaterialButton_->setText("➕ Add");
	addMaterialButton_->setToolTip("Add material from library or create custom");
	addMaterialButton_->setStyleSheet(btnStyle);

	editMaterialButton_ = new QToolButton(actionsRow);
	editMaterialButton_->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
	editMaterialButton_->setAutoRaise(false);
	editMaterialButton_->setText("✎ Edit");
	editMaterialButton_->setToolTip("Edit selected material");
	editMaterialButton_->setStyleSheet(btnStyle);

	deleteMaterialButton_ = new QToolButton(actionsRow);
	deleteMaterialButton_->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
	deleteMaterialButton_->setAutoRaise(false);
	deleteMaterialButton_->setText("✕ Delete");
	deleteMaterialButton_->setToolTip("Delete selected material");
	deleteMaterialButton_->setStyleSheet(btnStyle);

	actionsLayout->addWidget(addMaterialButton_);
	actionsLayout->addWidget(editMaterialButton_);
	actionsLayout->addWidget(deleteMaterialButton_);
	actionsLayout->addStretch();

	layout->addWidget(actionsRow, 0);
}
