// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "mainwindow.h"
#include "machine_profile_dialog.h"
#include "grbl_controller.h"
#include "grbl_auto_detector.h"
#include "laser_controller.h"
#include "controller_registry.h"
#include "profiles_manager.h"
#include "gcode_export.h"
#include "gcode_parser.h"
#include "svg_view.h"
#include "machine_database.h"
#include "machine_helpers.h"
#include "conveyor_controller.h"
#include "job_history.h"
#include "machine_category.h"
#include "network_helpers.h"
#include "misc_helpers.h"
#include "icons_helpers.h"
#include "tool_button_helpers.h"
#include "slider_helpers.h"
#include "android_usb_bridge.h"
#include "accessory_controls_widget.h"
#include "sensor_readout_widget.h"
#include "camera_manager.h"
#include "sensor_manager.h"
#include "auxiliary_manager.h"
#include "auxiliary_dock_widget.h"
#include "monitoring_dashboard.h"
#include "machine_control_compartment.h"
#include "probe_compartment.h"
#include "work_offset_compartment.h"
#include "remote_monitor_server.h"
#include <QLabel>
#include <QGroupBox>
#include <QFormLayout>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QGridLayout>
#include <QComboBox>
#include <QPushButton>
#include <QCheckBox>
#include <QDoubleSpinBox>
#include <QProgressBar>
#include <QSlider>
#include <QLineEdit>
#include <QDockWidget>
#include <QTabWidget>
#include <QPlainTextEdit>
#include <QTextEdit>
#include <QScrollBar>
#include <QSettings>
#include <QTimer>
#include <QMessageBox>
#include <QFileDialog>
#include <QTextStream>
#include <QColorDialog>
#include <QGraphicsDropShadowEffect>
#include <QStackedLayout>
#include <QProgressDialog>
#if __has_include(<QtSerialPort/QSerialPortInfo>) && __has_include(<QtSerialPort/QSerialPort>)
#define LASERAPP_HAS_QT_SERIALPORT 1
#include <QtSerialPort/QSerialPortInfo>
#include <QtSerialPort/QSerialPort>
#else
#define LASERAPP_HAS_QT_SERIALPORT 0
#endif
#include <QtNetwork/QNetworkAccessManager>
#include <QtNetwork/QNetworkReply>
#include <QtConcurrent/QtConcurrentRun>

// Extract raw port name from display text like "COM3 — CH340 Serial"
static QString extractPortName(const QString &displayText)
{
	const int sep = displayText.indexOf(QStringLiteral(" — "));
	return (sep >= 0) ? displayText.left(sep).trimmed() : displayText.trimmed();
}

