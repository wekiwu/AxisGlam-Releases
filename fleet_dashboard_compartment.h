// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once
// fleet_dashboard_compartment.h -- Fleet overview dashboard.
//
// CanvasCompartment showing all machine sessions as status tiles.
// Each tile shows: machine name, connection status, job progress,
// position readout, and Select/Pause/Cancel buttons.
// A summary bar shows fleet-wide counts.

#include "canvas_compartment.h"

#include <QLabel>
#include <QPushButton>
#include <QProgressBar>
#include <QComboBox>
#include <QLineEdit>

class QVBoxLayout;

namespace laserapp {

class FleetManager;
class MachineSession;

class FleetDashboardCompartment : public CanvasCompartment {
	Q_OBJECT
public:
	explicit FleetDashboardCompartment(QWidget *parent = nullptr);

	void setFleetManager(FleetManager *mgr);

signals:
	void sessionSelectRequested(const QString &sessionId);

protected:
	void createContent() override;

private:
	void rebuildTiles();
	void updateSummary();
	void updateTileForSession(const QString &sessionId);
	void onFilterChanged(int index);
	void onToggleCompact();
	void applyFilter();

	struct MachineTile {
		QString sessionId;
		QWidget *container = nullptr;
		QLabel *nameLabel = nullptr;
		QLabel *statusLabel = nullptr;
		QLabel *positionLabel = nullptr;
		QProgressBar *jobProgress = nullptr;
		QPushButton *selectBtn = nullptr;
		QPushButton *pauseBtn = nullptr;
		QPushButton *cancelBtn = nullptr;
	};

	FleetManager *fleet_ = nullptr;
	QLabel *summaryLabel_ = nullptr;
	QVBoxLayout *tilesLayout_ = nullptr;
	QVector<MachineTile> tiles_;
	QLineEdit *searchEdit_ = nullptr;
	QComboBox *filterCombo_ = nullptr;
	QPushButton *compactToggleBtn_ = nullptr;
	bool compactMode_ = false;
};

} // namespace laserapp
