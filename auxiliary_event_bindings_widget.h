// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include <QWidget>

class QComboBox;
class QLineEdit;
class QPushButton;
class QTableWidget;

namespace laserapp {
class AuxiliaryManager;
}

/// Widget for managing event bindings that map job lifecycle events to
/// auxiliary device commands.  Shows a table of bindings and provides
/// add/edit/remove/test actions.
class AuxiliaryEventBindingsWidget : public QWidget {
	Q_OBJECT
public:
	explicit AuxiliaryEventBindingsWidget(laserapp::AuxiliaryManager *manager, QWidget *parent = nullptr);

private slots:
	void onAdd();
	void onEdit();
	void onRemove();
	void onTest();
	void refreshTable();

private:
	void buildUi();

	laserapp::AuxiliaryManager *manager_;

	QTableWidget *table_ = nullptr;
	QPushButton *addBtn_ = nullptr;
	QPushButton *editBtn_ = nullptr;
	QPushButton *removeBtn_ = nullptr;
	QPushButton *testBtn_ = nullptr;
};
