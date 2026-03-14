// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "fleet_dashboard_compartment.h"
#include "fleet_manager.h"

#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QScrollArea>
#include <QSettings>
#include <QMessageBox>

namespace laserapp {

// ─── Styling constants ──────────────────────────────────────────────────────

static const QColor kAccent(0, 200, 180);

static const char *kSummaryStyle =
	"QLabel { color: rgba(0,200,180,0.85); font-size: 10px; font-weight: 600; "
	"background: transparent; }";

static const char *kSectionStyle =
	"QLabel { color: rgba(0,200,180,0.50); font-size: 8px; font-weight: 700; "
	"letter-spacing: 1px; background: transparent; border: none; padding: 0px; }";

static const char *kTileStyle =
	"QWidget#machineTile { background: rgba(255,255,255,0.04); "
	"border: 1px solid rgba(0,200,180,0.15); border-radius: 6px; "
	"padding: 6px; }";

static const char *kTileNameStyle =
	"QLabel { color: rgba(255,255,255,0.90); font-size: 11px; font-weight: 700; "
	"background: transparent; }";

static const char *kTileStatusStyle =
	"QLabel { font-size: 9px; font-weight: 600; background: transparent; }";

static const char *kTilePositionStyle =
	"QLabel { color: rgba(255,255,255,0.45); font-size: 9px; font-weight: 400; "
	"font-family: 'Consolas', 'Courier New', monospace; background: transparent; }";

static const char *kProgressStyle =
	"QProgressBar { background: rgba(255,255,255,0.06); "
	"border: 1px solid rgba(0,200,180,0.15); border-radius: 3px; "
	"height: 8px; text-align: center; font-size: 0px; }"
	"QProgressBar::chunk { background: qlineargradient("
	"x1:0,y1:0,x2:1,y2:0, stop:0 rgba(0,200,180,0.5), "
	"stop:1 rgba(0,230,200,0.7)); border-radius: 2px; }";

static const char *kSelectBtnStyle =
	"QPushButton { background: rgba(0,200,180,0.15); "
	"color: rgba(0,200,180,0.85); border: 1px solid rgba(0,200,180,0.3); "
	"border-radius: 4px; font-size: 9px; font-weight: 600; padding: 3px 8px; }"
	"QPushButton:hover { background: rgba(0,200,180,0.25); }";

// ─── Helpers ────────────────────────────────────────────────────────────────

static QString statusColor(MachineSession::State s) {
	switch (s) {
	case MachineSession::State::Online:     return QStringLiteral("rgba(0,220,100,0.85)");
	case MachineSession::State::Connecting: return QStringLiteral("rgba(255,200,0,0.85)");
	case MachineSession::State::Error:      return QStringLiteral("rgba(255,80,80,0.85)");
	case MachineSession::State::Offline:    return QStringLiteral("rgba(140,150,160,0.60)");
	}
	return QStringLiteral("rgba(140,150,160,0.60)");
}

static QString statusText(MachineSession::State s) {
	switch (s) {
	case MachineSession::State::Online:     return QStringLiteral("Online");
	case MachineSession::State::Connecting: return QStringLiteral("Connecting...");
	case MachineSession::State::Error:      return QStringLiteral("Error");
	case MachineSession::State::Offline:    return QStringLiteral("Offline");
	}
	return QStringLiteral("Unknown");
}

// ─── Construction ───────────────────────────────────────────────────────────

FleetDashboardCompartment::FleetDashboardCompartment(QWidget *parent)
	: CanvasCompartment(parent)
{
	setCompartmentStyle(QStringLiteral("FLEET DASHBOARD"), kAccent, 320, 500);
	createContent();
}

void FleetDashboardCompartment::createContent()
{
	auto *layout = contentLayout();
	if (!layout) return;

	// Summary bar
	summaryLabel_ = new QLabel(QStringLiteral("No machines configured"), getContentWidget());
	summaryLabel_->setStyleSheet(QLatin1String(kSummaryStyle));
	layout->addWidget(summaryLabel_);

	layout->addSpacing(4);

	// Search filter
	searchEdit_ = new QLineEdit(getContentWidget());
	searchEdit_->setPlaceholderText(QStringLiteral("Search machines..."));
	searchEdit_->setClearButtonEnabled(true);
	searchEdit_->setStyleSheet(
		QStringLiteral("QLineEdit { background: rgba(0,0,0,0.25); "
		"color: rgba(220,220,230,0.90); border: 1px solid rgba(0,200,180,0.2); "
		"border-radius: 3px; font-size: 9px; padding: 3px 6px; }"
		"QLineEdit:focus { border: 1px solid rgba(0,200,180,0.5); }"));
	searchEdit_->setToolTip(QStringLiteral("Search machines by name"));
	connect(searchEdit_, &QLineEdit::textChanged, this, [this](const QString &) { applyFilter(); });
	layout->addWidget(searchEdit_);

	layout->addSpacing(4);

	// Filter and view controls
	auto *controlRow = new QHBoxLayout();
	controlRow->setSpacing(4);

	filterCombo_ = new QComboBox(getContentWidget());
	filterCombo_->addItem(QStringLiteral("All Machines"));
	filterCombo_->addItem(QStringLiteral("Online Only"));
	filterCombo_->addItem(QStringLiteral("Error Only"));
	filterCombo_->addItem(QStringLiteral("Offline Only"));
	filterCombo_->setStyleSheet(
		QStringLiteral("QComboBox { background: rgba(0,0,0,0.2); "
		"color: rgba(200,200,210,0.85); border: 1px solid rgba(0,200,180,0.2); "
		"border-radius: 3px; font-size: 9px; padding: 2px 6px; }"));
	filterCombo_->setToolTip(QStringLiteral("Filter machines by connection status"));
	connect(filterCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged),
	        this, &FleetDashboardCompartment::onFilterChanged);
	controlRow->addWidget(filterCombo_);

