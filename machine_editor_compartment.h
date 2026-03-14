// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include "canvas_compartment.h"
#include "profiles_manager.h"
#include <QLabel>

class MachineProfileEditor;
class QPushButton;

class MachineEditorCompartment : public CanvasCompartment {
	Q_OBJECT

public:
	explicit MachineEditorCompartment(QWidget *parent = nullptr);
	~MachineEditorCompartment() override;

	void loadMachine(const QString &machineName);
	void newMachine();
	void setPrefilledData(const QString &name, const QString &type, const QString &port);

signals:
	void machinesSaved(const QString &machineName);
	void editCancelled();

private:
	void createContent() override;

private slots:
	void onSaveChanges();
	void onCancelChanges();
	void onTestConnection();
	void onCloneMachine();
	void onDeleteMachine();
	void markDirty();
	void resetDirty();

private:
	MachineProfileEditor *profileEditor_ = nullptr;
	QPushButton *saveBtn_ = nullptr;
	QPushButton *cancelBtn_ = nullptr;
	QPushButton *testConnBtn_ = nullptr;
	QPushButton *cloneBtn_ = nullptr;
	QPushButton *deleteBtn_ = nullptr;
	QLabel *testResultLabel_ = nullptr;

	QString editingMachineName_;
	bool isNewMachine_ = false;
	bool isDirty_ = false;
};
