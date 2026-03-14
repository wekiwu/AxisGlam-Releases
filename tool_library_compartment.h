// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once
// tool_library_compartment.h — Canvas compartment for managing the tool library.
//
// Displays a table of tools with add/edit/remove/import/export actions.

#include "canvas_compartment.h"
#include "tool_library.h"
#include <QTableWidget>
#include <QPushButton>
#include <QLineEdit>
#include <QLabel>

namespace laserapp {

class ToolLibraryCompartment : public CanvasCompartment {
	Q_OBJECT

public:
	explicit ToolLibraryCompartment(QWidget *parent = nullptr);

	void refreshToolTable();

signals:
	void toolSelected(int toolNumber);
	void editToolRequested(int toolNumber);

protected:
	void createContent() override;

private slots:
	void onAddTool();
	void onEditTool();
	void onRemoveTool();
	void onImportTools();
	void onExportTools();
	void onTableSelectionChanged();

private:
	void setupToolTable();
	void setupButtons();
	void showToolEditor(int toolNumber = -1);
	void onDuplicateTool();
	void onSearchChanged(const QString &text);
	void updateChipLoad();

	QLabel *headerLabel_ = nullptr;
	QTableWidget *toolTable_ = nullptr;
	QPushButton *addBtn_ = nullptr;
	QPushButton *editBtn_ = nullptr;
	QPushButton *removeBtn_ = nullptr;
	QPushButton *importBtn_ = nullptr;
	QPushButton *exportBtn_ = nullptr;
	QLineEdit *searchEdit_ = nullptr;
	QPushButton *duplicateBtn_ = nullptr;
	QLabel *chipLoadLabel_ = nullptr;
	QString searchFilter_;
	int selectedToolNumber_ = -1;
};

} // namespace laserapp