	compactToggleBtn_ = new QPushButton(QStringLiteral("Compact"), getContentWidget());
	compactToggleBtn_->setCheckable(true);
	compactToggleBtn_->setFixedHeight(22);
	compactToggleBtn_->setStyleSheet(QLatin1String(kSelectBtnStyle));
	compactToggleBtn_->setToolTip(QStringLiteral("Toggle compact view to save space"));
	connect(compactToggleBtn_, &QPushButton::clicked,
	        this, &FleetDashboardCompartment::onToggleCompact);
	controlRow->addWidget(compactToggleBtn_);

	// Restore persisted compact mode
	{
		QSettings settings;
		compactMode_ = settings.value(QStringLiteral("fleetDashboard/compactMode"), false).toBool();
		compactToggleBtn_->setChecked(compactMode_);
	}

	layout->addLayout(controlRow);

	layout->addSpacing(4);

	// Section header
	auto *sectionLabel = new QLabel(QStringLiteral("MACHINES"), getContentWidget());
	sectionLabel->setStyleSheet(QLatin1String(kSectionStyle));
	layout->addWidget(sectionLabel);

	layout->addSpacing(2);

	// Scroll area for tiles
	auto *scrollArea = new QScrollArea(getContentWidget());
	scrollArea->setWidgetResizable(true);
	scrollArea->setFrameShape(QFrame::NoFrame);
	scrollArea->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
	scrollArea->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
	scrollArea->setStyleSheet(
		QStringLiteral("QScrollArea { background: transparent; border: none; }"
		               "QScrollBar:vertical { width: 6px; background: transparent; }"
		               "QScrollBar::handle:vertical { background: rgba(0,200,180,0.25); "
		               "border-radius: 3px; min-height: 20px; }"
		               "QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height: 0px; }"));

	auto *tilesContainer = new QWidget();
	tilesContainer->setStyleSheet(QStringLiteral("background: transparent;"));
	tilesLayout_ = new QVBoxLayout(tilesContainer);
	tilesLayout_->setContentsMargins(0, 0, 0, 0);
	tilesLayout_->setSpacing(4);
	tilesLayout_->addStretch();

	scrollArea->setWidget(tilesContainer);
	scrollArea->setMinimumHeight(200);
	layout->addWidget(scrollArea, 1);
}

// ─── Fleet connection ───────────────────────────────────────────────────────

void FleetDashboardCompartment::setFleetManager(FleetManager *mgr)
{
	if (fleet_) {
		disconnect(fleet_, nullptr, this, nullptr);
	}
	fleet_ = mgr;
	if (!fleet_) return;

	connect(fleet_, &FleetManager::sessionAdded, this, [this](const QString &) {
		rebuildTiles();
	});
	connect(fleet_, &FleetManager::sessionRemoved, this, [this](const QString &) {
		rebuildTiles();
	});
	connect(fleet_, &FleetManager::anySessionStatusUpdated,
		this, [this](const QString &id, const ControllerStatus &status) {
			Q_UNUSED(status)
			updateTileForSession(id);
		});
	connect(fleet_, &FleetManager::anySessionConnectionChanged,
		this, [this](const QString &id, bool) {
			updateTileForSession(id);
			updateSummary();
		});
	connect(fleet_, &FleetManager::anySessionJobProgress,
		this, [this](const QString &id, int sent, int total) {
			for (auto &tile : tiles_) {
				if (tile.sessionId == id && tile.jobProgress) {
					tile.jobProgress->setMaximum(total);
					tile.jobProgress->setValue(sent);
					tile.jobProgress->setVisible(total > 0);
					break;
				}
			}
		});
	connect(fleet_, &FleetManager::activeSessionChanged,
		this, [this](const QString &, const QString &) {
			// Update selection highlight
			for (auto &tile : tiles_) {
				const bool active = fleet_ && (tile.sessionId == fleet_->activeSessionId());
				tile.container->setProperty("active", active);
				tile.container->style()->unpolish(tile.container);
				tile.container->style()->polish(tile.container);
			}
		});

	rebuildTiles();
}

