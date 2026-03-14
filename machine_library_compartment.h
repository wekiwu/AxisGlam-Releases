// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#ifndef MACHINE_LIBRARY_COMPARTMENT_H
#define MACHINE_LIBRARY_COMPARTMENT_H

#include "canvas_compartment.h"
#include "profiles_manager.h"
#include <QListWidget>
#include <QLabel>
#include <QPushButton>

/**
 * @brief Displays your saved machine profiles.
 */
class MachineLIbraryCompartment : public CanvasCompartment {
	Q_OBJECT

public:
	explicit MachineLIbraryCompartment(QWidget *parent = nullptr);
	~MachineLIbraryCompartment() override;

	void refreshMachineList();

signals:
	void editMachineRequested(const QString &machineName);
	void newMachineRequested();

protected:
	void createContent() override;

private slots:
	void onNewMachine();
	void onEditMachine();
	void onDeleteMachine();
	void onMachineSelected(QListWidgetItem *item);

private:
	void setupYourMachinesSection();

	// UI
	QLabel *yourMachinesHeader_;
	QListWidget *machineList_;
	QPushButton *newBtn_;
	QPushButton *editBtn_;
	QPushButton *deleteBtn_;
	QLabel *detailsLabel_;

	// State
	QString selectedMachineName_;
};

#endif // MACHINE_LIBRARY_COMPARTMENT_H
