#pragma once

#include <QDialog>
#include <QListWidget>
#include <QComboBox>
#include <QPushButton>
#include <QLabel>
#include <QProgressBar>
#include <QLineEdit>
#include <QDoubleSpinBox>
#include <QSpinBox>
#include <QCheckBox>
#include <QWidget>
#include <functional>
#include <QSet>
#include "profiles_manager.h"

/**
 * MachineManagerDialog - Unified machine discovery & management
 * 
 * Combines:
 * - Auto-detection of machines on serial ports and network
 * - Management of existing machine profiles
 * - Quick add/edit/delete operations
 * 
 * All in one streamlined interface
 */
class MachineManagerDialog : public QDialog {
	Q_OBJECT

public:
	// Callback for editing a machine profile - must be provided by caller
	using EditMachineCallback = std::function<bool(QWidget *, ProfilesManager::MachineProfile &)>;

	explicit MachineManagerDialog(QWidget *parent = nullptr, EditMachineCallback editCb = nullptr);
	~MachineManagerDialog();
	
	// For selection mode (returns selected machine name or empty)
	QString selectedMachineName() const;
	
	// Static helpers
	static QString selectMachine(QWidget *parent);
	static void manageMachines(QWidget *parent);
	
	// Background auto-discovery (no dialog) - call on app startup
	static void startBackgroundAutoDiscovery(QObject *parent);
	
	// Set the edit callback (must be called before showing if not provided in constructor)
	void setEditCallback(EditMachineCallback cb) { editCallback_ = cb; }
	
	// Start auto-detection scan (can be called to rescan)
	void startAutoDetection();

	// Load discovered machines from ProfilesManager (background discoveries)
	void loadBackgroundDiscoveries();

private:
	// Discovered machine structure
	struct DiscoveredMachine {
		QString id;
		QString displayName;
		QString machineType;      // "grbl_laser", "ruida_dsp", etc.
		QString connectionStr;    // "COM3", "192.168.1.50", etc.
		QString details;
		int confidence = 50;
	};

	void setupUi();
	void refreshMachineList();
	void loadMachineDetails(const QString &machineName);
	void updateHeaderCounts();
	void onNewMachine();
	void onEditMachine();
	void onDeleteMachine();
	void onMachineDoubleClicked(QListWidgetItem *item);
	void updateDetailsPanel();
	void toggleDetailsEditMode();
	void saveDetailsPanelChanges();
	void discardDetailsPanelChanges();
	void loadDetailsFormFromProfile(const ProfilesManager::MachineProfile &mp);
	void refreshSerialPorts();
	
	// Auto-detection
	void scanSerialPorts();
	void onScanComplete();
	void onAddDiscovered();
	void onIgnoreDiscovered();
	void onConfigureDiscovered();
	void addDiscoveredMachine(const DiscoveredMachine &machine);
	ProfilesManager::MachineProfile discoveredToProfile(const DiscoveredMachine &m);

	// UI - main
	QLabel *headerLabel_ = nullptr;
	QListWidget *machineList_ = nullptr;
	QLabel *detailsLabel_ = nullptr;
	
	// UI - your machines buttons
	QPushButton *newBtn_ = nullptr;
	QPushButton *editBtn_ = nullptr;
	QPushButton *deleteBtn_ = nullptr;
	
	// UI - details panel
	QWidget *detailsViewWidget_ = nullptr;
	QWidget *detailsEditWidget_ = nullptr;
	QLineEdit *editName_ = nullptr;
	QComboBox *editType_ = nullptr;
	QDoubleSpinBox *editWidth_ = nullptr;
	QDoubleSpinBox *editHeight_ = nullptr;
	QComboBox *editConnType_ = nullptr;
	QComboBox *editSerialPortCombo_ = nullptr;
	QLineEdit *editIpAddress_ = nullptr;
	QWidget *editPortRow_ = nullptr;
	QSpinBox *editBaud_ = nullptr;
	QLineEdit *editNetworkAddr_ = nullptr;
	QSpinBox *editNetworkPort_ = nullptr;
	QSpinBox *editLaserPower_ = nullptr;
	QLineEdit *editLensType_ = nullptr;
	QDoubleSpinBox *editBeamWidth_ = nullptr;
	QSpinBox *editDefaultPower_ = nullptr;
	QDoubleSpinBox *editFeedRate_ = nullptr;
	QDoubleSpinBox *editRapidRate_ = nullptr;
	QCheckBox *editInvertY_ = nullptr;
	QCheckBox *editUseAbsolute_ = nullptr;
	QPushButton *detailsSaveBtn_ = nullptr;
	QPushButton *detailsCancelBtn_ = nullptr;
	
	// Edit mode flag
	bool detailsEditMode_ = false;
	bool editingDiscoveredMachine_ = false;
	ProfilesManager::MachineProfile detailsEditSnapshot_;
	
	// UI - discovered machines section (hidden when not scanning/detecting)
	QLabel *discoveredHeader_ = nullptr;
	QLabel *yourMachinesHeader_ = nullptr;
	QListWidget *discoveredList_ = nullptr;
	QLabel *discoveredDetailsLabel_ = nullptr;
	QPushButton *scanBtn_ = nullptr;
	QProgressBar *scanProgress_ = nullptr;
	QPushButton *addDiscoveredBtn_ = nullptr;
	QPushButton *configureDiscoveredBtn_ = nullptr;
	QPushButton *ignoreDiscoveredBtn_ = nullptr;
	
	// Footer
	QPushButton *selectBtn_ = nullptr;
	QPushButton *closeBtn_ = nullptr;
	
	// State
	QString selectedMachineName_;
	QString selectedDiscoveredId_;
	bool selectionMode_ = false;
	bool scanning_ = false;
	EditMachineCallback editCallback_;
	QVector<DiscoveredMachine> discovered_;
	QSet<QString> ignoredDiscovered_;
};