void MainWindow::createGrblDock() {

		grblConnectionDock_ = new QDockWidget("Machine Control - Connection", this);

		grblConnectionDock_->setObjectName(QStringLiteral("GrblConnectionDock"));

		grblConnectionDock_->setAllowedAreas(Qt::AllDockWidgetAreas);

		grblConnectionDock_->setFeatures(QDockWidget::DockWidgetFloatable | QDockWidget::DockWidgetMovable | QDockWidget::DockWidgetClosable);

		grblConnectionDock_->setMinimumWidth(360);



		grblMovementDock_ = new QDockWidget("Machine Control - Commands", this);

		grblMovementDock_->setObjectName(QStringLiteral("GrblMovementDock"));

		grblMovementDock_->setAllowedAreas(Qt::AllDockWidgetAreas);

		grblMovementDock_->setFeatures(QDockWidget::DockWidgetFloatable | QDockWidget::DockWidgetMovable | QDockWidget::DockWidgetClosable);

		grblMovementDock_->setMinimumWidth(360);



		grblQueueDock_ = new QDockWidget("Machine Control - Queue", this);

		grblQueueDock_->setObjectName(QStringLiteral("GrblQueueDock"));

		grblQueueDock_->setAllowedAreas(Qt::AllDockWidgetAreas);

		grblQueueDock_->setFeatures(QDockWidget::DockWidgetFloatable | QDockWidget::DockWidgetMovable | QDockWidget::DockWidgetClosable);

		grblQueueDock_->setMinimumWidth(360);



		grblConsoleDock_ = new QDockWidget("Machine Control - Console", this);

		grblConsoleDock_->setObjectName(QStringLiteral("GrblConsoleDock"));

		grblConsoleDock_->setAllowedAreas(Qt::AllDockWidgetAreas);

		grblConsoleDock_->setFeatures(QDockWidget::DockWidgetFloatable | QDockWidget::DockWidgetMovable | QDockWidget::DockWidgetClosable);

		grblConsoleDock_->setMinimumWidth(360);



		auto *connectionContainer = new QWidget(grblConnectionDock_);

		auto *connectionContainerLayout = new QVBoxLayout(connectionContainer);

		connectionContainerLayout->setContentsMargins(8, 8, 8, 8);

		connectionContainerLayout->setSpacing(6);

		applyModernPanelStyle(connectionContainer);

		installAdvanceOnEnter(connectionContainer);



		auto *movementContainer = new QWidget(grblMovementDock_);

		auto *movementContainerLayout = new QVBoxLayout(movementContainer);

		movementContainerLayout->setContentsMargins(8, 8, 8, 8);

		movementContainerLayout->setSpacing(6);

		applyModernPanelStyle(movementContainer);

		installAdvanceOnEnter(movementContainer);



		auto *queueContainer = new QWidget(grblQueueDock_);

		auto *queueContainerLayout = new QVBoxLayout(queueContainer);

		queueContainerLayout->setContentsMargins(8, 8, 8, 8);

		queueContainerLayout->setSpacing(6);

		applyModernPanelStyle(queueContainer);

		installAdvanceOnEnter(queueContainer);



		auto *consoleContainer = new QWidget(grblConsoleDock_);

		auto *consoleContainerLayout = new QVBoxLayout(consoleContainer);

		consoleContainerLayout->setContentsMargins(8, 8, 8, 8);

		consoleContainerLayout->setSpacing(6);

		applyModernPanelStyle(consoleContainer);

		installAdvanceOnEnter(consoleContainer);



		auto *container = connectionContainer;

		auto *connectionGroup = new QGroupBox("Connection", connectionContainer);

		connectionGroup->setCheckable(true);

		connectionGroup->setChecked(true); // expanded by default for discoverability

		setGroupBoxIcon(connectionGroup, ":/icons/connection.svg", "Connection");

		auto *connectionGroupLayout = new QVBoxLayout(connectionGroup);

		connectionGroupLayout->setContentsMargins(10, 4, 10, 4);

		connectionGroupLayout->setSpacing(2);

		auto *connectionBody = new QWidget(connectionGroup);

		auto *connectionLayout = new QVBoxLayout(connectionBody);

		connectionLayout->setSpacing(2);

		connectionLayout->setContentsMargins(0, 0, 0, 0);



		auto *row0 = new QHBoxLayout();

		row0->setSpacing(2);

		row0->setContentsMargins(0, 0, 0, 0);

		grblControllerCombo_ = new QComboBox(container);

		grblNewControllerButton_ = new QPushButton("New", container);

		grblNewControllerButton_->setMinimumHeight(24);

		grblCloneControllerButton_ = new QPushButton("Clone", container);

		grblCloneControllerButton_->setMinimumHeight(24);

		grblCloneControllerButton_->setToolTip("Clone settings from the active controller to another");

		row0->addWidget(new QLabel("Controller:", container));

		row0->addWidget(grblControllerCombo_, 1);

		row0->addWidget(grblNewControllerButton_);

		row0->addWidget(grblCloneControllerButton_);

		connectionLayout->addLayout(row0);



		auto *row1 = new QHBoxLayout();

		row1->setSpacing(2);

		row1->setContentsMargins(0, 0, 0, 0);

		grblPortCombo_ = new QComboBox(container);

		grblPortCombo_->setEditable(true);

		grblPortCombo_->setInsertPolicy(QComboBox::NoInsert);

		if (auto *le = grblPortCombo_->lineEdit()) {

			le->setPlaceholderText("COM3 or 192.168.1.50:23");

		}

		grblRefreshPortsButton_ = new QPushButton("Refresh", container);

		grblRefreshPortsButton_->setMinimumHeight(24);

		row1->addWidget(new QLabel("Port:", container));

		row1->addWidget(grblPortCombo_, 1);

		row1->addWidget(grblRefreshPortsButton_);

		connectionLayout->addLayout(row1);



		auto *row1b = new QHBoxLayout();

		grblFirmwareCombo_ = new QComboBox(container);

		grblFirmwareCombo_->addItem("GRBL", "grbl");

		grblFirmwareCombo_->addItem("FluidNC (ESP32)", "fluidnc");

		grblFirmwareCombo_->addItem("grblHAL", "grblhal");

		grblFirmwareCombo_->addItem("Marlin (Laser)", "marlin");

		grblFirmwareCombo_->addItem("Ruida/Trocen (DSP) - upload", "dsp");

		grblFirmwareCombo_->setToolTip(

			"Select the controller firmware profile.\n"

			"This mainly affects safe defaults for Wi‑Fi/TCP connections.");

		row1b->addWidget(new QLabel("Firmware:", container));

		row1b->addWidget(grblFirmwareCombo_, 1);

		connectionLayout->addLayout(row1b);



		auto currentFirmware = [this]() {

			return grblFirmwareCombo_ ? grblFirmwareCombo_->currentData().toString().trimmed().toLower() : QStringLiteral("grbl");

		};

		auto isFirmwareSupportedInThisDock = [currentFirmware]() {

			const QString fw = currentFirmware();

			return fw == QStringLiteral("grbl")

				|| fw == QStringLiteral("fluidnc")

				|| fw == QStringLiteral("grblhal")

				|| fw == QStringLiteral("marlin");

		};

		auto applyFirmwareToController = [this, currentFirmware]() {

			const QString fw = currentFirmware();

			grbl_.setFirmwareProfile(fw == QStringLiteral("marlin") ? laserapp::GrblController::FirmwareProfile::Marlin

				: laserapp::GrblController::FirmwareProfile::GrblLike);

		};

		auto updateFirmwareUi = [this, currentFirmware, isFirmwareSupportedInThisDock]() {

			const QString fw = currentFirmware();

			const bool supported = isFirmwareSupportedInThisDock();

			if (grblConnectButton_) {

				grblConnectButton_->setEnabled(supported && !grbl_.isConnected());

				grblConnectButton_->setToolTip(supported ? QString() : QStringLiteral("This firmware is not supported in the GRBL dock yet."));

			}

			if (grblInfoButton_) {

				grblInfoButton_->setText(fw == QStringLiteral("marlin") ? QStringLiteral("Info (M115)") : QStringLiteral("Info ($I)"));

			}

			if (grblHomeButton_) {

				grblHomeButton_->setText(fw == QStringLiteral("marlin") ? QStringLiteral("Home (G28)") : QStringLiteral("Home ($H)"));

			}

			if (grblUnlockButton_) {

				const bool unlockSupported = (fw != QStringLiteral("marlin"));

				grblUnlockButton_->setText(unlockSupported ? QStringLiteral("Unlock ($X)") : QStringLiteral("Unlock"));

				grblUnlockButton_->setToolTip(unlockSupported ? QString() : QStringLiteral("Marlin does not support GRBL $X unlock."));

				grblUnlockButton_->setEnabled(unlockSupported && grbl_.isConnected() && !grbl_.isSending());

			}

			// For now, only GRBL-like firmwares expose a meaningful '$C' check mode.

			if (grblLog_) {

				// no-op; kept to avoid adding new UI surface.

			}

		};



		auto *row2 = new QHBoxLayout();

		row2->setSpacing(2);

		row2->setContentsMargins(0, 0, 0, 0);

		grblBaudCombo_ = new QComboBox(container);

		grblBaudCombo_->addItems({"115200", "230400", "250000", "9600"});

		row2->addWidget(new QLabel("Baud:", container));

		row2->addWidget(grblBaudCombo_, 1);

		connectionLayout->addLayout(row2);



		auto *row2b = new QHBoxLayout();

		row2b->setSpacing(2);

		row2b->setContentsMargins(0, 0, 0, 0);

		grblAssertDtrCheck_ = new QCheckBox("Assert DTR/RTS", container);

		grblAssertDtrCheck_->setChecked(true);

		grblUseJJogCheck_ = new QCheckBox("Use GRBL $J jog", container);

		grblUseJJogCheck_->setChecked(true);

		row2b->addWidget(grblAssertDtrCheck_, 1);

		row2b->addWidget(grblUseJJogCheck_, 1);

		connectionLayout->addLayout(row2b);



		auto *row3 = new QHBoxLayout();

		row3->setSpacing(2);

		row3->setContentsMargins(0, 0, 0, 0);

		grblConnectButton_ = new QPushButton("Connect", container);

		grblConnectButton_->setMinimumHeight(24);

		grblDisconnectButton_ = new QPushButton("Disconnect", container);

		grblDisconnectButton_->setMinimumHeight(24);

		row3->addWidget(grblConnectButton_);

		row3->addWidget(grblDisconnectButton_);

		connectionLayout->addLayout(row3);



		auto *row3a = new QHBoxLayout();

		row3a->setSpacing(2);

		row3a->setContentsMargins(0, 0, 0, 0);

		grblAutoDetectButton_ = new QPushButton("Auto Detect", container);

		grblAutoDetectButton_->setMinimumHeight(24);

		grblStopDetectButton_ = new QPushButton("Stop", container);

		grblStopDetectButton_->setEnabled(false);

		grblStopDetectButton_->setMinimumHeight(24);

		row3a->addWidget(grblAutoDetectButton_);

		connectionLayout->addLayout(row3a);

		grblDetectStatusLabel_ = new QLabel("Idle", container);

		grblDetectStatusLabel_->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);

		grblDetectStatusLabel_->setStyleSheet("color: rgba(16, 185, 210, 180); font-size: 12px;");

		connectionLayout->addWidget(grblDetectStatusLabel_);



		connectionGroupLayout->addWidget(connectionBody);

		connectionBody->setVisible(false);

		connect(connectionGroup, &QGroupBox::toggled, connectionBody, &QWidget::setVisible);

		connectionContainerLayout->addWidget(connectionGroup);



		// ====== COMMANDS PANEL ======

		container = movementContainer;

		auto *movementGroup = new QGroupBox("Commands", movementContainer);

		movementGroup->setCheckable(true);

		movementGroup->setChecked(false);

		setGroupBoxIcon(movementGroup, ":/icons/commands.svg", "Commands");

		auto *movementGroupLayout = new QVBoxLayout(movementGroup);

		movementGroupLayout->setContentsMargins(8, 4, 8, 4);

		movementGroupLayout->setSpacing(2);

		auto *movementBody = new QWidget(movementGroup);

		auto *movementLayout = new QVBoxLayout(movementBody);

		movementLayout->setSpacing(2);

		movementLayout->setContentsMargins(0, 0, 0, 0);



		auto *row3b = new QHBoxLayout();

		row3b->setSpacing(2);

		row3b->setContentsMargins(0, 0, 0, 0);

		grblUnlockButton_ = new QPushButton("Unlock ($X)", container);

		grblUnlockButton_->setMinimumHeight(24);

		grblHomeButton_ = new QPushButton("Home ($H)", container);

		grblHomeButton_->setMinimumHeight(24);

		row3b->addWidget(grblUnlockButton_);

		row3b->addWidget(grblHomeButton_);

		movementLayout->addLayout(row3b);



		auto *row3c = new QHBoxLayout();

		row3c->setSpacing(2);

		row3c->setContentsMargins(0, 0, 0, 0);

		grblInfoButton_ = new QPushButton("Info ($I)", container);

		grblInfoButton_->setMinimumHeight(24);

		auto *grblCheckModeButton = new QPushButton("Check ($C)", container);

		grblCheckModeButton->setMinimumHeight(24);

		grblSettingsButton_ = new QPushButton("Settings", container);

		grblSettingsButton_->setMinimumHeight(24);

		grblSettingsButton_->setEnabled(false);

		grblSettingsButton_->setToolTip("View GRBL configuration settings ($$)");

		row3c->addWidget(grblStopDetectButton_);

		row3c->addWidget(grblInfoButton_);

		row3c->addWidget(grblCheckModeButton);

		row3c->addWidget(grblSettingsButton_);

		movementLayout->addLayout(row3c);



		movementGroupLayout->addWidget(movementBody);

		movementBody->setVisible(true);

		connect(movementGroup, &QGroupBox::toggled, movementBody, &QWidget::setVisible);

		movementGroup->setLayout(movementGroupLayout);

		movementContainerLayout->addWidget(movementGroup);



		// Auto-detect helper (non-blocking serial + LAN scan).

		if (!grblAutoDetector_) {

			GrblAutoDetector::Ui ui;

			ui.portCombo = grblPortCombo_;

			ui.baudCombo = grblBaudCombo_;

			ui.firmwareCombo = grblFirmwareCombo_;

			ui.assertDtrCheck = grblAssertDtrCheck_;

			ui.autoButton = grblAutoDetectButton_;

			ui.stopButton = grblStopDetectButton_;

			ui.statusLabel = grblDetectStatusLabel_;

			grblAutoDetector_ = new GrblAutoDetector(&grbl_, ui, applyFirmwareToController, this);

		}

		if (grblAutoDetectButton_ && grblAutoDetector_) {

			connect(grblAutoDetectButton_, &QPushButton::clicked, this, [this] {

				if (grblAutoDetector_) {

					grblAutoDetector_->start();

				}

			});

		}

		if (grblStopDetectButton_ && grblAutoDetector_) {

			connect(grblStopDetectButton_, &QPushButton::clicked, this, [this] {

				if (grblAutoDetector_) {

					grblAutoDetector_->stop();

				}

			});

		}



		connect(grblSettingsButton_, &QPushButton::clicked, this, [this] {

			showGrblSettingsViewer();

		});



		// Candle-like jogging: fixed increment moves at a chosen feed rate.

		auto *motionGroup = new QGroupBox("Jogging", movementContainer);

		motionGroup->setCheckable(true);

		motionGroup->setChecked(false);

		setGroupBoxIcon(motionGroup, ":/icons/jogging.svg", "Jogging");

		auto *motionGroupLayout = new QVBoxLayout(motionGroup);

		motionGroupLayout->setContentsMargins(8, 4, 8, 4);

		motionGroupLayout->setSpacing(2);

		auto *motionBody = new QWidget(motionGroup);

		auto *motionLayout = new QVBoxLayout(motionBody);

		motionLayout->setSpacing(2);

		motionLayout->setContentsMargins(0, 0, 0, 0);

		auto *jogRow1 = new QHBoxLayout();

		jogRow1->setSpacing(2);

		jogRow1->setContentsMargins(0, 0, 0, 0);

		jogRow1->addWidget(new QLabel("Jog step:", container));

		grblJogStepCombo_ = new QComboBox(container);

		grblJogStepCombo_->addItem("0.1 mm", 0.1);

		grblJogStepCombo_->addItem("1 mm", 1.0);

		grblJogStepCombo_->addItem("10 mm", 10.0);

		jogRow1->addWidget(grblJogStepCombo_, 1);

		motionLayout->addLayout(jogRow1);



		auto *jogRow2 = new QHBoxLayout();

		jogRow2->addWidget(new QLabel("Jog speed:", container));

		grblJogFeedSpin_ = new QSpinBox(container);

		grblJogFeedSpin_->setRange(1, 30000);

		grblJogFeedSpin_->setValue(2000);

		grblJogFeedSpin_->setSuffix(" mm/min");

		jogRow2->addWidget(grblJogFeedSpin_, 1);

		motionLayout->addLayout(jogRow2);



		auto *jogGrid = new QGridLayout();

		jogGrid->setContentsMargins(0, 0, 0, 0);

		jogGrid->setSpacing(4);

		// Enhanced button styling for jogging controls
		const QString jogBtnStyle = 
			"QPushButton { background-color: rgba(100,180,255,0.2); color: #64B4FF; border: 1px solid rgba(100,180,255,0.4); "
			"border-radius: 4px; font-weight: 600; padding: 8px; }"
			"QPushButton:hover { background-color: rgba(100,180,255,0.35); border-color: rgba(100,180,255,0.6); }"
			"QPushButton:pressed { background-color: rgba(100,180,255,0.5); }";

		grblJogYPosButton_ = new QPushButton("↑ Y+", container);

		grblJogYPosButton_->setMinimumHeight(32);

		grblJogYPosButton_->setStyleSheet(jogBtnStyle);

		grblJogYNegButton_ = new QPushButton("↓ Y-", container);

		grblJogYNegButton_->setMinimumHeight(32);

		grblJogYNegButton_->setStyleSheet(jogBtnStyle);

		grblJogXNegButton_ = new QPushButton("← X-", container);

		grblJogXNegButton_->setMinimumHeight(32);

		grblJogXNegButton_->setStyleSheet(jogBtnStyle);

		grblJogXPosButton_ = new QPushButton("→ X+", container);

		grblJogXPosButton_->setMinimumHeight(32);

		grblJogXPosButton_->setStyleSheet(jogBtnStyle);

		grblJogZPosButton_ = new QPushButton("Z+", container);

		grblJogZPosButton_->setMinimumHeight(32);

		grblJogZPosButton_->setStyleSheet(jogBtnStyle);

		grblJogZNegButton_ = new QPushButton("Z-", container);

		grblJogZNegButton_->setMinimumHeight(32);

		grblJogZNegButton_->setStyleSheet(jogBtnStyle);

		jogGrid->addWidget(grblJogYPosButton_, 0, 1);

		jogGrid->addWidget(grblJogXNegButton_, 1, 0);

		jogGrid->addWidget(grblJogXPosButton_, 1, 2);

		jogGrid->addWidget(grblJogYNegButton_, 2, 1);

		jogGrid->addWidget(grblJogZPosButton_, 0, 3);

		jogGrid->addWidget(grblJogZNegButton_, 2, 3);

		motionLayout->addLayout(jogGrid);



		motionGroupLayout->addWidget(motionBody);

		motionBody->setVisible(true);

		connect(motionGroup, &QGroupBox::toggled, motionBody, &QWidget::setVisible);

		motionGroup->setLayout(motionGroupLayout);

		movementContainerLayout->addWidget(motionGroup);



		// ====== QUEUE PANEL ======

		container = queueContainer;

		auto *jobGroup = new QGroupBox("Queue", queueContainer);

		grblQueueGroup_ = jobGroup;

		jobGroup->setCheckable(true);

		jobGroup->setChecked(true);

		setGroupBoxIcon(jobGroup, ":/icons/queue.svg", "Queue");

		auto *jobGroupLayout = new QVBoxLayout(jobGroup);

		jobGroupLayout->setContentsMargins(8, 4, 8, 4);

		jobGroupLayout->setSpacing(2);

		auto *jobBody = new QWidget(jobGroup);

		auto *jobLayout = new QVBoxLayout(jobBody);

		jobLayout->setSpacing(2);

		jobLayout->setContentsMargins(0, 0, 0, 0);

		grblQueueControllerLabel_ = new QLabel(jobBody);

		grblQueueControllerLabel_->setStyleSheet("color: rgba(150, 200, 220, 200); font-size: 11px;");

		jobLayout->addWidget(grblQueueControllerLabel_);

		auto *row4 = new QHBoxLayout();

		row4->setSpacing(2);

		row4->setContentsMargins(0, 0, 0, 0);

		grblSendDocButton_ = new QPushButton("Send Current Document", container);

		grblSendDocButton_->setMinimumHeight(24);

		grblQueueCurrentButton_ = new QPushButton("Queue Current", container);

		grblQueueCurrentButton_->setMinimumHeight(24);

		grblCancelSendButton_ = new QPushButton("Cancel", container);

		grblCancelSendButton_->setMinimumHeight(24);

		row4->addWidget(grblSendDocButton_);

		row4->addWidget(grblQueueCurrentButton_);

		row4->addWidget(grblCancelSendButton_);

		row4->addStretch(1);

		jobLayout->addLayout(row4);



		auto *row4b = new QHBoxLayout();

		row4b->setSpacing(2);

		row4b->setContentsMargins(0, 0, 0, 0);

		grblStartQueueButton_ = new QPushButton("Start Queue", container);

		grblStartQueueButton_->setMinimumHeight(24);

		grblPauseButton_ = new QPushButton("Pause", container);

		grblPauseButton_->setMinimumHeight(24);

		grblResumeButton_ = new QPushButton("Resume", container);

		grblResumeButton_->setMinimumHeight(24);

		row4b->addWidget(grblStartQueueButton_);

		row4b->addWidget(grblPauseButton_);

		row4b->addWidget(grblResumeButton_);

		row4b->addStretch(1);

		jobLayout->addLayout(row4b);



		auto *row4c = new QHBoxLayout();

		row4c->setSpacing(2);

		row4c->setContentsMargins(0, 0, 0, 0);

		grblFrameSelectionButton_ = new QPushButton("Frame Selection", container);

		grblFrameSelectionButton_->setMinimumHeight(24);

		grblFrameRectButton_ = new QPushButton("Frame Rect", container);

		grblFrameRectButton_->setMinimumHeight(24);

	// Frame Again button (hidden by default, shown during framing mode)
	frameAgainButton_ = new QPushButton("Frame Again", container);
	frameAgainButton_->setMinimumHeight(32);
	frameAgainButton_->setStyleSheet("font-weight: bold; background-color: #4CAF50; color: white;");
	frameAgainButton_->setToolTip("Repeat the last frame operation (visible during framing mode)");
	frameAgainButton_->setVisible(false);

		auto *grblFrameSettingsButton = new QPushButton("*", container);

		grblFrameSettingsButton->setMinimumHeight(24);

		grblFrameSettingsButton->setFixedWidth(30);

		grblFrameSettingsButton->setToolTip("Frame Settings (speed, power)");

		row4c->addWidget(grblFrameSelectionButton_);

		row4c->addWidget(grblFrameRectButton_);

		row4c->addWidget(grblFrameSettingsButton);
		row4c->addWidget(frameAgainButton_);

		row4c->addStretch(1);

		jobLayout->addLayout(row4c);

		

		connect(grblFrameSettingsButton, &QPushButton::clicked, this, [this] {

			showFrameSettingsDialog();

		});



		grblQueueList_ = new QListWidget(container);

		grblQueueList_->setSelectionMode(QAbstractItemView::SingleSelection);

		grblQueueList_->setMinimumHeight(80);

		jobLayout->addWidget(grblQueueList_);

		// Inline E-Stop button — always visible in Queue dock for quick access
		auto *queueEStopButton = new QPushButton(QStringLiteral("EMERGENCY STOP"), container);
		queueEStopButton->setFixedHeight(32);
		queueEStopButton->setStyleSheet(QStringLiteral(
			"QPushButton { background-color: #cc2222; color: white; font-weight: bold; border-radius: 4px; }"
			"QPushButton:hover { background-color: #ee3333; }"
			"QPushButton:pressed { background-color: #991111; }"));
		queueEStopButton->setToolTip(QStringLiteral("Emergency Stop — cancel all jobs and halt machine (Ctrl+Shift+Esc)"));
		connect(queueEStopButton, &QPushButton::clicked, this, &MainWindow::emergencyStopAll);
		jobLayout->addWidget(queueEStopButton);



		grblProgressLabel_ = new QLabel("Idle", container);

		jobLayout->addWidget(grblProgressLabel_);

		// Progress bar for active job
		grblQueueProgressBar_ = new QProgressBar(container);
		grblQueueProgressBar_->setRange(0, 100);
		grblQueueProgressBar_->setValue(0);
		grblQueueProgressBar_->setTextVisible(true);
		grblQueueProgressBar_->setFixedHeight(18);
		grblQueueProgressBar_->setVisible(false);
		jobLayout->addWidget(grblQueueProgressBar_);

		// Elapsed / ETA label
		grblQueueEtaLabel_ = new QLabel(container);
		grblQueueEtaLabel_->setStyleSheet(QStringLiteral("color: #888; font-size: 11px;"));
		grblQueueEtaLabel_->setVisible(false);
		jobLayout->addWidget(grblQueueEtaLabel_);

		// Real-time override sliders (Feed % / Power %)
		grblOverrideWidget_ = new QWidget(container);
		grblOverrideWidget_->setVisible(false);
		auto *overrideLayout = new QVBoxLayout(grblOverrideWidget_);
		overrideLayout->setContentsMargins(0, 4, 0, 4);
		overrideLayout->setSpacing(2);
		{
			auto *feedRow = new QHBoxLayout();
			feedRow->setSpacing(4);
			auto *feedLabel = new QLabel(QStringLiteral("Feed:"), grblOverrideWidget_);
			feedLabel->setFixedWidth(40);
			feedLabel->setStyleSheet(QStringLiteral("font-size: 11px;"));
			grblFeedOverrideSlider_ = new QSlider(Qt::Horizontal, grblOverrideWidget_);
			grblFeedOverrideSlider_->setRange(10, 200);
			grblFeedOverrideSlider_->setValue(100);
			grblFeedOverrideSlider_->setTickInterval(10);
			grblFeedOverrideLabel_ = new QLabel(QStringLiteral("100%"), grblOverrideWidget_);
			grblFeedOverrideLabel_->setFixedWidth(38);
			grblFeedOverrideLabel_->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
			grblFeedOverrideLabel_->setStyleSheet(QStringLiteral("font-size: 11px;"));
			feedRow->addWidget(feedLabel);
			auto *feedResetBtn = new QPushButton(QStringLiteral("⟲"), grblOverrideWidget_);
			feedResetBtn->setFixedSize(22, 22);
			feedResetBtn->setCursor(Qt::PointingHandCursor);
			feedResetBtn->setToolTip(QStringLiteral("Reset feed to 100%"));
			feedResetBtn->setStyleSheet(QStringLiteral("QPushButton { border: none; font-size: 11px; } QPushButton:hover { color: #4CAF50; }"));
			connect(feedResetBtn, &QPushButton::clicked, this, [this] { grblFeedOverrideSlider_->setValue(100); });
			feedRow->addWidget(grblFeedOverrideSlider_, 1);
			feedRow->addWidget(grblFeedOverrideLabel_);
			feedRow->addWidget(feedResetBtn);
			overrideLayout->addLayout(feedRow);

			auto *powerRow = new QHBoxLayout();
			powerRow->setSpacing(4);
			auto *powerLabel = new QLabel(QStringLiteral("Power:"), grblOverrideWidget_);
			powerLabel->setFixedWidth(40);
			powerLabel->setStyleSheet(QStringLiteral("font-size: 11px;"));
			grblPowerOverrideSlider_ = new QSlider(Qt::Horizontal, grblOverrideWidget_);
			grblPowerOverrideSlider_->setRange(10, 200);
			grblPowerOverrideSlider_->setValue(100);
			grblPowerOverrideSlider_->setTickInterval(10);
			grblPowerOverrideLabel_ = new QLabel(QStringLiteral("100%"), grblOverrideWidget_);
			grblPowerOverrideLabel_->setFixedWidth(38);
			grblPowerOverrideLabel_->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
			grblPowerOverrideLabel_->setStyleSheet(QStringLiteral("font-size: 11px;"));
			powerRow->addWidget(powerLabel);
			auto *powerResetBtn = new QPushButton(QStringLiteral("⟲"), grblOverrideWidget_);
			powerResetBtn->setFixedSize(22, 22);
			powerResetBtn->setCursor(Qt::PointingHandCursor);
			powerResetBtn->setToolTip(QStringLiteral("Reset power to 100%"));
			powerResetBtn->setStyleSheet(QStringLiteral("QPushButton { border: none; font-size: 11px; } QPushButton:hover { color: #4CAF50; }"));
			connect(powerResetBtn, &QPushButton::clicked, this, [this] { grblPowerOverrideSlider_->setValue(100); });
			powerRow->addWidget(grblPowerOverrideSlider_, 1);
			powerRow->addWidget(grblPowerOverrideLabel_);
			powerRow->addWidget(powerResetBtn);
			overrideLayout->addLayout(powerRow);
		}
		connect(grblFeedOverrideSlider_, &QSlider::valueChanged, this, [this](int v) {
			grblFeedOverrideLabel_->setText(QStringLiteral("%1%").arg(v));
			// GRBL real-time feed override: 0x90=reset, 0x91=+10%, 0x92=-10%, 0x93=+1%, 0x94=-1%
			if (grbl_.isConnected()) {
				grbl_.sendRealtimeChar(char(0x90)); // reset to 100%
				const int delta = v - 100;
				for (int i = 0; i < qAbs(delta / 10); ++i)
					grbl_.sendRealtimeChar(delta > 0 ? char(0x91) : char(0x92));
				for (int i = 0; i < qAbs(delta % 10); ++i)
					grbl_.sendRealtimeChar((delta % 10) > 0 ? char(0x93) : char(0x94));
			}
		});
		connect(grblPowerOverrideSlider_, &QSlider::valueChanged, this, [this](int v) {
			grblPowerOverrideLabel_->setText(QStringLiteral("%1%").arg(v));
			// GRBL real-time spindle/power override: 0x99=reset, 0x9A=+10%, 0x9B=-10%, 0x9C=+1%, 0x9D=-1%
			if (grbl_.isConnected()) {
				grbl_.sendRealtimeChar(char(0x99)); // reset to 100%
				const int delta = v - 100;
				for (int i = 0; i < qAbs(delta / 10); ++i)
					grbl_.sendRealtimeChar(delta > 0 ? char(0x9A) : char(0x9B));
				for (int i = 0; i < qAbs(delta % 10); ++i)
					grbl_.sendRealtimeChar((delta % 10) > 0 ? char(0x9C) : char(0x9D));
			}
		});
		jobLayout->addWidget(grblOverrideWidget_);

		// "Run Again" button — shown after job completion
		grblRunAgainButton_ = new QPushButton(QStringLiteral("▶  Run Again"), container);
		grblRunAgainButton_->setFixedHeight(28);
		grblRunAgainButton_->setVisible(false);
		connect(grblRunAgainButton_, &QPushButton::clicked, this, [this] {
			grblRunAgainButton_->setVisible(false);
			enqueueCurrentDocumentAsGrblJob();
		});
		jobLayout->addWidget(grblRunAgainButton_);



		jobGroupLayout->addWidget(jobBody);

		jobBody->setVisible(true);

		connect(jobGroup, &QGroupBox::toggled, jobBody, &QWidget::setVisible);

		jobGroup->setLayout(jobGroupLayout);

		queueContainerLayout->addWidget(jobGroup);

		// ====== JOB HISTORY PANEL ======
		{
			auto *histGroup = new QGroupBox(QStringLiteral("Job History"), queueContainer);
			histGroup->setCheckable(true);
			histGroup->setChecked(false);
			auto *histGroupLayout = new QVBoxLayout(histGroup);
			histGroupLayout->setContentsMargins(8, 4, 8, 4);
			histGroupLayout->setSpacing(2);
			auto *histBody = new QWidget(histGroup);
			auto *histLayout = new QVBoxLayout(histBody);
			histLayout->setSpacing(2);
			histLayout->setContentsMargins(0, 0, 0, 0);

			auto *histList = new QListWidget(histBody);
			histList->setSelectionMode(QAbstractItemView::NoSelection);
			histList->setMinimumHeight(60);
			histList->setMaximumHeight(160);
			histLayout->addWidget(histList);

			// Populate with recent jobs
			auto populateHistory = [histList]() {
				histList->clear();
				const auto records = laserapp::JobHistory::instance().recentRecords(10);
				if (records.isEmpty()) {
					histList->addItem(QStringLiteral("No jobs recorded yet."));
					return;
				}
				for (const auto &rec : records) {
					const QFileInfo fi(rec.fileName);
					const QString name = fi.fileName().isEmpty() ? QStringLiteral("(untitled)") : fi.fileName();
					QString status;
					switch (rec.result) {
					case laserapp::JobRecord::Result::Completed: status = QStringLiteral("OK"); break;
					case laserapp::JobRecord::Result::Cancelled: status = QStringLiteral("X"); break;
					case laserapp::JobRecord::Result::Error:     status = QStringLiteral("!"); break;
					default:                                     status = QStringLiteral("?"); break;
					}
					const QString dur = rec.durationSeconds > 0
						? QStringLiteral("%1:%2")
							.arg(static_cast<int>(rec.durationSeconds) / 60)
							.arg(static_cast<int>(rec.durationSeconds) % 60, 2, 10, QLatin1Char('0'))
						: QStringLiteral("--:--");
					const QString time = rec.startTime.isValid()
						? rec.startTime.toString(QStringLiteral("MMM d hh:mm"))
						: QStringLiteral("");
					histList->addItem(QStringLiteral("%1  %2  %3  %4").arg(status, name, dur, time));
				}
			};
			populateHistory();

			// Refresh when history changes
			connect(&laserapp::JobHistory::instance(), &laserapp::JobHistory::historyChanged,
				histList, populateHistory);

			histGroupLayout->addWidget(histBody);
			histBody->setVisible(false); // collapsed by default
			connect(histGroup, &QGroupBox::toggled, histBody, &QWidget::setVisible);
			queueContainerLayout->addWidget(histGroup);
		}

		// ====== CONSOLE PANEL ======

		container = consoleContainer;

		auto *consoleGroup = new QGroupBox("Console", consoleContainer);

		consoleGroup->setCheckable(true);

		consoleGroup->setChecked(false);

		setGroupBoxIcon(consoleGroup, ":/icons/console.svg", "Console");

		auto *consoleGroupLayout = new QVBoxLayout(consoleGroup);

		consoleGroupLayout->setContentsMargins(8, 4, 8, 4);

		consoleGroupLayout->setSpacing(2);

		auto *consoleBody = new QWidget(consoleGroup);

		auto *consoleLayout = new QVBoxLayout(consoleBody);

		consoleLayout->setSpacing(2);

		consoleLayout->setContentsMargins(0, 0, 0, 0);



		grblConsoleLogMini_ = new QTextBrowser(consoleContainer);

		grblConsoleLogMini_->setMinimumHeight(140);

		grblConsoleLogMini_->setPlainText("GRBL log will appear here after connecting.\n\n"

			"If the machine won't move: click Info ($I), then try Unlock ($X) + jog.\n"

			"If you get lots of 'ok' but no motion/fan/laser, toggle Check mode ($C) off.\n");

		consoleLayout->addWidget(grblConsoleLogMini_);



		auto *consoleInputRow = new QHBoxLayout();

		consoleInputRow->setSpacing(2);

		consoleInputRow->setContentsMargins(0, 0, 0, 0);

		grblConsoleInput_ = new QLineEdit(consoleContainer);

		grblConsoleInput_->setPlaceholderText("Type command (e.g. $$ or G0 X10)");

		grblConsoleInput_->setMinimumHeight(24);

		auto *consoleSendBtn = new QPushButton("Send", consoleContainer);

		consoleSendBtn->setMinimumHeight(24);

		auto *consoleSaveLogBtn = new QPushButton(QStringLiteral("Save Log"), consoleContainer);
		consoleSaveLogBtn->setMinimumHeight(24);
		consoleSaveLogBtn->setToolTip(QStringLiteral("Save console log to a text file"));
		connect(consoleSaveLogBtn, &QPushButton::clicked, this, [this] {
			if (!grblConsoleLogMini_) return;
			const QString path = QFileDialog::getSaveFileName(this,
				QStringLiteral("Save Console Log"),
				QDir::homePath() + QStringLiteral("/console_log.txt"),
				QStringLiteral("Text Files (*.txt)"));
			if (path.isEmpty()) return;
			QFile file(path);
			if (file.open(QIODevice::WriteOnly | QIODevice::Text)) {
				file.write(grblConsoleLogMini_->toPlainText().toUtf8());
				file.close();
				statusBar()->showMessage(QStringLiteral("Console log saved to %1").arg(path), 4000);
			}
		});

		consoleInputRow->addWidget(grblConsoleInput_, 1);

		consoleInputRow->addWidget(consoleSendBtn);
		consoleInputRow->addWidget(consoleSaveLogBtn);

		consoleLayout->addLayout(consoleInputRow);



		consoleGroupLayout->addWidget(consoleBody);

		consoleBody->setVisible(true);

		connect(consoleGroup, &QGroupBox::toggled, consoleBody, &QWidget::setVisible);

		consoleGroup->setLayout(consoleGroupLayout);

		consoleContainerLayout->addWidget(consoleGroup);

		consoleContainerLayout->addStretch(1);



		// Console panel is the main log view.

		grblLog_ = grblConsoleLogMini_;



		applyCompactValueInputs(connectionContainer);

		applyCompactValueInputs(movementContainer);

		applyCompactValueInputs(queueContainer);

		applyCompactValueInputs(consoleContainer);

		auto applyCompactButtons = [](QWidget *root) {

			if (!root) return;

			root->setStyleSheet(QStringLiteral(

				"QPushButton { padding: 2px 6px; margin: 0px; height: 24px; }"

				"QToolButton { padding: 2px 6px; margin: 0px; height: 24px; }"

				"QComboBox { height: 24px; margin: 0px; }"

				"QSpinBox { height: 24px; margin: 0px; }"

				"QDoubleSpinBox { height: 24px; margin: 0px; }"));

			for (auto *btn : root->findChildren<QPushButton *>()) {

				if (!btn) continue;

				btn->setSizePolicy(QSizePolicy::Minimum, QSizePolicy::Fixed);

				btn->setMinimumWidth(0);

				btn->setMaximumHeight(24);

				btn->setMinimumHeight(24);

			}

			for (auto *btn : root->findChildren<QToolButton *>()) {

				if (!btn) continue;

				btn->setSizePolicy(QSizePolicy::Minimum, QSizePolicy::Fixed);

				btn->setMinimumWidth(0);

				btn->setMaximumHeight(24);

				btn->setMinimumHeight(24);

			}

		};

		applyCompactButtons(connectionContainer);

		applyCompactButtons(movementContainer);

		applyCompactButtons(queueContainer);

		applyCompactButtons(consoleContainer);



		grblConnectionDock_->setWidget(connectionContainer);

		grblMovementDock_->setWidget(movementContainer);

		grblQueueDock_->setWidget(queueContainer);

		grblConsoleDock_->setWidget(consoleContainer);

		// Hide each dock BEFORE addDockWidget so QMainWindowLayout never sees
		// a visible bottom-area dock during startup. Visible docks at addDockWidget
		// time corrupt QMainWindow's internal crect, causing the window to extend
		// behind the taskbar on the first layout event (e.g. right rail click).
		grblConnectionDock_->hide();
		addDockWidget(Qt::BottomDockWidgetArea, grblConnectionDock_);
		grblMovementDock_->hide();
		addDockWidget(Qt::BottomDockWidgetArea, grblMovementDock_);
		grblQueueDock_->hide();
		addDockWidget(Qt::BottomDockWidgetArea, grblQueueDock_);
		grblConsoleDock_->hide();
		addDockWidget(Qt::BottomDockWidgetArea, grblConsoleDock_);



		auto layoutMachineControlDocks = [this]() {

			auto isDocked = [](QDockWidget *dock) {

				return dock && !dock->isFloating();

			};



			if (isDocked(grblQueueDock_)) {

				addDockWidget(Qt::BottomDockWidgetArea, grblQueueDock_);

			}

			if (isDocked(grblConsoleDock_) && isDocked(grblQueueDock_)) {

				splitDockWidget(grblQueueDock_, grblConsoleDock_, Qt::Vertical);

			}

			if (isDocked(grblConnectionDock_) && isDocked(grblQueueDock_)) {

				splitDockWidget(grblQueueDock_, grblConnectionDock_, Qt::Horizontal);

			}

			if (isDocked(grblMovementDock_) && isDocked(grblConnectionDock_)) {

				splitDockWidget(grblConnectionDock_, grblMovementDock_, Qt::Vertical);

			}



			if (isDocked(grblQueueDock_) && isDocked(grblConnectionDock_)) {

				resizeDocks({grblQueueDock_, grblConnectionDock_}, {420, 420}, Qt::Horizontal);

			}

			if (isDocked(grblQueueDock_) && isDocked(grblConsoleDock_)) {

				resizeDocks({grblQueueDock_, grblConsoleDock_}, {320, 320}, Qt::Vertical);

			}

			if (isDocked(grblConnectionDock_) && isDocked(grblMovementDock_)) {

				resizeDocks({grblConnectionDock_, grblMovementDock_}, {320, 340}, Qt::Vertical);

			}

		};



		for (QDockWidget *dock : {grblConnectionDock_, grblMovementDock_, grblQueueDock_, grblConsoleDock_}) {

			if (!dock) continue;

			dock->resize(420, 320);

			dock->hide();

		}



		if (toggleGrblConnectionDockAction_) {

			toggleGrblConnectionDockAction_->setChecked(false);

			connect(toggleGrblConnectionDockAction_, &QAction::toggled, this, [this, layoutMachineControlDocks](bool visible) {

				if (grblConnectionDock_) {

					grblConnectionDock_->setVisible(visible);

					if (visible) {

						if (!grblMovementDock_->isVisible() && !grblQueueDock_->isVisible() && !grblConsoleDock_->isVisible()) {

							layoutMachineControlDocks();

						}

						grblConnectionDock_->raise();

					}

				}

			});

			connect(grblConnectionDock_, &QDockWidget::visibilityChanged, this, [this](bool visible) {

				if (toggleGrblConnectionDockAction_) {

					QSignalBlocker b(toggleGrblConnectionDockAction_);

					toggleGrblConnectionDockAction_->setChecked(visible);

				}

			});

		}

		if (toggleGrblMovementDockAction_) {

			toggleGrblMovementDockAction_->setChecked(false);

			connect(toggleGrblMovementDockAction_, &QAction::toggled, this, [this, layoutMachineControlDocks](bool visible) {

				if (grblMovementDock_) {

					grblMovementDock_->setVisible(visible);

					if (visible) {

						if (!grblConnectionDock_->isVisible() && !grblQueueDock_->isVisible() && !grblConsoleDock_->isVisible()) {

							layoutMachineControlDocks();

						}

						grblMovementDock_->raise();

					}

				}

			});

			connect(grblMovementDock_, &QDockWidget::visibilityChanged, this, [this](bool visible) {

				if (toggleGrblMovementDockAction_) {

					QSignalBlocker b(toggleGrblMovementDockAction_);

					toggleGrblMovementDockAction_->setChecked(visible);

				}

			});

		}

		if (toggleGrblQueueDockAction_) {

			toggleGrblQueueDockAction_->setChecked(false);

			connect(toggleGrblQueueDockAction_, &QAction::toggled, this, [this, layoutMachineControlDocks](bool visible) {

				if (grblQueueDock_) {

					grblQueueDock_->setVisible(visible);

					if (visible) {

						if (!grblConnectionDock_->isVisible() && !grblMovementDock_->isVisible() && !grblConsoleDock_->isVisible()) {

							layoutMachineControlDocks();

						}

						grblQueueDock_->raise();

					}

				}

			});

			connect(grblQueueDock_, &QDockWidget::visibilityChanged, this, [this](bool visible) {

				if (toggleGrblQueueDockAction_) {

					QSignalBlocker b(toggleGrblQueueDockAction_);

					toggleGrblQueueDockAction_->setChecked(visible);

				}

			});

		}

		if (toggleGrblConsoleDockAction_) {

			toggleGrblConsoleDockAction_->setChecked(false);

			connect(toggleGrblConsoleDockAction_, &QAction::toggled, this, [this, layoutMachineControlDocks](bool visible) {

				if (grblConsoleDock_) {

					grblConsoleDock_->setVisible(visible);

					if (visible) {

						if (!grblConnectionDock_->isVisible() && !grblMovementDock_->isVisible() && !grblQueueDock_->isVisible()) {

							layoutMachineControlDocks();

						}

						grblConsoleDock_->raise();

					}

				}

			});

			connect(grblConsoleDock_, &QDockWidget::visibilityChanged, this, [this](bool visible) {

				if (toggleGrblConsoleDockAction_) {

					QSignalBlocker b(toggleGrblConsoleDockAction_);

					toggleGrblConsoleDockAction_->setChecked(visible);

				}

			});

		}



		// Log line handler will be set up later with console integration



		bindActiveGrblCallbacks_ = [this]() {

			const int activeIdx = grblActiveIndex_;

			grbl_.onConnectionChanged = [this, activeIdx](bool connected) {

				handleGrblConnectionChanged(activeIdx, connected, true);

				// Update Phase 6-9 compartments
				const QString machineName = grbl_.isConnected() ? grbl_.portName() : QString();
				if (monitoringDashboard_)
					monitoringDashboard_->updateConnectionState(connected, machineName);

				// Wire active controller to compartments that need it
				auto *ctrl = getActiveController();
				if (machineControlCompartment_)
					machineControlCompartment_->setController(ctrl);
				if (probeCompartment_)
					probeCompartment_->setController(ctrl);
				if (workOffsetCompartment_)
					workOffsetCompartment_->setController(ctrl);

			};

			grbl_.onSendProgress = [this](int sent, int total) {

			if (!grblProgressLabel_) {

				return;

			}

			if (total <= 0) {

				grblProgressLabel_->setText("Idle");

				updateGrblQueueUi();

				// Jog is allowed when connected and not streaming.

				const bool jogEnabled = grbl_.isConnected() && !grbl_.isSending();

				if (grblUnlockButton_) {

					grblUnlockButton_->setEnabled(jogEnabled);

				}

				if (grblHomeButton_) {

					grblHomeButton_->setEnabled(jogEnabled);

				}

				if (grblInfoButton_) {

					grblInfoButton_->setEnabled(jogEnabled);

				}

				if (grblJogStepCombo_) {

					grblJogStepCombo_->setEnabled(jogEnabled);

				}

				if (grblJogFeedSpin_) {

					grblJogFeedSpin_->setEnabled(jogEnabled);

				}

				for (auto *b : {grblJogXNegButton_, grblJogXPosButton_, grblJogYNegButton_, grblJogYPosButton_, grblJogZNegButton_, grblJogZPosButton_}) {

					if (b) {

						b->setEnabled(jogEnabled);

					}

				}

				return;

			}

			grblProgressLabel_->setText(QString("Sending %1/%2").arg(sent).arg(total));

			// Update progress bar and ETA
			if (grblQueueProgressBar_) {
				const int pct = (total > 0) ? static_cast<int>(100LL * sent / total) : 0;
				grblQueueProgressBar_->setValue(pct);
				grblQueueProgressBar_->setVisible(true);
			}
			if (grblQueueEtaLabel_ && total > 0 && sent > 0) {
				const qint64 elapsedMs = grblJobElapsed_.elapsed();
				const double msPerLine = static_cast<double>(elapsedMs) / sent;
				const int remainingLines = total - sent;
				const qint64 etaMs = static_cast<qint64>(msPerLine * remainingLines);
				const int elSec = static_cast<int>(elapsedMs / 1000);
				const int etaSec = static_cast<int>(etaMs / 1000);
				grblQueueEtaLabel_->setText(
					QString("Elapsed %1:%2  |  ETA ~%3:%4")
						.arg(elSec / 60, 2, 10, QLatin1Char('0'))
						.arg(elSec % 60, 2, 10, QLatin1Char('0'))
						.arg(etaSec / 60, 2, 10, QLatin1Char('0'))
						.arg(etaSec % 60, 2, 10, QLatin1Char('0')));
				grblQueueEtaLabel_->setVisible(true);
			}

			if (grblActiveJobIndex_ >= 0 && grblActiveJobIndex_ < grblQueue_.size()) {

				GrblJob &job = grblQueue_[grblActiveJobIndex_];

				job.resumeLine = std::clamp(sent, 0, total);

				job.totalLines = std::max(job.totalLines, total);

				saveGrblQueueCheckpoint();

				if (sent >= total) {

					if (!job.gcodePath.trimmed().isEmpty()) {

						QFile::remove(job.gcodePath);

					}

					grblQueue_.removeAt(grblActiveJobIndex_);

					grblActiveJobIndex_ = -1;

					flushGrblQueueCheckpoint();

					updateGrblQueueUi();

					sleepGuard_.release(); // Allow system sleep after job completion

					if (grblIsQueueRunning_) {

						startNextGrblJobIfAny();

					}

				}

			}

			if (grblUnlockButton_) {

				grblUnlockButton_->setEnabled(false);

			}

			if (grblHomeButton_) {

				grblHomeButton_->setEnabled(false);

			}

			if (grblInfoButton_) {

				grblInfoButton_->setEnabled(false);

			}

			// Disable jog while streaming.

			if (grblJogStepCombo_) {

				grblJogStepCombo_->setEnabled(false);

			}

			if (grblJogFeedSpin_) {

				grblJogFeedSpin_->setEnabled(false);

			}

			for (auto *b : {grblJogXNegButton_, grblJogXPosButton_, grblJogYNegButton_, grblJogYPosButton_, grblJogZNegButton_, grblJogZPosButton_}) {

				if (b) {

					b->setEnabled(false);

				}

			}

			// Update Phase 6-9 monitoring
			if (monitoringDashboard_)
				monitoringDashboard_->updateJobProgress(sent, total);
			if (remoteMonitorServer_ && remoteMonitorServer_->isListening())
				remoteMonitorServer_->broadcastProgress(sent, total, activeMonitorJobId_);

			};

			grbl_.onLogLine = [this](const QString &line) {
				noteGrblResponseEvidence(line);
				updateMachineStatus();

				if (grblLog_ && grblLog_ != grblConsoleLogMini_) {

					grblLog_->append(line.toHtmlEscaped());

				}

				if (grblConsoleLogMini_) {

					grblConsoleLogMini_->append(line.toHtmlEscaped());

					// Auto-scroll to bottom

					QTextCursor cursor = grblConsoleLogMini_->textCursor();

					cursor.movePosition(QTextCursor::End);

					grblConsoleLogMini_->setTextCursor(cursor);

				}

			};

			// Sync console log with main log for the active controller.

			grbl_.onLogLine = [this](const QString &line) {
				noteGrblResponseEvidence(line);
				updateMachineStatus();

				if (grblLog_ && grblLog_ != grblConsoleLogMini_) {

					grblLog_->append(line.toHtmlEscaped());

				}

				if (grblConsoleLogMini_) {

					grblConsoleLogMini_->append(line.toHtmlEscaped());

					QTextCursor cursor = grblConsoleLogMini_->textCursor();

					cursor.movePosition(QTextCursor::End);

					grblConsoleLogMini_->setTextCursor(cursor);

				}

			};

			// Auxiliary I/O job lifecycle callbacks
			grbl_.onJobStarted = [this]() {
				if (auxiliaryManager_) {
					auto &session = activeGrblSession();
					QString jobName;
					int totalLines = 0;
					if (session.activeJobIndex >= 0 && session.activeJobIndex < session.queue.size()) {
						jobName = session.queue[session.activeJobIndex].name;
						totalLines = session.queue[session.activeJobIndex].totalLines;
					}
					int layers = 0;
					if (structuredDoc_.has_value()) {
						layers = static_cast<int>(structuredDoc_->layers.size());
					}
					auxiliaryManager_->setJobContext(jobName, layers, totalLines);
					auxiliaryManager_->onJobStarted();
				}

				// Record job start in history and update dashboard
				{
					auto &session = activeGrblSession();
					QString jobName;
					int totalLines = 0;
					if (session.activeJobIndex >= 0 && session.activeJobIndex < session.queue.size()) {
						jobName = session.queue[session.activeJobIndex].name;
						totalLines = session.queue[session.activeJobIndex].totalLines;
					}
					const QString machineName = grbl_.portName();
					activeMonitorJobId_ = laserapp::JobHistory::instance().recordStart(machineName, jobName, totalLines);
					if (monitoringDashboard_)
						monitoringDashboard_->onJobStarted(activeMonitorJobId_);
				}
			};
			grbl_.onJobPaused = [this]() {
				if (auxiliaryManager_) auxiliaryManager_->onJobPaused();
			};
			grbl_.onJobResumed = [this]() {
				if (auxiliaryManager_) auxiliaryManager_->onJobResumed();
			};
			grbl_.onJobCompleted = [this](bool success) {
				if (auxiliaryManager_) auxiliaryManager_->onJobCompleted(success);

				// Update job history and dashboard
				if (!activeMonitorJobId_.isEmpty()) {
					auto &history = laserapp::JobHistory::instance();
					if (success)
						history.recordCompleted(activeMonitorJobId_);
					else
						history.recordError(activeMonitorJobId_, QStringLiteral("Job failed"));
					if (monitoringDashboard_)
						monitoringDashboard_->onJobFinished(activeMonitorJobId_, success,
							success ? QStringLiteral("Completed") : QStringLiteral("Failed"));
					activeMonitorJobId_.clear();
				}

				// ── User-facing job completion notification ──
				sleepGuard_.release();

				// Build elapsed-time string for summary
				const qint64 elMs = grblJobElapsed_.isValid() ? grblJobElapsed_.elapsed() : 0;
				const int elSec = static_cast<int>(elMs / 1000);
				const QString elStr = QString("%1:%2")
					.arg(elSec / 60, 2, 10, QLatin1Char('0'))
					.arg(elSec % 60, 2, 10, QLatin1Char('0'));

				if (success) {
					statusBar()->showMessage(
						QStringLiteral("Job completed successfully — %1 elapsed").arg(elStr), 15000);
					QApplication::beep();
					if (!isActiveWindow())
						QApplication::alert(this, 5000);
				} else {
					statusBar()->showMessage(
						QStringLiteral("Job stopped / failed — %1 elapsed").arg(elStr), 10000);
					QApplication::alert(this, 3000);
				}

				// Reset progress bar, show Run Again button
				if (grblQueueProgressBar_) {
					grblQueueProgressBar_->setValue(success ? 100 : 0);
					// Hide after a short delay
					QTimer::singleShot(3000, this, [this] {
						if (grblQueueProgressBar_) grblQueueProgressBar_->setVisible(false);
					});
				}
				if (grblQueueEtaLabel_) {
					grblQueueEtaLabel_->setText(
						success ? QStringLiteral("Done in %1").arg(elStr) : QStringLiteral("Stopped"));
					QTimer::singleShot(5000, this, [this] {
						if (grblQueueEtaLabel_) grblQueueEtaLabel_->setVisible(false);
					});
				}
				if (grblRunAgainButton_) grblRunAgainButton_->setVisible(true);
				if (grblOverrideWidget_) grblOverrideWidget_->setVisible(false);
				if (grblProgressLabel_) grblProgressLabel_->setText(QStringLiteral("Idle"));

				// Return head to home position after job (if enabled)
				if (success && grblReturnHomeAfterJob_ && grbl_.isConnected()) {
					grbl_.sendImmediateLine(QStringLiteral("G0 X0 Y0"));
				}

				// Post-job summary dialog (non-modal)
				if (success) {
					auto *summaryDlg = new QDialog(this);
					summaryDlg->setWindowTitle(QStringLiteral("Job Complete"));
					summaryDlg->setAttribute(Qt::WA_DeleteOnClose);
					summaryDlg->setModal(false);
					auto *sl = new QVBoxLayout(summaryDlg);
					sl->setSpacing(8);
					auto *titleLabel = new QLabel(QStringLiteral("<b>Job Completed</b>"), summaryDlg);
					titleLabel->setAlignment(Qt::AlignCenter);
					sl->addWidget(titleLabel);
					sl->addWidget(new QLabel(QStringLiteral("Elapsed: %1").arg(elStr), summaryDlg));
					// Show layer settings
					if (structuredDoc_.has_value()) {
						QString layerInfo;
						for (int i = 0; i < structuredDoc_->layers.size(); ++i) {
							const auto &ly = structuredDoc_->layers[i];
							if (ly.opType == laserapp::LayerOperationType::Label) continue;
							const QString opName = (ly.opType == laserapp::LayerOperationType::Cut) ? QStringLiteral("Cut")
								: (ly.opType == laserapp::LayerOperationType::Engrave) ? QStringLiteral("Engrave")
								: QStringLiteral("Tool");
							layerInfo += QStringLiteral("  %1: %2 — %3 mm/min, %4% power, %5 pass(es)\n")
								.arg(ly.name.isEmpty() ? QStringLiteral("Layer %1").arg(i) : ly.name)
								.arg(opName)
								.arg(ly.feedRateMmPerMin, 0, 'f', 0)
								.arg(ly.powerS / 10)
								.arg(ly.passes);
						}
						if (!layerInfo.isEmpty()) {
							auto *layerLabel = new QLabel(QStringLiteral("Layer Settings:\n%1").arg(layerInfo.trimmed()), summaryDlg);
							layerLabel->setStyleSheet(QStringLiteral("font-family: monospace; font-size: 10pt;"));
							sl->addWidget(layerLabel);
						}
					}
					auto *btnRow = new QHBoxLayout();

					// Save as Material Preset button
					auto *savePresetBtn = new QPushButton(QStringLiteral("Save as Preset"), summaryDlg);
					savePresetBtn->setToolTip(QStringLiteral("Save these layer settings as a new material preset"));
					connect(savePresetBtn, &QPushButton::clicked, this, [this, summaryDlg] {
						if (!structuredDoc_.has_value() || structuredDoc_->layers.isEmpty()) return;
						const auto &ly = structuredDoc_->layers.first();
						bool ok = false;
						const QString name = QInputDialog::getText(summaryDlg,
							QStringLiteral("Save as Material Preset"),
							QStringLiteral("Preset name:"),
							QLineEdit::Normal,
							QStringLiteral("My Material"), &ok);
						if (!ok || name.trimmed().isEmpty()) return;
						ProfilesManager::MaterialProfile mp;
						mp.name = name.trimmed();
						mp.speedMmPerMin = ly.feedRateMmPerMin;
						mp.powerPercent = static_cast<int>(ly.powerS / 10);
						if (ProfilesManager::instance().addMaterial(mp)) {
							ProfilesManager::instance().save();
							statusBar()->showMessage(QStringLiteral("Saved preset '%1'").arg(mp.name), 4000);
						} else {
							statusBar()->showMessage(QStringLiteral("Preset '%1' already exists").arg(mp.name), 4000);
						}
					});
					btnRow->addWidget(savePresetBtn);

					// Export Job Log button
					auto *exportLogBtn = new QPushButton(QStringLiteral("Export Log"), summaryDlg);
					exportLogBtn->setToolTip(QStringLiteral("Save job details to a text file"));
					connect(exportLogBtn, &QPushButton::clicked, this, [this, summaryDlg, elStr] {
						const QString path = QFileDialog::getSaveFileName(summaryDlg,
							QStringLiteral("Export Job Log"), QDir::homePath() + QStringLiteral("/job_log.txt"),
							QStringLiteral("Text Files (*.txt)"));
						if (path.isEmpty()) return;
						QFile file(path);
						if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) return;
						QTextStream ts(&file);
						ts << QStringLiteral("AxisGlam Job Log\n");
						ts << QStringLiteral("Date: %1\n").arg(QDateTime::currentDateTime().toString(Qt::ISODate));
						ts << QStringLiteral("Elapsed: %1\n\n").arg(elStr);
						if (structuredDoc_.has_value()) {
							ts << QStringLiteral("Layer Settings:\n");
							for (int i = 0; i < structuredDoc_->layers.size(); ++i) {
								const auto &ly = structuredDoc_->layers[i];
								if (ly.opType == laserapp::LayerOperationType::Label) continue;
								const QString opName = (ly.opType == laserapp::LayerOperationType::Cut) ? QStringLiteral("Cut")
									: (ly.opType == laserapp::LayerOperationType::Engrave) ? QStringLiteral("Engrave")
									: QStringLiteral("Tool");
								ts << QStringLiteral("  %1: %2 — %3 mm/min, %4% power, %5 pass(es)\n")
									.arg(ly.name.isEmpty() ? QStringLiteral("Layer %1").arg(i) : ly.name)
									.arg(opName)
									.arg(ly.feedRateMmPerMin, 0, 'f', 0)
									.arg(ly.powerS / 10)
									.arg(ly.passes);
							}
						}
						ts << QStringLiteral("\nMachine: %1\n").arg(ProfilesManager::instance().activeMachineName());
						file.close();
						statusBar()->showMessage(QStringLiteral("Job log saved to %1").arg(path), 4000);
					});
					btnRow->addWidget(exportLogBtn);

					btnRow->addStretch();
					auto *runAgainBtn = new QPushButton(QStringLiteral("▶ Run Again"), summaryDlg);
					connect(runAgainBtn, &QPushButton::clicked, this, [this, summaryDlg] {
						summaryDlg->close();
						enqueueCurrentDocumentAsGrblJob();
					});
					auto *closeBtn = new QPushButton(QStringLiteral("Close"), summaryDlg);
					connect(closeBtn, &QPushButton::clicked, summaryDlg, &QDialog::close);
					btnRow->addWidget(runAgainBtn);
					btnRow->addWidget(closeBtn);
					sl->addLayout(btnRow);
					summaryDlg->resize(360, 240);
					summaryDlg->show();
				}
			};

			// Controller reset mid-job: save resume point and offer to restart the job.
			grbl_.onControllerReset = [this](int approximateLine) {
				// Persist the current line as the resume point immediately.
				if (grblActiveJobIndex_ >= 0 && grblActiveJobIndex_ < grblQueue_.size()) {
					grblQueue_[grblActiveJobIndex_].resumeLine = approximateLine;
				}
				flushGrblQueueCheckpoint();

				statusBar()->showMessage(
					QStringLiteral("Controller reset at line %1 — job position saved for resume")
						.arg(approximateLine), 15000);
				QApplication::alert(this, 3000);

				auto *dlg = new QDialog(this);
				dlg->setWindowTitle(QStringLiteral("Controller Reset Detected"));
				dlg->setAttribute(Qt::WA_DeleteOnClose);
				dlg->setModal(false);
				auto *la = new QVBoxLayout(dlg);
				la->setSpacing(10);
				la->setContentsMargins(16, 16, 16, 16);
				auto *lbl = new QLabel(
					QStringLiteral(
						"The GRBL controller reset mid-job at approximately line %1.\n\n"
						"The job position has been saved. After the machine reconnects, "
						"click Resume to continue from where it stopped.")
					.arg(approximateLine), dlg);
				lbl->setWordWrap(true);
				la->addWidget(lbl);
				auto *bb = new QDialogButtonBox(
					QDialogButtonBox::Yes | QDialogButtonBox::No, dlg);
				bb->button(QDialogButtonBox::Yes)->setText(QStringLiteral("Resume when reconnected"));
				bb->button(QDialogButtonBox::No)->setText(QStringLiteral("Cancel (restart from beginning)"));
				la->addWidget(bb);
				connect(bb, &QDialogButtonBox::accepted, dlg, &QDialog::accept);
				connect(bb, &QDialogButtonBox::rejected, dlg, &QDialog::reject);
				connect(dlg, &QDialog::accepted, this, [this]() {
					// Job is still in the queue with resumeLine set; re-arm the queue runner.
					// The job will start from .resumeLine once the machine reconnects.
					if (!grblIsQueueRunning_) {
						grblIsQueueRunning_ = true;
						updateGrblQueueUi();
					}
				});
				connect(dlg, &QDialog::rejected, this, [this]() {
					// User chose to restart — clear the resume point.
					if (grblActiveJobIndex_ >= 0 && grblActiveJobIndex_ < grblQueue_.size()) {
						grblQueue_[grblActiveJobIndex_].resumeLine = 0;
					}
					flushGrblQueueCheckpoint();
				});
				dlg->show();
			};

			// Wire position updates to MachineControlCompartment and remote monitor
			grbl_.onPositionUpdate = [this](double x, double y, double z) {
				laserapp::ControllerStatus st;
				st.connection = laserapp::ConnectionState::Connected;
				st.machineX = x; st.machineY = y; st.machineZ = z;
				st.workX = x; st.workY = y; st.workZ = z;
				if (machineControlCompartment_)
					machineControlCompartment_->updateFromStatus(st);
				if (remoteMonitorServer_ && remoteMonitorServer_->isListening())
					remoteMonitorServer_->broadcastStatus(st);
			};

		};

		if (bindActiveGrblCallbacks_) {

			bindActiveGrblCallbacks_();

		}



		auto sendJog = [this](double dx, double dy, double dz) {

			if (!grblJogStepCombo_ || !grblJogFeedSpin_) {

				return;

			}

			const double step = grblJogStepCombo_->currentData().toDouble();

			const int feed = grblJogFeedSpin_->value();

			// Try active controller first
			if (auto *ctrl = getActiveController()) {
				if (ctrl->connectionState() == laserapp::ConnectionState::Connected) {
					if (!ctrl->jog(dx * step, dy * step, dz * step, static_cast<double>(feed))) {
						statusBar()->showMessage(QString("%1: Jog failed").arg(ctrl->displayName()), 2000);
					}
					return;
				}
			}

			// Fallback to GRBL
			if (!grbl_.isConnected()) {
				return;
			}

			const bool useJ = grblUseJJogCheck_ ? grblUseJJogCheck_->isChecked() : true;

			if (useJ) {

				QString cmd = "$J=G21 G91"; // mm, relative

				if (dx != 0.0) {

					cmd += QString(" X%1").arg(QString::number(dx * step, 'f', 4));

				}

				if (dy != 0.0) {

					cmd += QString(" Y%1").arg(QString::number(dy * step, 'f', 4));

				}

				if (dz != 0.0) {

					cmd += QString(" Z%1").arg(QString::number(dz * step, 'f', 4));

				}

				cmd += QString(" F%1").arg(feed);

				grbl_.sendImmediateLine(cmd);

				return;

			}



			// Legacy jog fallback for firmwares where $J is disabled.

			QString move = "G1";

			if (dx != 0.0) {

				move += QString(" X%1").arg(QString::number(dx * step, 'f', 4));

			}

			if (dy != 0.0) {

				move += QString(" Y%1").arg(QString::number(dy * step, 'f', 4));

			}

			if (dz != 0.0) {

				move += QString(" Z%1").arg(QString::number(dz * step, 'f', 4));

			}

			move += QString(" F%1").arg(feed);

			grbl_.sendImmediateLines({"G21", "G91", move, "G90"});

		};



		connect(grblJogXNegButton_, &QPushButton::clicked, this, [sendJog] { sendJog(-1.0, 0.0, 0.0); });

		connect(grblJogXPosButton_, &QPushButton::clicked, this, [sendJog] { sendJog(1.0, 0.0, 0.0); });

		connect(grblJogYNegButton_, &QPushButton::clicked, this, [sendJog] { sendJog(0.0, -1.0, 0.0); });

		connect(grblJogYPosButton_, &QPushButton::clicked, this, [sendJog] { sendJog(0.0, 1.0, 0.0); });

		connect(grblJogZNegButton_, &QPushButton::clicked, this, [sendJog] { sendJog(0.0, 0.0, -1.0); });

		connect(grblJogZPosButton_, &QPushButton::clicked, this, [sendJog] { sendJog(0.0, 0.0, 1.0); });



		auto refreshPorts = [this] {

			if (!grblPortCombo_) {

				return;

			}

			const QString current = grblPortCombo_->currentText();
			// Extract plain port name from display text (may contain " — description")
			const QString currentPort = current.contains(QStringLiteral(" — "))
				? current.left(current.indexOf(QStringLiteral(" — ")))
				: current;

			// Enumerate serial ports in a background thread to avoid blocking UI.
#if LASERAPP_HAS_QT_SERIALPORT
			auto *watcher = new QFutureWatcher<QList<QSerialPortInfo>>(this);
			connect(watcher, &QFutureWatcher<QList<QSerialPortInfo>>::finished, this,
				[this, watcher, currentPort, current]() {
				const auto portInfos = watcher->result();
				watcher->deleteLater();

				if (!grblPortCombo_) return;
				grblPortCombo_->clear();

				for (const auto &pi : portInfos) {
					QString label = pi.portName();
					const QString desc = pi.description();
					if (!desc.isEmpty())
						label += QStringLiteral(" — ") + desc;
					grblPortCombo_->addItem(label);
				}

				int idx = -1;
				for (int i = 0; i < grblPortCombo_->count(); ++i) {
					const QString item = grblPortCombo_->itemText(i);
					const QString itemPort = item.contains(QStringLiteral(" — "))
						? item.left(item.indexOf(QStringLiteral(" — ")))
						: item;
					if (itemPort == currentPort) { idx = i; break; }
				}

				if (idx >= 0) {
					grblPortCombo_->setCurrentIndex(idx);
				} else if (!current.trimmed().isEmpty()) {
					grblPortCombo_->addItem(current);
					grblPortCombo_->setCurrentIndex(grblPortCombo_->count() - 1);
				}
			});
			watcher->setFuture(QtConcurrent::run([]() {
				return QSerialPortInfo::availablePorts();
			}));
#else
			auto *watcher = new QFutureWatcher<QStringList>(this);
			connect(watcher, &QFutureWatcher<QStringList>::finished, this,
				[this, watcher, currentPort, current]() {
				const QStringList portNames = watcher->result();
				watcher->deleteLater();

				if (!grblPortCombo_) return;
				grblPortCombo_->clear();

				for (const auto &name : portNames)
					grblPortCombo_->addItem(name);

				int idx = -1;
				for (int i = 0; i < grblPortCombo_->count(); ++i) {
					const QString item = grblPortCombo_->itemText(i);
					const QString itemPort = item.contains(QStringLiteral(" — "))
						? item.left(item.indexOf(QStringLiteral(" — ")))
						: item;
					if (itemPort == currentPort) { idx = i; break; }
				}

				if (idx >= 0) {
					grblPortCombo_->setCurrentIndex(idx);
				} else if (!current.trimmed().isEmpty()) {
					grblPortCombo_->addItem(current);
					grblPortCombo_->setCurrentIndex(grblPortCombo_->count() - 1);
				}
			});
			watcher->setFuture(QtConcurrent::run([this]() {
				return grbl_.availablePorts();
			}));
#endif
		};



		auto saveGrblUiSettings = [this] {

			if (!grblPortCombo_ || !grblBaudCombo_ || !grblFirmwareCombo_) {

				return;

			}

			QSettings s("AxisGlam", "AxisGlam");

			const QString port = extractPortName(grblPortCombo_->currentText());

			const int baud = grblBaudCombo_->currentText().toInt();

			const QString fw = grblFirmwareCombo_->currentData().toString();

			s.setValue("grbl/port", port);

			s.setValue("grbl/baud", baud);

			s.setValue("grbl/firmware", fw);

			GrblSession &session = activeGrblSession();

			session.portName = port;

			session.baudRate = baud;

			session.firmwareKey = fw.trimmed().toLower();

			if (grblAssertDtrCheck_) {

				s.setValue("grbl/assertDtrRts", grblAssertDtrCheck_->isChecked());

			}

			if (grblUseJJogCheck_) {

				s.setValue("grbl/useJJog", grblUseJJogCheck_->isChecked());

			}

			if (grblFileLogCheck_) {

				const bool enabled = grblFileLogCheck_->isChecked();

				s.setValue("grbl/logEnabled", enabled);

				session.logEnabled = enabled;

			}

			if (grblFileLogPathEdit_) {

				const QString path = grblFileLogPathEdit_->text().trimmed();

				s.setValue("grbl/logPath", path);

				session.logPath = path;

			}

		};



		auto isSerialPortName = [this](const QString &text) {

			const QString t = extractPortName(text);

			if (t.isEmpty()) {

				return false;

			}

			if (t.startsWith("COM", Qt::CaseInsensitive)) {

				return true;

			}

			const QStringList ports = grbl_.availablePorts();

			for (const auto &p : ports) {

				if (QString::compare(p.trimmed(), t, Qt::CaseInsensitive) == 0) {

					return true;

				}

			}

			return false;

		};



		auto updateSerialUiEnabled = [this, isSerialPortName] {

			if (!grblPortCombo_) {

				return;

			}

			const bool isSerial = isSerialPortName(grblPortCombo_->currentText());

			if (grblBaudCombo_) {

				grblBaudCombo_->setEnabled(isSerial);

			}

			if (grblAssertDtrCheck_) {

				grblAssertDtrCheck_->setEnabled(isSerial);

			}

		};



		connect(grblRefreshPortsButton_, &QPushButton::clicked, this, refreshPorts);

