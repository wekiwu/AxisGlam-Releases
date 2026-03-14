// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#ifndef MACHINE_MANAGER_COMPARTMENT_H
#define MACHINE_MANAGER_COMPARTMENT_H

#include "canvas_compartment.h"
#include <QLabel>
#include <QComboBox>
#include <QPushButton>

/**
 * @brief Floating overlay for quick machine selection and status display.
 * 
 * Shows the active machine, connection status, and provides quick machine switching.
 * Positioned at top-right of canvas for easy access without obscuring work area.
 */
class MachineManagerCompartment : public CanvasCompartment {
	Q_OBJECT
public:
	explicit MachineManagerCompartment(QWidget *parent = nullptr);
	
	/// Update the machine selector dropdown with available machines
	void refreshMachineList(const QStringList &machines, const QString &activeMachine);
	
	/// Update connection status display
	void setConnectionStatus(const QString &status, bool connected);
	
	/// Get the currently selected machine from the combo box
	QString selectedMachine() const;
	
	/// Show or hide the manage button
	void setManageButtonVisible(bool visible);

signals:
	/// Emitted when user selects a different machine from dropdown
	void machineSelectionChanged(const QString &machineName);
	
	/// Emitted when user clicks the manage button
	void manageButtonClicked();

protected:
	void createContent() override;

private:
	QLabel *statusLabel_ = nullptr;
	QComboBox *machineCombo_ = nullptr;
	QPushButton *manageButton_ = nullptr;
	
	bool updatingCombo_ = false;  // Prevent signal loops during refresh
};

#endif // MACHINE_MANAGER_COMPARTMENT_H