// ─── Tile management ────────────────────────────────────────────────────────

void FleetDashboardCompartment::rebuildTiles()
{
	// Remove old tiles
	for (auto &tile : tiles_) {
		delete tile.container;
	}
	tiles_.clear();

	if (!fleet_) {
		updateSummary();
		return;
	}

	const auto sessions = fleet_->allSessions();
	for (auto *session : sessions) {
		MachineTile tile;
		tile.sessionId = session->id();

		// Container
		tile.container = new QWidget();
		tile.container->setObjectName(QStringLiteral("machineTile"));
		tile.container->setStyleSheet(QLatin1String(kTileStyle));
		auto *tileLayout = new QVBoxLayout(tile.container);
		tileLayout->setContentsMargins(8, 6, 8, 6);
		tileLayout->setSpacing(3);

		// Top row: name + status
		auto *topRow = new QHBoxLayout();
		topRow->setSpacing(6);

		tile.nameLabel = new QLabel(session->label());
		tile.nameLabel->setStyleSheet(QLatin1String(kTileNameStyle));
		topRow->addWidget(tile.nameLabel, 1);

		tile.statusLabel = new QLabel(statusText(session->state()));
		tile.statusLabel->setStyleSheet(
			QStringLiteral("QLabel { color: %1; %2")
				.arg(statusColor(session->state()),
				     QLatin1String(kTileStatusStyle + 8))); // skip "QLabel { "
		tile.statusLabel->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
		topRow->addWidget(tile.statusLabel);

		tileLayout->addLayout(topRow);

		// Position readout
		tile.positionLabel = new QLabel(QStringLiteral("X:0.000  Y:0.000  Z:0.000"));
		tile.positionLabel->setStyleSheet(QLatin1String(kTilePositionStyle));
		tileLayout->addWidget(tile.positionLabel);

		// Job progress bar (hidden when no job)
		tile.jobProgress = new QProgressBar();
		tile.jobProgress->setRange(0, 100);
		tile.jobProgress->setValue(0);
		tile.jobProgress->setTextVisible(false);
		tile.jobProgress->setFixedHeight(8);
		tile.jobProgress->setStyleSheet(QLatin1String(kProgressStyle));
		tile.jobProgress->setVisible(false);
		tileLayout->addWidget(tile.jobProgress);

		// Bottom row: control buttons
		auto *bottomRow = new QHBoxLayout();
		bottomRow->setSpacing(4);

		tile.pauseBtn = new QPushButton(QStringLiteral("Pause"));
		tile.pauseBtn->setFixedHeight(22);
		tile.pauseBtn->setStyleSheet(QLatin1String(kSelectBtnStyle));
		tile.pauseBtn->setToolTip(QStringLiteral("Pause or resume job on this machine"));
		const QString sid = session->id();
		connect(tile.pauseBtn, &QPushButton::clicked, this, [this, sid]() {
			if (!fleet_) return;
			auto *s = fleet_->session(sid);
			if (!s || !s->controller()) return;
			if (s->isQueueRunning())
				s->controller()->pause();
			else
				s->controller()->resume();
		});
		bottomRow->addWidget(tile.pauseBtn);

		tile.cancelBtn = new QPushButton(QStringLiteral("Cancel"));
		tile.cancelBtn->setFixedHeight(22);
		tile.cancelBtn->setStyleSheet(
			QStringLiteral("QPushButton { background: rgba(255,80,80,0.15); "
			"color: rgba(255,120,120,0.85); border: 1px solid rgba(255,80,80,0.3); "
			"border-radius: 4px; font-size: 9px; font-weight: 600; padding: 3px 8px; }"
			"QPushButton:hover { background: rgba(255,80,80,0.25); }"));
		tile.cancelBtn->setToolTip(QStringLiteral("Cancel running job on this machine"));
		connect(tile.cancelBtn, &QPushButton::clicked, this, [this, sid]() {
			if (!fleet_) return;
			auto answer = QMessageBox::question(this, QStringLiteral("Cancel Job"),
				QStringLiteral("Cancel the running job on this machine?"),
				QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
			if (answer != QMessageBox::Yes) return;
			auto *s = fleet_->session(sid);
			if (s) s->stopQueue();
		});
		bottomRow->addWidget(tile.cancelBtn);

		bottomRow->addStretch();

		tile.selectBtn = new QPushButton(QStringLiteral("Select"));
		tile.selectBtn->setFixedHeight(22);
		tile.selectBtn->setStyleSheet(QLatin1String(kSelectBtnStyle));
		tile.selectBtn->setToolTip(QStringLiteral("Set as active machine"));
		connect(tile.selectBtn, &QPushButton::clicked, this, [this, sid]() {
			emit sessionSelectRequested(sid);
		});
		bottomRow->addWidget(tile.selectBtn);

		tileLayout->addLayout(bottomRow);

		// Insert before stretch
		tilesLayout_->insertWidget(tilesLayout_->count() - 1, tile.container);
		tiles_.append(tile);
	}

	updateSummary();
}

void FleetDashboardCompartment::updateSummary()
{
	if (!fleet_ || !summaryLabel_) return;

	const auto status = fleet_->fleetStatus();
	if (status.totalMachines == 0) {
		summaryLabel_->setText(QStringLiteral("No machines configured"));
		return;
	}

	QStringList parts;
	parts.append(QStringLiteral("%1 Connected").arg(status.connectedMachines));
	if (status.busyMachines > 0)
		parts.append(QStringLiteral("%1 Running").arg(status.busyMachines));
	if (status.idleMachines > 0)
		parts.append(QStringLiteral("%1 Idle").arg(status.idleMachines));
	if (status.errorMachines > 0)
		parts.append(QStringLiteral("%1 Error").arg(status.errorMachines));

	summaryLabel_->setText(parts.join(QStringLiteral(" | ")));
}

void FleetDashboardCompartment::updateTileForSession(const QString &sessionId)
{
	if (!fleet_) return;

	auto *session = fleet_->session(sessionId);
	if (!session) return;

	for (auto &tile : tiles_) {
		if (tile.sessionId != sessionId) continue;

		tile.nameLabel->setText(session->label());

		tile.statusLabel->setText(statusText(session->state()));
		tile.statusLabel->setStyleSheet(
			QStringLiteral("QLabel { color: %1; font-size: 9px; font-weight: 600; "
			               "background: transparent; }")
				.arg(statusColor(session->state())));

		const auto &st = session->lastStatus();
		tile.positionLabel->setText(
			QStringLiteral("X:%1  Y:%2  Z:%3")
				.arg(st.workX, 0, 'f', 3)
				.arg(st.workY, 0, 'f', 3)
				.arg(st.workZ, 0, 'f', 3));

		// Update pause button text based on queue state
		if (tile.pauseBtn)
			tile.pauseBtn->setText(session->isQueueRunning() ? QStringLiteral("Pause") : QStringLiteral("Resume"));

		break;
	}
}

void FleetDashboardCompartment::onFilterChanged(int index)
{
	Q_UNUSED(index);
	applyFilter();
}

void FleetDashboardCompartment::onToggleCompact()
{
	compactMode_ = compactToggleBtn_ && compactToggleBtn_->isChecked();

	QSettings settings;
	settings.setValue(QStringLiteral("fleetDashboard/compactMode"), compactMode_);

	for (auto &tile : tiles_) {
		if (tile.positionLabel)
			tile.positionLabel->setVisible(!compactMode_);
		if (tile.jobProgress && !tile.jobProgress->isVisible())
			continue; // Don't show hidden progress bars
	}
}

void FleetDashboardCompartment::applyFilter()
{
	if (!fleet_ || !filterCombo_) return;
	const int filter = filterCombo_->currentIndex();
	const QString searchText = searchEdit_ ? searchEdit_->text() : QString();

	for (auto &tile : tiles_) {
		auto *session = fleet_->session(tile.sessionId);
		if (!session) {
			tile.container->setVisible(false);
			continue;
		}

		bool visible = true;
		switch (filter) {
		case 1: visible = (session->state() == MachineSession::State::Online); break;
		case 2: visible = (session->state() == MachineSession::State::Error); break;
		case 3: visible = (session->state() == MachineSession::State::Offline); break;
		default: visible = true; break;
		}

		if (!searchText.isEmpty() && visible) {
			visible = tile.nameLabel->text().contains(searchText, Qt::CaseInsensitive);
		}

		tile.container->setVisible(visible);
	}
}

} // namespace laserapp