#if defined(LASERAPP_USE_ANDROID_SERIAL)
		auto *permissionAutoConnectTimer = new QTimer(this);
		permissionAutoConnectTimer->setSingleShot(true);
		permissionAutoConnectTimer->setInterval(700);
		connect(permissionAutoConnectTimer, &QTimer::timeout, this, [this, permissionAutoConnectTimer]() {
			if (!grblPortCombo_ || !grblConnectButton_ || grbl_.isConnected()) {
				return;
			}

			const QString pendingPort = permissionAutoConnectTimer->property("pendingPort").toString().trimmed();
			int attemptsLeft = permissionAutoConnectTimer->property("attemptsLeft").toInt();
			if (pendingPort.isEmpty() || attemptsLeft <= 0) {
				permissionAutoConnectTimer->setProperty("pendingPort", QString());
				permissionAutoConnectTimer->setProperty("attemptsLeft", 0);
				return;
			}

			if (laserapp::AndroidUsbSerialBridge::hasPermission(pendingPort)) {
				permissionAutoConnectTimer->setProperty("pendingPort", QString());
				permissionAutoConnectTimer->setProperty("attemptsLeft", 0);
				statusBar()->showMessage(QStringLiteral("USB permission granted. Connecting..."), 2500);
				const QString currentPort = extractPortName(grblPortCombo_->currentText());
				if (currentPort.compare(pendingPort, Qt::CaseInsensitive) != 0) {
					grblPortCombo_->setCurrentText(pendingPort);
				}
				grblConnectButton_->click();
				return;
			}

			--attemptsLeft;
			permissionAutoConnectTimer->setProperty("attemptsLeft", attemptsLeft);
			if (attemptsLeft > 0) {
				permissionAutoConnectTimer->start();
			} else {
				permissionAutoConnectTimer->setProperty("pendingPort", QString());
				statusBar()->showMessage(QStringLiteral("USB permission still pending. Tap Connect after approving permission."), 4000);
			}
		});
