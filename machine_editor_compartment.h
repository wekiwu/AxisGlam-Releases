#ifndef MACHINE_EDITOR_COMPARTMENT_H
#define MACHINE_EDITOR_COMPARTMENT_H

#include "canvas_compartment.h"
#include "profiles_manager.h"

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

private:
	MachineProfileEditor *profileEditor_ = nullptr;
	QPushButton *saveBtn_ = nullptr;
	QPushButton *cancelBtn_ = nullptr;

	QString editingMachineName_;
	bool isNewMachine_ = false;
};

#endif // MACHINE_EDITOR_COMPARTMENT_H
