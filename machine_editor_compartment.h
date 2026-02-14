#ifndef MACHINE_EDITOR_COMPARTMENT_H
#define MACHINE_EDITOR_COMPARTMENT_H

#include "canvas_compartment.h"
#include "profiles_manager.h"
#include <QLineEdit>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QPushButton>
#include <QFormLayout>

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
	void createContent();
	void loadFormFromProfile(const ProfilesManager::MachineProfile &profile);
	void updateConnectionFields();

private slots:
	void onConnectionTypeChanged(int index);
	void onSaveChanges();
	void onCancelChanges();

private:
	QLineEdit *editName_;
	QComboBox *editType_;
	QDoubleSpinBox *editWidth_;
	QDoubleSpinBox *editHeight_;
	QComboBox *editConnType_;
	QComboBox *editSerialPortCombo_;
	QLineEdit *editIpAddress_;
	QComboBox *editBaud_;
	QDoubleSpinBox *editLaserPower_;
	QDoubleSpinBox *editBeamWidth_;
	QDoubleSpinBox *editFeedRate_;
	QPushButton *saveBtn_;
	QPushButton *cancelBtn_;

	QString editingMachineName_;
	ProfilesManager::MachineProfile editSnapshot_;
	bool isNewMachine_;
};

#endif // MACHINE_EDITOR_COMPARTMENT_H