#endif

		rebuildGrblControllerCombo();

		if (grblControllerCombo_) {

			connect(grblControllerCombo_, &QComboBox::currentIndexChanged, this, [this](int idx) {

				setActiveGrblIndex(idx);

			});

		}

		if (grblNewControllerButton_) {

			connect(grblNewControllerButton_, &QPushButton::clicked, this, [this] {

				const int nextIdx = grblSessions_.size();

				createGrblSession(QString());

				setActiveGrblIndex(nextIdx);

			});

		}

		if (grblCloneControllerButton_) {

			connect(grblCloneControllerButton_, &QPushButton::clicked, this, [this] {

				if (grblSessions_.size() < 2) {

					statusBar()->showMessage("Add another controller first.", 2000);

					return;

				}

				QStringList items;

				QVector<int> indices;

				for (int i = 0; i < grblSessions_.size(); ++i) {

					if (i == grblActiveIndex_) continue;

					items.push_back(grblSessions_[i]->label.isEmpty() ? QString("Controller %1").arg(grblSessions_[i]->id) : grblSessions_[i]->label);

					indices.push_back(i);

				}

				if (items.isEmpty()) {

					statusBar()->showMessage("No target controllers available.", 2000);

					return;

				}

				bool ok = false;

				const QString chosen = QInputDialog::getItem(this, "Clone Controller Settings", "Clone to:", items, 0, false, &ok);

				if (!ok || chosen.trimmed().isEmpty()) {

					return;

				}

				int targetIdx = -1;

				for (int i = 0; i < items.size(); ++i) {

					if (items[i] == chosen) {

						targetIdx = indices[i];

						break;

					}

				}

				if (targetIdx < 0) return;

				GrblSession &src = activeGrblSession();

				GrblSession &dst = *grblSessions_[targetIdx];

				dst.portName = src.portName;

				dst.baudRate = src.baudRate;

				dst.firmwareKey = src.firmwareKey;

				dst.logEnabled = src.logEnabled;

				dst.logPath = src.logPath;

				dst.lastPortName = src.portName;

				dst.lastBaudRate = src.baudRate;

				dst.autoReconnectAttempts = 0;

				if (targetIdx == grblActiveIndex_) {

					setActiveGrblIndex(targetIdx);

				}

				rebuildGrblControllerCombo();

				statusBar()->showMessage("Controller settings cloned.", 2000);

			});

		}

		refreshPorts();

