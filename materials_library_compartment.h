// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#ifndef MATERIALS_LIBRARY_COMPARTMENT_H
#define MATERIALS_LIBRARY_COMPARTMENT_H

#include "canvas_compartment.h"
#include <QListWidget>
#include <QLineEdit>
#include <QComboBox>
#include <QToolButton>

/**
 * @brief Floating overlay compartment for the materials library.
 * 
 * Provides access to materials with search, category filtering, and add/edit actions.
 * Dockable as a floating palette on the canvas.
 */
class MaterialsLibraryCompartment : public CanvasCompartment {
	Q_OBJECT
public:
	explicit MaterialsLibraryCompartment(QWidget *parent = nullptr);

	void setPanelWidget(QWidget *panel);
	QWidget* panelWidget() const { return panelWidget_; }
	
	// Accessors for main window to wire up connections
	QListWidget* materialsList() const { return materialsList_; }
	QLineEdit* searchEdit() const { return materialsSearchEdit_; }
	QComboBox* categoryCombo() const { return materialsCategoryCombo_; }
	QToolButton* addButton() const { return addMaterialButton_; }
	QToolButton* editButton() const { return editMaterialButton_; }
	QToolButton* deleteButton() const { return deleteMaterialButton_; }
	QToolButton* clearFilterButton() const { return materialsClearFilterButton_; }

protected:
	void createContent() override;

private:
	QWidget *panelWidget_ = nullptr;
	QListWidget *materialsList_ = nullptr;
	QLineEdit *materialsSearchEdit_ = nullptr;
	QComboBox *materialsCategoryCombo_ = nullptr;
	QToolButton *addMaterialButton_ = nullptr;
	QToolButton *editMaterialButton_ = nullptr;
	QToolButton *deleteMaterialButton_ = nullptr;
	QToolButton *materialsClearFilterButton_ = nullptr;
};

#endif // MATERIALS_LIBRARY_COMPARTMENT_H
