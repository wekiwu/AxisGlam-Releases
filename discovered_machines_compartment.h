// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#ifndef DISCOVERED_MACHINES_COMPARTMENT_H
#define DISCOVERED_MACHINES_COMPARTMENT_H

#include "canvas_compartment.h"
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QProgressBar>
#include <QTimer>
#include <QSet>
#include <QQueue>
#include <QNetworkAccessManager>

class DiscoveredMachinesCompartment : public CanvasCompartment {
	Q_OBJECT

public:
	struct DiscoveredMachine {
		QString id;
		QString displayName;
		QString machineType;
		QString connectionStr;
		QString details;
		int confidence;
	};

	explicit DiscoveredMachinesCompartment(QWidget *parent = nullptr);
	~DiscoveredMachinesCompartment() override;

	void addDiscoveredMachine(const DiscoveredMachine &machine);
	QVector<DiscoveredMachine> getDiscoveredMachines() const { return discovered_; }
	void startAutoDiscoveryScan() { onScanAgain(); }

signals:
	void machineAdded(const QString &machineName);
	void machineConfigured(const QString &machineId);
	void manualCreateRequested();
	void closeRequested();

private:
	void createContent() override;
	void setupDiscoveredSection();
	QString getSignalBars(int confidence);
	void updateEmptyState();
	void updateListHeight();
	void startNetworkScan();
	void pumpNetworkScan();
	void probeNetworkHost(const QString &host);
	void finishNetworkScan();

private slots:
	void onScanAgain();
	void onAddMachine();
	void onConfigureMachine();
	void onIgnoreMachine();
	void onDiscoveredSelected(QListWidgetItem *item);
	void onConfirmMachineOn();
	void onManualCreate();

private:
	QLabel *discoveredHeader_;
	QListWidget *discoveredList_;
	QPushButton *scanBtn_;
	QProgressBar *scanProgress_;
	QLabel *emptyStateLabel_;
	QPushButton *confirmOnBtn_;
	QPushButton *manualCreateBtn_;
	QPushButton *addBtn_;
	QPushButton *configBtn_;
	QPushButton *ignoreBtn_;
	QLineEdit *manualIpEdit_ = nullptr;
	QPushButton *manualIpBtn_ = nullptr;

	QVector<DiscoveredMachine> discovered_;
	QSet<QString> ignoredDiscovered_;
	QString selectedDiscoveredId_;
	bool manualCreatePrompted_ = false;
	QNetworkAccessManager *networkScanNam_ = nullptr;
	QQueue<QString> networkScanQueue_;
	int networkScanInFlight_ = 0;
	int networkScanTotal_ = 0;
	int networkScanCompleted_ = 0;
	int networkScanToken_ = 0;
#ifdef Q_OS_ANDROID
	int networkScanConcurrency_ = 60;  // Higher concurrency for full subnet sweep + TCP probes
#else
	int networkScanConcurrency_ = 12;
#endif
	int networkScanXtoolPort_ = 8080;
	int networkScanProbesPerHost_ = 15;
	// HTTP /status+/progress on 3 ports (6) + TCP(5) + Modbus 502 + Ruida UDP + margin
	bool networkScanFallbackPending_ = false;
	bool networkScanForceFull_ = false;
	QTimer *networkScanTimeoutTimer_ = nullptr;
};

#endif // DISCOVERED_MACHINES_COMPARTMENT_H