#if defined(LASERAPP_USE_ANDROID_SERIAL)
		// Refresh Android USB list when attach/detach or permission state changes.
		int lastUsbToken = laserapp::AndroidUsbSerialBridge::deviceChangeToken();
		auto *usbRefreshTimer = new QTimer(this);
		usbRefreshTimer->setInterval(1500);
		connect(usbRefreshTimer, &QTimer::timeout, this, [this, refreshPorts, lastUsbToken]() mutable {
			const int token = laserapp::AndroidUsbSerialBridge::deviceChangeToken();
			if (token != lastUsbToken) {
				lastUsbToken = token;
				refreshPorts();
			}
		});
		usbRefreshTimer->start();
#endif



		// Restore last-used connection settings.

		{

			QSettings s("AxisGlam", "AxisGlam");

			const QString savedPort = s.value("grbl/port", QString()).toString().trimmed();

			const int savedBaud = s.value("grbl/baud", 115200).toInt();

			const QString savedFw = s.value("grbl/firmware", QStringLiteral("grbl")).toString().trimmed().toLower();

			const bool savedDtr = s.value("grbl/assertDtrRts", true).toBool();

			const bool savedUseJ = s.value("grbl/useJJog", true).toBool();

			const bool savedLogEnabled = s.value("grbl/logEnabled", false).toBool();

			const QString savedLogPath = s.value("grbl/logPath", QString()).toString().trimmed();



			if (grblAssertDtrCheck_) {

				grblAssertDtrCheck_->setChecked(savedDtr);

			}

			if (grblUseJJogCheck_) {

				grblUseJJogCheck_->setChecked(savedUseJ);

			}

			if (grblFileLogCheck_) {

				grblFileLogCheck_->setChecked(savedLogEnabled);

			}

			if (grblFileLogPathEdit_) {

				grblFileLogPathEdit_->setText(savedLogPath);

			}

			if (grblFirmwareCombo_) {

				int idx = grblFirmwareCombo_->findData(savedFw);

				if (idx < 0) {

					idx = grblFirmwareCombo_->findData(QStringLiteral("grbl"));

				}

				if (idx >= 0) {

					grblFirmwareCombo_->setCurrentIndex(idx);

				}

			}

			if (grblBaudCombo_) {

				const QString baudStr = QString::number(savedBaud);

				int idx = grblBaudCombo_->findText(baudStr);

				if (idx < 0) {

					grblBaudCombo_->addItem(baudStr);

					idx = grblBaudCombo_->findText(baudStr);

				}

				if (idx >= 0) {

					grblBaudCombo_->setCurrentIndex(idx);

				}

			}

			if (grblPortCombo_ && !savedPort.isEmpty()) {

				if (grblPortCombo_->findText(savedPort) < 0) {

					grblPortCombo_->addItem(savedPort);

				}

				grblPortCombo_->setCurrentText(savedPort);

			}



			// Seed active session with restored settings.

			GrblSession &session = activeGrblSession();

			session.portName = savedPort;

			session.baudRate = savedBaud;

			session.firmwareKey = savedFw.isEmpty() ? QStringLiteral("grbl") : savedFw;

			session.logEnabled = savedLogEnabled;

			session.logPath = savedLogPath;

		}

		applyFirmwareToController();

		updateSerialUiEnabled();

		updateFirmwareUi();

		// Silent auto-connect: probe the last-used port in a background thread
		// to avoid blocking the UI. If the port responds, connect on the main
		// thread. If not, start a background retry timer.
		QTimer::singleShot(500, this, [this] {
			if (!grblPortCombo_ || !grblBaudCombo_ || grbl_.isConnected()) {
				return;
			}
			const QString port = extractPortName(grblPortCombo_->currentText());
			if (port.isEmpty()) {
				return;
			}
			// Only attempt serial ports, not TCP entries.
			if (!port.startsWith(QStringLiteral("COM"), Qt::CaseInsensitive)
				&& !port.startsWith(QStringLiteral("/dev/"), Qt::CaseInsensitive)) {
				return;
			}
			const int baud = grblBaudCombo_->currentText().toInt();
			const bool assertDtr = grblAssertDtrCheck_ ? grblAssertDtrCheck_->isChecked() : true;

			// Probe in background thread — try open+close to verify the port
			// responds without freezing the UI.
			auto *watcher = new QFutureWatcher<bool>(this);
			connect(watcher, &QFutureWatcher<bool>::finished, this,
				[this, watcher, port, baud, assertDtr]() {
				const bool portResponds = watcher->result();
				watcher->deleteLater();

				if (!portResponds || grbl_.isConnected()) {
					if (!portResponds && !grbl_.isConnected()) {
						statusBar()->showMessage(
							QStringLiteral("Machine on %1 not responding — will keep trying…").arg(port), 6000);
						startSilentAutoConnectRetry();
					}
					return;
				}
				// Port confirmed alive — connect for real on the main thread.
				if (grblAssertDtrCheck_) {
					grbl_.setAssertDtrRts(grblAssertDtrCheck_->isChecked());
				}
				QString err;
				if (grbl_.connectTo(port, baud, &err)) {
					grblLastPortName_ = port;
					grblLastBaudRate_ = baud;
					grblAutoReconnectAttempts_ = 0;
					GrblSession &session = activeGrblSession();
					session.portName = port;
					session.baudRate = baud;
					if (grblFirmwareCombo_) {
						session.firmwareKey = grblFirmwareCombo_->currentData().toString().trimmed().toLower();
					}
					statusBar()->showMessage(QStringLiteral("Connected to %1").arg(port), 4000);
				} else {
					statusBar()->showMessage(
						QStringLiteral("Machine on %1 not responding — will keep trying…").arg(port), 6000);
					startSilentAutoConnectRetry();
				}
			});
			watcher->setFuture(QtConcurrent::run([port, baud, assertDtr]() -> bool {
#if LASERAPP_HAS_QT_SERIALPORT
				QSerialPort testPort;
				testPort.setPortName(port);
				testPort.setBaudRate(baud);
				testPort.setDataBits(QSerialPort::Data8);
				testPort.setParity(QSerialPort::NoParity);
				testPort.setStopBits(QSerialPort::OneStop);
				testPort.setFlowControl(QSerialPort::NoFlowControl);
				if (testPort.open(QIODevice::ReadWrite)) {
					testPort.close();
					return true;
				}
				return false;
#else
				Q_UNUSED(port)
				Q_UNUSED(baud)
				Q_UNUSED(assertDtr)
				return false;
#endif
			}));
		});



		// Serial-only controls don't apply to TCP.

		connect(grblPortCombo_, &QComboBox::currentTextChanged, this, [updateSerialUiEnabled, saveGrblUiSettings](const QString &) {

			updateSerialUiEnabled();

			saveGrblUiSettings();

		});

		if (grblFirmwareCombo_) {

			connect(grblFirmwareCombo_, &QComboBox::currentIndexChanged, this, [saveGrblUiSettings, applyFirmwareToController, updateFirmwareUi](int) {

				saveGrblUiSettings();

				applyFirmwareToController();

				updateFirmwareUi();

			});

		}

		if (grblBaudCombo_) {

			connect(grblBaudCombo_, &QComboBox::currentTextChanged, this, [saveGrblUiSettings](const QString &) { saveGrblUiSettings(); });

		}

		if (grblAssertDtrCheck_) {

			connect(grblAssertDtrCheck_, &QCheckBox::toggled, this, [saveGrblUiSettings](bool) { saveGrblUiSettings(); });

		}

		if (grblUseJJogCheck_) {

			connect(grblUseJJogCheck_, &QCheckBox::toggled, this, [saveGrblUiSettings](bool) { saveGrblUiSettings(); });

		}

		updateSerialUiEnabled();



		if (grblFileLogCheck_) {

			connect(grblFileLogCheck_, &QCheckBox::toggled, this, [this, saveGrblUiSettings](bool checked) {

				QString path;

				if (grblFileLogPathEdit_) {

					path = grblFileLogPathEdit_->text().trimmed();

				}

				if (checked) {

					if (path.isEmpty()) {

						const QString defaultDir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);

						QDir().mkpath(defaultDir);

						const QString ts = QDateTime::currentDateTime().toString("yyyyMMdd_HHmmss");

						path = QDir(defaultDir).filePath(QStringLiteral("grbl_%1.log").arg(ts));

						if (grblFileLogPathEdit_) grblFileLogPathEdit_->setText(path);

					}

					grbl_.setLogFilePath(path);

				} else {

					grbl_.setLogFilePath(QString());

				}

				GrblSession &session = activeGrblSession();

				session.logEnabled = checked;

				session.logPath = path;

				saveGrblUiSettings();

			});

		}

		if (grblFileLogBrowseButton_) {

			connect(grblFileLogBrowseButton_, &QPushButton::clicked, this, [this, saveGrblUiSettings] {

				const QString start = (grblFileLogPathEdit_ ? grblFileLogPathEdit_->text().trimmed() : QString());

				const QString defaultDir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);

				QString path = QFileDialog::getSaveFileName(nullptr, "Select GRBL log file", start.isEmpty() ? defaultDir : start,

					"Log files (*.log);;All files (*)");

				if (!path.isEmpty()) {

					if (grblFileLogPathEdit_) grblFileLogPathEdit_->setText(path);

					if (grblFileLogCheck_) grblFileLogCheck_->setChecked(true);

					grbl_.setLogFilePath(path);

					GrblSession &session = activeGrblSession();

					session.logEnabled = true;

					session.logPath = path;

					saveGrblUiSettings();

				}

			});

		}



		// If UI restoration enabled file logging, apply it now to the controller.

		if (grblFileLogCheck_ && grblFileLogCheck_->isChecked()) {

			QString p;

			if (grblFileLogPathEdit_) p = grblFileLogPathEdit_->text().trimmed();

			if (p.isEmpty()) {

				const QString defaultDir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);

				QDir().mkpath(defaultDir);

				const QString ts = QDateTime::currentDateTime().toString("yyyyMMdd_HHmmss");

				p = QDir(defaultDir).filePath(QStringLiteral("grbl_%1.log").arg(ts));

				if (grblFileLogPathEdit_) grblFileLogPathEdit_->setText(p);

			}

			grbl_.setLogFilePath(p);

			GrblSession &session = activeGrblSession();

			session.logEnabled = true;

			session.logPath = p;

		}

		connect(grblConnectButton_, &QPushButton::clicked, this, [this, isSerialPortName] {

			// Stop silent auto-connect retry — user is connecting manually.
			stopSilentAutoConnectRetry();

			// --- Ruida DSP controller flow ---

			if (controllerType_ == QStringLiteral("ruida")) {

				connectRuidaController();

				return;

			}

			// --- Smoothieware controller flow ---

			if (controllerType_ == QStringLiteral("smoothie")) {

				connectSmoothieController();

				return;

			}

			// --- Galvo (JCZ/BJJCZ) controller flow ---

			if (controllerType_ == QStringLiteral("galvo")) {

				connectGalvoController();

				return;

			}

			// --- Industrial Modbus TCP controller flow ---

			if (controllerType_ == QStringLiteral("industrial")) {

				connectIndustrialController();

				return;

			}

			// --- Gweike fiber laser controller flow ---

			if (controllerType_ == QStringLiteral("gweike")) {

				connectGweikeController();

				return;

			}

			// Check if selected controller type is supported.

			if (controllerType_ != QStringLiteral("grbl")) {

				const auto info = laserapp::ControllerRegistry::instance().infoFor(controllerType_);

				const QString name = info.displayName.isEmpty() ? controllerType_ : info.displayName;

				QMessageBox::information(this, QStringLiteral("Controller Not Yet Implemented"),

					QStringLiteral("The '%1' controller backend is not yet fully implemented.\n\n"

"Currently GRBL, Ruida DSP, Smoothieware, Galvo, Gweike, and Industrial (Modbus TCP) controllers are supported.\n\n"

						"Please select a supported controller in Machine → Select Machine Type.").arg(name));

				return;

			}

			if (!grblPortCombo_ || !grblBaudCombo_ || !grblFirmwareCombo_) {

				return;

			}

			if (grblAutoDetector_ && grblAutoDetector_->isRunning()) {

				grblAutoDetector_->stop();

			}

			QString err;

			const QString port = extractPortName(grblPortCombo_->currentText());

			const int baud = grblBaudCombo_->currentText().toInt();

			if (port.isEmpty()) {

				statusBar()->showMessage("Select a serial port.", 5000);

				return;

			}

			const bool isSerial = isSerialPortName(port);

			if (isSerial) {

				if (grblAssertDtrCheck_) {

					grbl_.setAssertDtrRts(grblAssertDtrCheck_->isChecked());

				}

				if (!grbl_.connectTo(port, baud, &err)) {

					const bool permissionWait = err.contains(QStringLiteral("permission"), Qt::CaseInsensitive)
						&& (err.contains(QStringLiteral("timed out"), Qt::CaseInsensitive)
							|| err.contains(QStringLiteral("pending"), Qt::CaseInsensitive));
					if (permissionWait) {
						statusBar()->showMessage(QStringLiteral("USB permission pending. Approve the Android dialog, then tap Connect again."), 7000);
						QTimer::singleShot(1200, this, [this] {
							if (grblRefreshPortsButton_) {
								grblRefreshPortsButton_->click();
							}
						});

#if defined(LASERAPP_USE_ANDROID_SERIAL)
						if (permissionAutoConnectTimer) {
							permissionAutoConnectTimer->setProperty("pendingPort", port);
							permissionAutoConnectTimer->setProperty("attemptsLeft", 8);
							permissionAutoConnectTimer->start();
						}
#endif
					}

					QMessageBox::critical(this, "GRBL Connect Failed",
						err.isEmpty() ? QStringLiteral("Could not open serial port %1. Check that the device is connected and not in use by another application.").arg(port) : err);

				} else {

					// Store connection details for auto-reconnect.

					grblLastPortName_ = port;

					grblLastBaudRate_ = baud;

					grblAutoReconnectAttempts_ = 0;

					GrblSession &session = activeGrblSession();

					session.portName = port;

					session.baudRate = baud;

					session.firmwareKey = grblFirmwareCombo_->currentData().toString().trimmed().toLower();

				}

				// Persist last-used serial settings.

				QSettings s("AxisGlam", "AxisGlam");

				s.setValue("grbl/port", port);

				s.setValue("grbl/baud", baud);

				s.setValue("grbl/firmware", grblFirmwareCombo_->currentData().toString());

				if (grblAssertDtrCheck_) {

					s.setValue("grbl/assertDtrRts", grblAssertDtrCheck_->isChecked());

				}

				if (grblUseJJogCheck_) {

					s.setValue("grbl/useJJog", grblUseJJogCheck_->isChecked());

				}

				return;

			}



			// TCP mode (Wi-Fi/Ethernet): accept host or host:port. Default port = 23.

			const QString firmware = grblFirmwareCombo_->currentData().toString().trimmed().toLower();

			if (firmware == QStringLiteral("dsp")) {

				showDspUploadDialog();

				return;

			}

			const quint16 defaultTcpPort = 23;

			auto parseHostPort = [defaultTcpPort](const QString &text, QString *hostOut, quint16 *portOut) {

				if (!hostOut || !portOut) {

					return false;

				}

				QString t = text.trimmed();

				if (t.isEmpty()) {

					return false;

				}

				// Support bracketed IPv6: [fe80::1]:23

				if (t.startsWith('[')) {

					const int close = t.indexOf(']');

					if (close <= 1) {

						return false;

					}

					*hostOut = t.mid(1, close - 1).trimmed();

					quint16 p = defaultTcpPort;

					if (close + 1 < t.size() && t.at(close + 1) == QChar(':')) {

						bool ok = false;

						const int parsed = t.mid(close + 2).toInt(&ok);

						if (ok && parsed > 0 && parsed <= 65535) {

							p = static_cast<quint16>(parsed);

						}

					}

					*portOut = p;

					return !hostOut->isEmpty();

				}



				QString host = t;

				quint16 p = defaultTcpPort;

				const int colonIdx = t.lastIndexOf(':');

				if (colonIdx > 0 && colonIdx + 1 < t.size()) {

					bool ok = false;

					const int parsed = t.mid(colonIdx + 1).toInt(&ok);

					if (ok && parsed > 0 && parsed <= 65535) {

						host = t.left(colonIdx);

						p = static_cast<quint16>(parsed);

					}

				}

				host = host.trimmed();

				if (host.isEmpty()) {

					return false;

				}

				*hostOut = host;

				*portOut = p;

				return true;

			};



			QString host;

			quint16 tcpPort = 23;

			if (!parseHostPort(port, &host, &tcpPort)) {

				QMessageBox::critical(this, "GRBL Connect Failed", "Missing TCP host.");

				return;

			}

			if (host.isEmpty()) {

				QMessageBox::critical(this, "GRBL Connect Failed", "Missing TCP host.");

				return;

			}

			if (!grbl_.connectToTcp(host, tcpPort, &err)) {

				QMessageBox::critical(this, "GRBL Connect Failed",
					err.isEmpty() ? QStringLiteral("Could not connect to %1:%2. Check that the device is powered on and reachable.").arg(host).arg(tcpPort) : err);

			} else {

				// Store connection details for auto-reconnect.

				grblLastPortName_ = port;

				grblLastBaudRate_ = 0; // TCP mode

				grblAutoReconnectAttempts_ = 0;

				GrblSession &session = activeGrblSession();

				session.portName = port;

				session.baudRate = 0;

				session.firmwareKey = grblFirmwareCombo_->currentData().toString().trimmed().toLower();

			}

			// Persist last-used TCP entry as a single string.

			QSettings s("AxisGlam", "AxisGlam");

			s.setValue("grbl/port", port);

			s.setValue("grbl/baud", baud);

			s.setValue("grbl/firmware", grblFirmwareCombo_->currentData().toString());

			if (grblUseJJogCheck_) {

				s.setValue("grbl/useJJog", grblUseJJogCheck_->isChecked());

			}

		});

		connect(grblDisconnectButton_, &QPushButton::clicked, this, [this] {

			// User initiated disconnect - disable auto-reconnect.

			grblAutoReconnectEnabled_ = false;

			grblLastPortName_.clear();

			if (grblAutoReconnectTimer_) {

				grblAutoReconnectTimer_->stop();

			}

			grbl_.disconnect();

			grblAutoReconnectEnabled_ = true; // Re-enable for future connections

		});

		connect(grblInfoButton_, &QPushButton::clicked, this, [this] {

			const QString fw = grblFirmwareCombo_ ? grblFirmwareCombo_->currentData().toString().trimmed().toLower() : QStringLiteral("grbl");

			const QString cmd = (fw == QStringLiteral("marlin")) ? QStringLiteral("M115") : QStringLiteral("$I");

			if (!grbl_.sendImmediateLine(cmd)) {

				statusBar()->showMessage("Info failed (not connected or busy).", 5000);

			}

		});

		connect(grblUnlockButton_, &QPushButton::clicked, this, [this] {
			// Try active controller first
			if (auto *ctrl = getActiveController()) {
				if (ctrl->connectionState() == laserapp::ConnectionState::Connected) {
					if (ctrl->unlock()) {
						statusBar()->showMessage(QString("%1: Unlocked").arg(ctrl->displayName()), 5000);
					} else {
						statusBar()->showMessage(QString("%1: Unlock failed").arg(ctrl->displayName()), 5000);
					}
					return;
				}
			}

			// Fallback to GRBL
			const QString fw = grblFirmwareCombo_ ? grblFirmwareCombo_->currentData().toString().trimmed().toLower() : QStringLiteral("grbl");
			if (fw == QStringLiteral("marlin")) {
				statusBar()->showMessage("Unlock is not supported for Marlin here.", 5000);
				return;
			}
			if (!grbl_.sendImmediateLine("$X")) {
				statusBar()->showMessage("Unlock failed (not connected or busy).", 5000);
			}
		});

		connect(grblHomeButton_, &QPushButton::clicked, this, [this] {
			// Try active controller first
			if (auto *ctrl = getActiveController()) {
				if (ctrl->connectionState() == laserapp::ConnectionState::Connected) {
					if (ctrl->home()) {
						statusBar()->showMessage(QString("%1: Homing...").arg(ctrl->displayName()), 5000);
					} else {
						statusBar()->showMessage(QString("%1: Home failed").arg(ctrl->displayName()), 5000);
					}
					return;
				}
			}

			// Fallback to GRBL
			const QString fw = grblFirmwareCombo_ ? grblFirmwareCombo_->currentData().toString().trimmed().toLower() : QStringLiteral("grbl");
			const QString cmd = (fw == QStringLiteral("marlin")) ? QStringLiteral("G28") : QStringLiteral("$H");
			if (!grbl_.sendImmediateLine(cmd)) {
				statusBar()->showMessage("Home failed (not connected or busy).", 5000);
			}
		});

		connect(grblCancelSendButton_, &QPushButton::clicked, this, [this] {
			// Try active controller first
			if (auto *ctrl = getActiveController()) {
				if (ctrl->connectionState() == laserapp::ConnectionState::Connected && ctrl->isSending()) {
					ctrl->cancelJob();
					statusBar()->showMessage(QString("%1: Job canceled").arg(ctrl->displayName()), 2000);
					return;
				}
			}

			// Fallback to GRBL
			if (grbl_.isSending()) {
				cancelActiveGrblJob();
				statusBar()->showMessage("Send canceled.", 2000);
				return;
			}

			if (!grblQueue_.isEmpty()) {

				const int n = grblQueue_.size();

				for (const auto &j : grblQueue_) {

					if (!j.gcodePath.trimmed().isEmpty()) {

						QFile::remove(j.gcodePath);

					}

				}

				grblQueue_.clear();

				grblActiveJobIndex_ = -1;

				grblIsQueueRunning_ = false;

				flushGrblQueueCheckpoint();

				updateGrblQueueUi();

				if (grbl_.onLogLine) {

					grbl_.onLogLine(QStringLiteral("[queue] cleared %1 job(s)").arg(n));

				}

				statusBar()->showMessage("Queue cleared.", 2000);

				return;

			}

			statusBar()->showMessage("Nothing to cancel.", 1500);

		});

		connect(grblQueueCurrentButton_, &QPushButton::clicked, this, [this] {

			enqueueCurrentDocumentAsGrblJob(false);

		});

		connect(grblStartQueueButton_, &QPushButton::clicked, this, [this] {

			grblIsQueueRunning_ = true;

			startNextGrblJobIfAny();

			updateGrblQueueUi();

			flushGrblQueueCheckpoint();

		});

		connect(grblPauseButton_, &QPushButton::clicked, this, [this] {
			// Try active controller first
			if (auto *ctrl = getActiveController()) {
				if (ctrl->connectionState() == laserapp::ConnectionState::Connected) {
					if (ctrl->pause()) {
						statusBar()->showMessage(QString("%1: Paused").arg(ctrl->displayName()), 5000);
					} else {
						statusBar()->showMessage(QString("%1: Pause failed").arg(ctrl->displayName()), 5000);
					}
					updateGrblQueueUi();
					return;
				}
			}

			// Fallback to GRBL
			if (!grbl_.pause()) {
				statusBar()->showMessage("Pause failed (not connected or not sending).", 5000);
			}
			updateGrblQueueUi();
		});

		connect(grblResumeButton_, &QPushButton::clicked, this, [this] {
			// Try active controller first
			if (auto *ctrl = getActiveController()) {
				if (ctrl->connectionState() == laserapp::ConnectionState::Connected) {
					if (ctrl->resume()) {
						statusBar()->showMessage(QString("%1: Resumed").arg(ctrl->displayName()), 5000);
					} else {
						statusBar()->showMessage(QString("%1: Resume failed").arg(ctrl->displayName()), 5000);
					}
					updateGrblQueueUi();
					return;
				}
			}

			// Fallback to GRBL
			if (!grbl_.resume()) {
				statusBar()->showMessage("Resume failed (not connected or not sending).", 5000);
			}
			updateGrblQueueUi();
		});

		connect(grblFrameSelectionButton_, &QPushButton::clicked, this, [this] {

			enqueueFrameSelectionJob();

		});

		connect(grblFrameRectButton_, &QPushButton::clicked, this, [this] {

			enqueueFrameRectJob();

		});

	connect(frameAgainButton_, &QPushButton::clicked, this, [this] {
		// Trigger Frame All by default
		triggerFrameAll();
	});

		connect(grblCheckModeButton, &QPushButton::clicked, this, [this] {

			const QString fw = grblFirmwareCombo_ ? grblFirmwareCombo_->currentData().toString().trimmed().toLower() : QStringLiteral("grbl");

			if (fw == QStringLiteral("marlin")) {

				statusBar()->showMessage("Check mode is GRBL-only ($C).", 5000);

				return;

			}

			if (!grbl_.sendImmediateLine("$C")) {

				statusBar()->showMessage("Check mode toggle failed (not connected or busy).", 5000);

			}

		});

		if (grblAutoUnlockRelativeCheck_) {

			connect(grblAutoUnlockRelativeCheck_, &QCheckBox::toggled, this, [this](bool on) {

				grblAutoUnlockInRelative_ = on;

				saveMachineType();

			});

		}

		if (grblAirAssistCheck_) {

			connect(grblAirAssistCheck_, &QCheckBox::toggled, this, [this](bool on) {

				grblAirAssistM8_ = on;

				saveMachineType();

			});

		}

		connect(grblSendDocButton_, &QPushButton::clicked, this, [this] {

			enqueueCurrentDocumentAsGrblJob(true);

		});



		// Console input connection

		connect(consoleSendBtn, &QPushButton::clicked, this, [this] {

			QString cmd = grblConsoleInput_->text().trimmed();

			if (cmd.isEmpty()) {

				return;

			}

			grblConsoleInput_->clear();

			if (!grbl_.isConnected()) {

				if (grblConsoleLogMini_) {

					grblConsoleLogMini_->append("<span style=\"color:#ff6666;\">[Error] Not connected</span>");

				}

				return;

			}

			if (grblConsoleLogMini_) {

				grblConsoleLogMini_->append(QString("<span style=\"color:#66ccff;\">→ %1</span>").arg(cmd.toHtmlEscaped()));

			}

			if (!grbl_.sendImmediateLine(cmd)) {

				if (grblConsoleLogMini_) {

					grblConsoleLogMini_->append("<span style=\"color:#ff6666;\">[Error] Failed to send</span>");

				}

				statusBar()->showMessage("Command send failed.", 5000);

			}

		});

		connect(grblConsoleInput_, &QLineEdit::returnPressed, this, [consoleSendBtn] {

			consoleSendBtn->click();

		});



		// Initial state

		grblConnectButton_->setEnabled(true);

		grblDisconnectButton_->setEnabled(false);

		if (grblUnlockButton_) {

			grblUnlockButton_->setEnabled(false);

		}

		if (grblHomeButton_) {

			grblHomeButton_->setEnabled(false);

		}

		if (grblInfoButton_) {

			grblInfoButton_->setEnabled(false);

		}

		if (grblJogStepCombo_) {

			grblJogStepCombo_->setEnabled(false);

		}

		if (grblJogFeedSpin_) {

			grblJogFeedSpin_->setEnabled(false);

		}

		for (auto *b : {grblJogXNegButton_, grblJogXPosButton_, grblJogYNegButton_, grblJogYPosButton_, grblJogZNegButton_, grblJogZPosButton_}) {

			if (b) {

				b->setEnabled(false);

			}

		}

		loadGrblQueueCheckpoint();

		updateGrblQueueUi();

		updateMachineUi();

		updateFirmwareUi();

	}

	// Determine preferred send method based on active machine profile
	MainWindow::SendMethod MainWindow::activeMachinePreferredSendMethod() const {
		const QString activeName = ProfilesManager::instance().activeMachineName().trimmed();
		if (activeName.isEmpty()) return SendMethod::GrblSerial;
		const auto mp = ProfilesManager::instance().machineByName(activeName);
		if (mp.name.trimmed().isEmpty()) return SendMethod::GrblSerial;
		const QJsonObject ex = mp.extras;
		const QString mt = ex.value(QStringLiteral("machineType")).toString().trimmed().toLower();
		
		// Check for Ruida DSP controller
		if (mt == QStringLiteral("ruida_dsp")) {
			return SendMethod::Ruida;
		}
		
		// Check for xTool Wi-Fi capable machines (only prefer Wi-Fi when host is configured)
		const bool wifiConfigured = ex.contains(QStringLiteral("wifiHost"))
			? !ex.value(QStringLiteral("wifiHost")).toString().trimmed().isEmpty()
			: xtoolWifiHostConfigured_;
		if (ex.value(QStringLiteral("xtoolWifiFirstClass")).toBool(false))
			return wifiConfigured ? SendMethod::XtoolWifi : SendMethod::GrblSerial;
		if (ex.contains(QStringLiteral("wifiHost")))
			return wifiConfigured ? SendMethod::XtoolWifi : SendMethod::GrblSerial;
		if (mt.contains(QStringLiteral("xtool")))
			return wifiConfigured ? SendMethod::XtoolWifi : SendMethod::GrblSerial;
		
		// Check for other controller types that need special handling
		// Smoothie supports G-code streaming, so route through the controller
		if (mt == QStringLiteral("smoothie") ||
		    mt == QStringLiteral("industrial")) {
			return SendMethod::GcodeController;
		}
		if (mt == QStringLiteral("centroid") ||
		    mt == QStringLiteral("centroid_cnc") ||
		    mt == QStringLiteral("rottler") ||
		    mt == QStringLiteral("rottler_cnc") ||
		    mt == QStringLiteral("cnc_mill_4axis") ||
		    mt == QStringLiteral("cnc_mill_5axis") ||
		    mt == QStringLiteral("cnc_mill_6axis")) {
			return SendMethod::GrblSerial;
		}
		if (mt == QStringLiteral("galvo_ezcad") ||
		    mt == QStringLiteral("industrial") ||
		    mt == QStringLiteral("k40") ||
		    mt == QStringLiteral("moshiboard") ||
		    mt == QStringLiteral("newly_draw")) {
			return SendMethod::Unsupported;
		}
		
		// Default to GRBL for grbl_laser, grbl_spindle, and unknown types
		return SendMethod::GrblSerial;
	}

	bool MainWindow::activeMachinePrefersWifiSend() const {
		return activeMachinePreferredSendMethod() == SendMethod::XtoolWifi;
	}

	bool MainWindow::supportsLiveSerial() const {
		const QString activeName = ProfilesManager::instance().activeMachineName().trimmed();
		if (activeName.isEmpty()) return false;

		const auto mp = ProfilesManager::instance().machineByName(activeName);
		if (mp.name.trimmed().isEmpty()) return false;

		const QJsonObject ex = mp.extras;
		const QString mt = ex.value(QStringLiteral("machineType")).toString().trimmed().toLower();
		const bool looksSerialFamily = mt.startsWith(QStringLiteral("grbl"))
			|| mt == QStringLiteral("smoothie")
			|| mt == QStringLiteral("grbl_laser")
			|| mt == QStringLiteral("grbl_spindle")
			|| mt == QStringLiteral("grbl_blade")
			|| mt == QStringLiteral("centroid")
			|| mt == QStringLiteral("centroid_cnc")
			|| mt == QStringLiteral("rottler")
			|| mt == QStringLiteral("rottler_cnc")
			|| mt == QStringLiteral("cnc_mill_4axis")
			|| mt == QStringLiteral("cnc_mill_5axis")
			|| mt == QStringLiteral("cnc_mill_6axis");

		if (!looksSerialFamily) {
			return false;
		}

#ifdef Q_OS_ANDROID
		const bool hasConnectedActiveController =
			grblActiveIndex_ >= 0
			&& grblActiveIndex_ < grblSessions_.size()
			&& grblSessions_[grblActiveIndex_]
			&& grblSessions_[grblActiveIndex_]->controller
			&& grblSessions_[grblActiveIndex_]->controller->isConnected();
		if (hasConnectedActiveController) {
			return true;
		}
		const QStringList deviceIds = laserapp::AndroidUsbSerialBridge::listDeviceIds();
		for (const QString &id : deviceIds) {
			if (laserapp::AndroidUsbSerialBridge::supportsSerial(id)) {
				return true;
			}
		}
		return false;
#else
		return true;
#endif
	}

	bool MainWindow::supportsOfflineUpload() const {
		const QString activeName = ProfilesManager::instance().activeMachineName().trimmed();
		if (activeName.isEmpty()) return false;

		const auto mp = ProfilesManager::instance().machineByName(activeName);
		if (mp.name.trimmed().isEmpty()) return false;

		const QJsonObject ex = mp.extras;
		const QString mt = ex.value(QStringLiteral("machineType")).toString().trimmed().toLower();
		if (ex.value(QStringLiteral("supportsOfflineUpload")).toBool(false)) {
			return true;
		}

		const bool isUploadOrientedController =
			mt == QStringLiteral("ruida_dsp")
			|| mt == QStringLiteral("k40")
			|| mt == QStringLiteral("moshiboard")
			|| mt == QStringLiteral("newly_draw")
			|| mt == QStringLiteral("galvo_ezcad");

		if (isUploadOrientedController) {
			return true;
		}

#ifdef Q_OS_ANDROID
		const QStringList deviceIds = laserapp::AndroidUsbSerialBridge::listDeviceIds();
		for (const QString &id : deviceIds) {
			if (laserapp::AndroidUsbSerialBridge::supportsMassStorage(id)) {
				return true;
			}
		}
		return false;
#else
		return false;
#endif
	}

	void MainWindow::startSilentAutoConnectRetry() {
		if (silentAutoConnectTimer_) {
			return; // Already running.
		}
		silentAutoConnectTimer_ = new QTimer(this);
		silentAutoConnectTimer_->setInterval(10000); // 10 seconds
		connect(silentAutoConnectTimer_, &QTimer::timeout, this, [this]() {
			if (grbl_.isConnected()) {
				stopSilentAutoConnectRetry();
				return;
			}
			if (!grblPortCombo_ || !grblBaudCombo_) {
				return;
			}
			const QString port = extractPortName(grblPortCombo_->currentText());
			if (port.isEmpty()) {
				stopSilentAutoConnectRetry();
				return;
			}
			const int baud = grblBaudCombo_->currentText().toInt();

			// Probe port in a background thread so the UI never blocks.
			auto *watcher = new QFutureWatcher<bool>(this);
			connect(watcher, &QFutureWatcher<bool>::finished, this,
				[this, watcher, port, baud]() {
				const bool portResponds = watcher->result();
				watcher->deleteLater();

				if (!portResponds || grbl_.isConnected()) {
					return; // Still offline or already connected — retry next cycle.
				}
				// Port responded — connect for real on the main thread.
				if (grblAssertDtrCheck_) {
					grbl_.setAssertDtrRts(grblAssertDtrCheck_->isChecked());
				}
				QString err;
				if (grbl_.connectTo(port, baud, &err)) {
					grblLastPortName_ = port;
					grblLastBaudRate_ = baud;
					grblAutoReconnectAttempts_ = 0;
					GrblSession &session = activeGrblSession();
					session.portName = port;
					session.baudRate = baud;
					if (grblFirmwareCombo_) {
						session.firmwareKey = grblFirmwareCombo_->currentData().toString().trimmed().toLower();
					}
					statusBar()->showMessage(QStringLiteral("Connected to %1").arg(port), 4000);
					stopSilentAutoConnectRetry();
				}
				// On failure, silently continue — timer will fire again in 10s.
			});
			watcher->setFuture(QtConcurrent::run([port, baud]() -> bool {
#if LASERAPP_HAS_QT_SERIALPORT
				QSerialPort testPort;
				testPort.setPortName(port);
				testPort.setBaudRate(baud);
				testPort.setDataBits(QSerialPort::Data8);
				testPort.setParity(QSerialPort::NoParity);
				testPort.setStopBits(QSerialPort::OneStop);
				testPort.setFlowControl(QSerialPort::NoFlowControl);
				if (testPort.open(QIODevice::ReadWrite)) {
					testPort.close();
					return true;
				}
				return false;
#else
				Q_UNUSED(port)
				Q_UNUSED(baud)
				return false;
#endif
			}));
		});
		silentAutoConnectTimer_->start();
	}

	void MainWindow::stopSilentAutoConnectRetry() {
		if (silentAutoConnectTimer_) {
			silentAutoConnectTimer_->stop();
			silentAutoConnectTimer_->deleteLater();
			silentAutoConnectTimer_ = nullptr;
		}
	}

