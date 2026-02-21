#include "mainwindow.h"
#include "grbl_controller.h"
#include "laser_controller.h"

// Qt Core
#include <QMessageBox>
#include <QGraphicsDropShadowEffect>
#include <QSizePolicy>

// Qt Widgets
#include <QDockWidget>
#include <QWidget>
#include <QLabel>
#include <QPushButton>
#include <QToolButton>
#include <QMenu>
#include <QAction>
#include <QComboBox>
#include <QSpinBox>
#include <QCheckBox>
#include <QSlider>
#include <QTextBrowser>
#include <QGroupBox>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QGridLayout>
#include <QFormLayout>

// Qt Gui
#include <QIcon>
#include <QStyle>

void MainWindow::createRunJobDock() {

		runJobDock_ = new QDockWidget(QStringLiteral("Run Job"), this);

		runJobDock_->setObjectName(QStringLiteral("RunJobDock"));

		runJobDock_->setAllowedAreas(Qt::LeftDockWidgetArea | Qt::RightDockWidgetArea | Qt::BottomDockWidgetArea);

		runJobDock_->setFeatures(QDockWidget::NoDockWidgetFeatures);



		auto *container = new QWidget(runJobDock_);

		auto *root = new QVBoxLayout(container);

		root->setContentsMargins(6, 6, 6, 6);

		root->setSpacing(6);

		installAdvanceOnEnter(container);



		runJobSummaryLabel_ = new QLabel(container);

		runJobSummaryLabel_->setWordWrap(true);

		root->addWidget(runJobSummaryLabel_);



		runJobSetupBox_ = new QGroupBox(QStringLiteral("Job Setup"), container);

		auto *jobSetupLayout = new QVBoxLayout(runJobSetupBox_);

		jobSetupLayout->setContentsMargins(8, 8, 8, 8);

		jobSetupLayout->setSpacing(4);

		runJobSetupLabel_ = new QLabel(runJobSetupBox_);

		runJobSetupLabel_->setWordWrap(true);

		jobSetupLayout->addWidget(runJobSetupLabel_);



		auto *jobSetupBtns = new QHBoxLayout();

		auto *btnJobGcode = new QPushButton(QStringLiteral("G-code…"), runJobSetupBox_);

		btnJobGcode->setToolTip(QStringLiteral("Open G-code settings (work area, kerf, beam, units)."));

		jobSetupBtns->addWidget(btnJobGcode);

		jobSetupBtns->addStretch(1);

		jobSetupLayout->addLayout(jobSetupBtns);

		root->addWidget(runJobSetupBox_);



		runJobEstimateLabel_ = new QLabel(container);

		runJobEstimateLabel_->setWordWrap(true);

		runJobEstimateLabel_->setToolTip(QStringLiteral("Click 'Show Layer Details' for breakdown by layer."));

		root->addWidget(runJobEstimateLabel_);



		// Layer-by-layer estimate details (collapsible)

		runJobDetailsButton_ = new QPushButton(QStringLiteral("Show Layer Details…"), container);

		runJobDetailsButton_->setMinimumHeight(24);

		runJobDetailsButton_->setFlat(true);

		runJobDetailsButton_->setStyleSheet(QStringLiteral("text-align: left; color: #88aaff; text-decoration: underline;"));

		root->addWidget(runJobDetailsButton_);

		connect(runJobDetailsButton_, &QPushButton::clicked, this, [this]() {

			if (!runJobLastHasEstimate_ || runJobLastEstimate_.layers.isEmpty()) {

				statusBar()->showMessage(QStringLiteral("No layer details available. Click 'Update' first."), 2500);

				return;

			}

			showEstimateLayerDetails();

		});



		runJobBoundsLabel_ = new QLabel(container);

		runJobBoundsLabel_->setWordWrap(true);

		root->addWidget(runJobBoundsLabel_);



		auto *btnRow = new QHBoxLayout();

		btnRow->setSpacing(4);

		btnRow->setContentsMargins(0, 0, 0, 0);

		runJobUpdateBtn_ = new QPushButton(QStringLiteral("Update"), container);

		runJobUpdateBtn_->setMinimumHeight(30);

		runJobUpdateBtn_->setToolTip(QStringLiteral("Compute validations + estimated runtime using current settings."));

		runJobProcessBtn_ = new QPushButton(QStringLiteral("Process Job…"), container);

		runJobProcessBtn_->setMinimumHeight(30);

		auto *runJobSendBtn = new QToolButton(container);

		runJobSendBtn->setMinimumHeight(30);

		runJobSendBtn->setPopupMode(QToolButton::MenuButtonPopup);

		auto *runJobSendMenu = new QMenu(runJobSendBtn);

		runJobSendGrblAction_ = runJobSendMenu->addAction(QStringLiteral("Send"));
		runJobQueueGrblAction_ = runJobSendMenu->addAction(QStringLiteral("Queue to GRBL"));
		runJobSendWifiAction_ = runJobSendMenu->addAction(QStringLiteral("Send to xTool Wi-Fi"));

		runJobSendBtn->setDefaultAction(runJobSendGrblAction_);

		runJobSendBtn->setMenu(runJobSendMenu);

		runJobSendBtn->setIcon(neonIcon(QStyle::SP_MediaPlay));

		runJobSendBtn->setIconSize(QSize(16, 16));

		runJobQueueBtn_ = runJobSendBtn;

		runJobSettingsMenuBtn_ = new QToolButton(container);

		runJobSettingsMenuBtn_->setIcon(QIcon(QStringLiteral(":/icons/gear.svg")));

		runJobSettingsMenuBtn_->setToolTip(QStringLiteral("Settings and advanced actions"));

		runJobSettingsMenuBtn_->setPopupMode(QToolButton::InstantPopup);

		runJobSettingsMenuBtn_->setMinimumHeight(30);

		auto *settingsMenu = new QMenu(runJobSettingsMenuBtn_);

		QAction *menuGcode = settingsMenu->addAction(QStringLiteral("G-code Settings…"));

		settingsMenu->addSeparator();

		QAction *menuSelectMachine = settingsMenu->addAction(QStringLiteral("Select Machine…"));

		QAction *menuLoadGcode = settingsMenu->addAction(QStringLiteral("Load G-code…"));

		QAction *menuFrame = settingsMenu->addAction(QStringLiteral("Frame"));

		settingsMenu->addSeparator();

		QAction *menuCenter = settingsMenu->addAction(QStringLiteral("Center Job"));

		QAction *menuFrameBounds = settingsMenu->addAction(QStringLiteral("Frame Job Bounds"));

		QAction *menuFrameOutline = settingsMenu->addAction(QStringLiteral("Frame Outline"));

		menuFrameOutline->setToolTip(QStringLiteral("Frame the actual shape outlines/silhouettes"));

		runJobSettingsMenuBtn_->setMenu(settingsMenu);

		runJobAdvancedToggle_ = new QToolButton(container);

		runJobAdvancedToggle_->setText(QStringLiteral("Advanced"));

		runJobAdvancedToggle_->setCheckable(true);

		runJobAdvancedToggle_->setToolTip(QStringLiteral("Show advanced actions"));

		runJobAdvancedToggle_->setMinimumHeight(30);

		runJobAdvancedToggle_->setIcon(neonIcon(QStyle::SP_ArrowDown));

		runJobAdvancedToggle_->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);

		runJobAdvancedToggle_->setProperty("subtle", true);

		runJobUpdateBtn_->setProperty("primary", true);

		runJobProcessBtn_->setProperty("primary", true);

		runJobSendBtn->setProperty("primary", true);

		btnRow->addWidget(runJobUpdateBtn_);

		btnRow->addWidget(runJobProcessBtn_);

		btnRow->addWidget(runJobSendBtn);

		btnRow->addStretch(1);

		btnRow->addWidget(runJobSettingsMenuBtn_);

		btnRow->addWidget(runJobAdvancedToggle_);

		root->addLayout(btnRow);

		runJobToolpathCheck_ = new QCheckBox(QStringLiteral("Show Toolpath"), container);
		runJobToolpathCheck_->setToolTip(QStringLiteral("Overlay the computed G-code toolpath on the canvas to visualize pathing"));
		root->addWidget(runJobToolpathCheck_);

		// Start From / Job Origin quick controls
		auto *originForm = new QFormLayout();
		originForm->setContentsMargins(0, 0, 0, 0);
		originForm->setSpacing(4);

		runJobStartFromCombo_ = new QComboBox(container);
		runJobStartFromCombo_->addItem(QStringLiteral("Absolute Coords"), int(laserapp::StartFrom::AbsoluteCoords));
		runJobStartFromCombo_->addItem(QStringLiteral("Current Position"), int(laserapp::StartFrom::CurrentPosition));
		runJobStartFromCombo_->addItem(QStringLiteral("User Origin"), int(laserapp::StartFrom::UserOrigin));
		runJobStartFromCombo_->setCurrentIndex(runJobStartFromCombo_->findData(int(lastGcodeSettings_.startFrom)));
		runJobStartFromCombo_->setToolTip(QStringLiteral("Absolute: use machine coordinates.\nCurrent Position: laser head position is job origin (uses G92).\nUser Origin: custom origin point."));
		originForm->addRow(QStringLiteral("Start from:"), runJobStartFromCombo_);

		runJobJobOriginCombo_ = new QComboBox(container);
		runJobJobOriginCombo_->addItem(QStringLiteral("Top-Left"), int(laserapp::JobOrigin::TopLeft));
		runJobJobOriginCombo_->addItem(QStringLiteral("Top"), int(laserapp::JobOrigin::Top));
		runJobJobOriginCombo_->addItem(QStringLiteral("Top-Right"), int(laserapp::JobOrigin::TopRight));
		runJobJobOriginCombo_->addItem(QStringLiteral("Left"), int(laserapp::JobOrigin::Left));
		runJobJobOriginCombo_->addItem(QStringLiteral("Center"), int(laserapp::JobOrigin::Center));
		runJobJobOriginCombo_->addItem(QStringLiteral("Right"), int(laserapp::JobOrigin::Right));
		runJobJobOriginCombo_->addItem(QStringLiteral("Bottom-Left"), int(laserapp::JobOrigin::BottomLeft));
		runJobJobOriginCombo_->addItem(QStringLiteral("Bottom"), int(laserapp::JobOrigin::Bottom));
		runJobJobOriginCombo_->addItem(QStringLiteral("Bottom-Right"), int(laserapp::JobOrigin::BottomRight));
		runJobJobOriginCombo_->setCurrentIndex(runJobJobOriginCombo_->findData(int(lastGcodeSettings_.jobOrigin)));
		runJobJobOriginCombo_->setToolTip(QStringLiteral("Which point of the job bounds is the reference origin."));
		originForm->addRow(QStringLiteral("Job origin:"), runJobJobOriginCombo_);

		// Hide job origin when Absolute Coords is selected
		const bool showOriginInit = (lastGcodeSettings_.startFrom != laserapp::StartFrom::AbsoluteCoords);
		runJobJobOriginCombo_->setVisible(showOriginInit);

		root->addLayout(originForm);

		runJobAdvancedPanel_ = new QWidget(container);

		runJobAdvancedPanel_->setObjectName(QStringLiteral("processJobAdvancedRow"));

		auto *advLayout = new QGridLayout(runJobAdvancedPanel_);

		advLayout->setContentsMargins(4, 4, 4, 4);

		advLayout->setSpacing(6);

		runJobAdvancedPanel_->setVisible(false);

		runJobFixNextBtn_ = new QPushButton(QStringLiteral("Fix Next"), container);

		runJobFixNextBtn_->setMinimumHeight(24);

		runJobFixNextBtn_->setToolTip(QStringLiteral("Open the next missing setup item."));

		runJobSelectMachineBtn_ = new QPushButton(QStringLiteral("Select Machine…"), container);

		runJobSelectMachineBtn_->setMinimumHeight(24);

		runJobFrameBtn_ = new QPushButton(QStringLiteral("Frame"), container);

		runJobFrameBtn_->setMinimumHeight(24);

		runJobFrameOutlineBtn_ = new QPushButton(QStringLiteral("Frame Outline"), container);

		runJobFrameOutlineBtn_->setMinimumHeight(24);

		runJobFrameOutlineBtn_->setToolTip(QStringLiteral("Frame the actual shape outlines/silhouettes (not just bounds)."));

		runJobLoadGcodeBtn_ = new QPushButton(QStringLiteral("Load G-code…"), container);

		runJobLoadGcodeBtn_->setMinimumHeight(24);

		runJobEditSettingsBtn_ = new QPushButton(QStringLiteral("G-code Settings…"), container);

		runJobEditSettingsBtn_->setMinimumHeight(24);

		runJobCenterBtn_ = new QPushButton(QStringLiteral("Center Job"), container);

		runJobCenterBtn_->setMinimumHeight(24);

		runJobCenterBtn_->setToolTip(QStringLiteral("Move the whole job so its bounds are centered in the work area."));

		runJobFrameBoundsBtn_ = new QPushButton(QStringLiteral("Frame Job Bounds"), container);

		runJobFrameBoundsBtn_->setMinimumHeight(24);

		runJobFrameBoundsBtn_->setToolTip(QStringLiteral("Frame the computed job bounds (not selection)."));

		runJobDryRunBtn_ = new QPushButton(QStringLiteral("Dry Run (laser off)"), container);

		runJobDryRunBtn_->setMinimumHeight(24);

		runJobDryRunBtn_->setToolTip(QStringLiteral("Queue the job with laser power forced to S0 (motion only)."));



		int advRow = 0;

		int advCol = 0;

		const int kAdvCols = 4;

		auto addAdv = [&](QWidget *w) {

			if (w) {

				w->setMinimumHeight(20);

				w->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);

			}

			advLayout->addWidget(w, advRow, advCol);

			advCol++;

			if (advCol >= kAdvCols) { advCol = 0; advRow++; }

		};

		addAdv(runJobFixNextBtn_);

		addAdv(runJobSelectMachineBtn_);

		addAdv(runJobFrameBtn_);

		addAdv(runJobFrameOutlineBtn_);

		addAdv(runJobLoadGcodeBtn_);

		addAdv(runJobEditSettingsBtn_);

		addAdv(runJobCenterBtn_);

		addAdv(runJobDryRunBtn_);

		root->addWidget(runJobAdvancedPanel_);



		connect(runJobAdvancedToggle_, &QToolButton::toggled, this, [this](bool checked) {

			if (runJobAdvancedPanel_) runJobAdvancedPanel_->setVisible(checked);

		});



		runJobIssuesBox_ = new QTextBrowser(container);

		runJobIssuesBox_->setMinimumHeight(120);

		runJobIssuesBox_->setOpenExternalLinks(false);

		root->addWidget(runJobIssuesBox_, 1);

		auto applyCompactButtons = [](QWidget *root) {

			if (!root) return;

			root->setStyleSheet(QStringLiteral(

				"QPushButton, QToolButton { padding: 4px 10px; margin: 0px; height: 30px; border-radius: 6px; }"

				"QPushButton { background: rgba(255,255,255,0.06); border: 1px solid rgba(255,255,255,0.16); }"

				"QToolButton { background: rgba(255,255,255,0.06); border: 1px solid rgba(255,255,255,0.16); }"

				"QPushButton:hover, QToolButton:hover { background: rgba(255,255,255,0.12); border-color: rgba(255,255,255,0.28); }"

				"QPushButton[primary=\"true\"], QToolButton[primary=\"true\"] { "

				" background: qlineargradient(x1:0, y1:0, x2:0, y2:1, stop:0 rgba(64,180,255,0.95), stop:1 rgba(52,120,240,0.95)); "

				" border: 1px solid rgba(120,200,255,0.9); color: white; font-weight: 600; }"

				"QPushButton[primary=\"true\"]:hover, QToolButton[primary=\"true\"]:hover { "

				" background: qlineargradient(x1:0, y1:0, x2:0, y2:1, stop:0 rgba(80,200,255,1.0), stop:1 rgba(64,140,255,1.0)); }"));

			for (auto *btn : root->findChildren<QPushButton *>()) {

				if (!btn) continue;

				btn->setSizePolicy(QSizePolicy::Minimum, QSizePolicy::Fixed);

				btn->setMinimumWidth(0);

				btn->setMaximumHeight(30);

				btn->setMinimumHeight(30);

			}

			for (auto *btn : root->findChildren<QToolButton *>()) {

				if (!btn) continue;

				btn->setSizePolicy(QSizePolicy::Minimum, QSizePolicy::Fixed);

				btn->setMinimumWidth(0);

				btn->setMaximumHeight(30);

				btn->setMinimumHeight(30);

			}

		};

		applyCompactButtons(container);



		auto performRunJobAction = [this](const QString &id) {

			if (id == QStringLiteral("select-machine")) {

				if (selectMachineAction_) selectMachineAction_->trigger();

				refreshRunJobDock(true);

				return;

			}

			if (id == QStringLiteral("open")) {

				if (openAction_) openAction_->trigger();

				refreshRunJobDock(true);

				return;

			}

			if (id == QStringLiteral("import-svg")) {

				if (importIntoLayerAction_) importIntoLayerAction_->trigger();

				refreshRunJobDock(true);

				return;

			}

			if (id == QStringLiteral("show-materials")) {

				showMaterialsLibrary(true);

				return;

			}

			if (id == QStringLiteral("show-cuts")) {

				if (toggleOperationsDockAction_) toggleOperationsDockAction_->setChecked(true);

				if (operationsDock_) operationsDock_->raise();

				return;

			}

			if (id == QStringLiteral("auto-map-apply")) {

				showMaterialsLibrary(true);

				if (autoMapAndApplyMaterialButton_ && autoMapAndApplyMaterialButton_->isEnabled()) {

					autoMapAndApplyMaterialButton_->click();

				}

				refreshRunJobDock(true);

				return;

			}

			if (id == QStringLiteral("gcode-settings")) {

				lastGcodeSettings_.machineType = machineType_;

				if (promptGcodeSettings(lastGcodeSettings_)) {

					refreshRunJobDock(true);

				}

				return;

			}

			if (id == QStringLiteral("center-job")) {

				QString why;

				if (!centerJobInWorkspace(&why)) {

					if (!why.trimmed().isEmpty()) statusBar()->showMessage(why, 2500);

				}

				return;

			}

			if (id == QStringLiteral("frame-job")) {

				enqueueFrameJobBounds();

				return;

			}

			if (id == QStringLiteral("update")) {

				refreshRunJobDock(true);

				return;

			}

			if (id == QStringLiteral("process")) {

				if (processJobAction_) processJobAction_->trigger();

				return;

			}

		};



		runJobDock_->setWidget(container);

		addDockWidget(Qt::BottomDockWidgetArea, runJobDock_);

		runJobDock_->hide();



		connect(runJobUpdateBtn_, &QPushButton::clicked, this, [this] {

			refreshRunJobDock(true);

		});

		connect(runJobToolpathCheck_, &QCheckBox::toggled, this, [this](bool checked) {
			showToolpathPreview_ = checked;
			if (checked) {
				refreshRunJobDock(true);
			} else if (preview_) {
				preview_->clearExternalPreview(this, QStringLiteral("toolpath"));
			}
		});

		connect(runJobStartFromCombo_, &QComboBox::activated, this, [this](int) {
			lastGcodeSettings_.startFrom = laserapp::StartFrom(runJobStartFromCombo_->currentData().toInt());
			lastGcodeSettings_.useAbsolute = true;
			// Toggle job origin visibility
			const bool showOrigin = (lastGcodeSettings_.startFrom != laserapp::StartFrom::AbsoluteCoords);
			runJobJobOriginCombo_->setVisible(showOrigin);
			saveMachineType();
			refreshRunJobDock(true);
		});

		connect(runJobJobOriginCombo_, &QComboBox::activated, this, [this](int) {
			lastGcodeSettings_.jobOrigin = laserapp::JobOrigin(runJobJobOriginCombo_->currentData().toInt());
			saveMachineType();
			refreshRunJobDock(true);
		});

		connect(runJobFixNextBtn_, &QPushButton::clicked, this, [this, performRunJobAction] {

			if (runJobNextActionId_.isEmpty()) {

				refreshRunJobDock(true);

			}

			if (!runJobNextActionId_.isEmpty()) {

				performRunJobAction(runJobNextActionId_);

			}

		});

		connect(runJobSelectMachineBtn_, &QPushButton::clicked, this, [this] {

			if (selectMachineAction_) {

				selectMachineAction_->trigger();

			}

			refreshRunJobDock(false);

		});

		connect(runJobFrameBtn_, &QPushButton::clicked, this, [this] {

			frameActiveMachine();

		});

		connect(runJobFrameOutlineBtn_, &QPushButton::clicked, this, [this] {

			enqueueFrameOutline();

		});

		connect(runJobProcessBtn_, &QPushButton::clicked, this, [this] {

			if (processJobAction_) {

				processJobAction_->trigger();

			}

		});

		connect(runJobEditSettingsBtn_, &QPushButton::clicked, this, [this] {

			lastGcodeSettings_.machineType = machineType_;

			if (promptGcodeSettings(lastGcodeSettings_)) {

				refreshRunJobDock(true);

			}

		});

		connect(runJobLoadGcodeBtn_, &QPushButton::clicked, this, [this] {

			openGcodeAndProcess();

		});

		connect(menuGcode, &QAction::triggered, this, [this] {

			lastGcodeSettings_.machineType = machineType_;

			if (promptGcodeSettings(lastGcodeSettings_)) {

				refreshRunJobDock(true);

			}

		});

		connect(menuSelectMachine, &QAction::triggered, this, [this] {

			if (selectMachineAction_) selectMachineAction_->trigger();

			refreshRunJobDock(false);

		});

		connect(menuLoadGcode, &QAction::triggered, this, [this] {

			openGcodeAndProcess();

		});

		connect(menuFrame, &QAction::triggered, this, [this] {

			frameActiveMachine();

		});

		connect(menuCenter, &QAction::triggered, this, [this] {

			QString why;

			if (!centerJobInWorkspace(&why)) {

				if (!why.trimmed().isEmpty()) statusBar()->showMessage(why, 2500);

			}

		});

		connect(menuFrameBounds, &QAction::triggered, this, [this] {

			enqueueFrameJobBounds();

		});

		connect(menuFrameOutline, &QAction::triggered, this, [this] {

			enqueueFrameOutline();

		});

		connect(runJobSettingsMenuBtn_, &QToolButton::clicked, this, [this] {

			// Menu is InstantPopup; click handling remains with the menu.

		});

		connect(runJobCenterBtn_, &QPushButton::clicked, this, [this] {

			QString why;

			if (!centerJobInWorkspace(&why)) {

				if (!why.trimmed().isEmpty()) statusBar()->showMessage(why, 2500);

			}

		});

		connect(runJobFrameBoundsBtn_, &QPushButton::clicked, this, [this] {

			enqueueFrameJobBounds();

		});

		connect(btnJobGcode, &QPushButton::clicked, this, [this] {

			lastGcodeSettings_.machineType = machineType_;

			if (promptGcodeSettings(lastGcodeSettings_)) {

				refreshRunJobDock(true);

			}

		});

		auto queueCurrentJob = [this]() {

			if (!runJobLastHasEstimate_ || runJobLastGcode_.trimmed().isEmpty()) {

				refreshRunJobDock(true);

				if (!runJobLastHasEstimate_ || runJobLastGcode_.trimmed().isEmpty()) {

					QMessageBox::information(this, QStringLiteral("Run Job"), QStringLiteral("No G-code available to queue. Click Update first."));

					return;

				}

			}

			// Route through active streaming controller if available (Smoothie, etc.)
			if (auto *ctrl = getActiveController()) {
				if (ctrl->connectionState() == laserapp::ConnectionState::Connected
					&& ctrl->hasCapability(laserapp::ControllerCap::GcodeStreaming)) {
					if (ctrl->isSending()) {
						QMessageBox::information(this, QStringLiteral("Run Job"),
							QString(QStringLiteral("%1 is already sending.")).arg(ctrl->displayName()));
						return;
					}
					ctrl->sendProgram(runJobLastGcode_);
					statusBar()->showMessage(QString(QStringLiteral("%1: Sending job...")).arg(ctrl->displayName()), 2500);
					refreshRunJobDock(false);
					return;
				}
			}

			if (!runJobLastWarnings_.trimmed().isEmpty()) {

				grbl_.onLogLine(QStringLiteral("[warning] %1").arg(runJobLastWarnings_.trimmed()));

			}

			enqueueGrblGcodeJob(QStringLiteral("Run Job"), runJobLastGcode_, true);

			refreshRunJobDock(false);

		};

		auto sendCurrentJobWifi = [this]() {

			if (!runJobLastHasEstimate_ || runJobLastGcode_.trimmed().isEmpty()) {

				refreshRunJobDock(true);

				if (!runJobLastHasEstimate_ || runJobLastGcode_.trimmed().isEmpty()) {

					QMessageBox::information(this, QStringLiteral("Run Job"), QStringLiteral("No G-code available to send. Click Update first."));

					return;

				}

			}

			sendGcodeToXtoolWifi(runJobLastGcode_, runJobLastWarnings_);

			refreshRunJobDock(false);

		};

		connect(runJobSendGrblAction_, &QAction::triggered, this, [queueCurrentJob]() {

			queueCurrentJob();

		});

		connect(runJobQueueGrblAction_, &QAction::triggered, this, [queueCurrentJob]() {

			queueCurrentJob();

		});

		connect(runJobSendWifiAction_, &QAction::triggered, this, [sendCurrentJobWifi]() {

			sendCurrentJobWifi();

		});

		connect(runJobDryRunBtn_, &QPushButton::clicked, this, [this] {

			if (!runJobLastHasEstimate_ || runJobLastGcode_.trimmed().isEmpty()) {

				refreshRunJobDock(true);

				if (!runJobLastHasEstimate_ || runJobLastGcode_.trimmed().isEmpty()) {

					QMessageBox::information(this, QStringLiteral("Run Job"), QStringLiteral("No G-code available to queue. Click Update first."));

					return;

				}

			}

			QString notes;

			const QString dry = makeDryRunGcodeLaserOff(runJobLastGcode_, &notes);

			// Route through active streaming controller if available (Smoothie, etc.)
			if (auto *ctrl = getActiveController()) {
				if (ctrl->connectionState() == laserapp::ConnectionState::Connected
					&& ctrl->hasCapability(laserapp::ControllerCap::GcodeStreaming)) {
					if (ctrl->isSending()) {
						QMessageBox::information(this, QStringLiteral("Dry Run"),
							QString(QStringLiteral("%1 is already sending.")).arg(ctrl->displayName()));
						return;
					}
					ctrl->sendProgram(dry);
					statusBar()->showMessage(QString(QStringLiteral("%1: Dry run (laser off)...")).arg(ctrl->displayName()), 2500);
					refreshRunJobDock(false);
					return;
				}
			}

			if (!runJobLastWarnings_.trimmed().isEmpty()) {

				grbl_.onLogLine(QStringLiteral("[warning] %1").arg(runJobLastWarnings_.trimmed()));

			}

			if (!notes.trimmed().isEmpty()) {

				grbl_.onLogLine(QStringLiteral("[info] %1").arg(notes.trimmed()));

			}

			enqueueGrblGcodeJob(QStringLiteral("Dry Run (laser off)"), dry, true);

			refreshRunJobDock(false);

		});



		connect(runJobIssuesBox_, &QTextBrowser::anchorClicked, this, [this, performRunJobAction](const QUrl &url) {

			if (url.scheme() != QStringLiteral("runjob")) return;

			QString id = url.toString();

			id = id.mid(QStringLiteral("runjob:").size());

			performRunJobAction(id);

		});



		if (toggleRunJobDockAction_) {

			QSignalBlocker b(toggleRunJobDockAction_);

			toggleRunJobDockAction_->setChecked(false);

			connect(toggleRunJobDockAction_, &QAction::toggled, this, [this](bool visible) {

				if (runJobDock_) {

					runJobDock_->setVisible(visible);

					if (visible) {

						runJobDock_->raise();

						refreshRunJobDock(true);

					}

				}

			});

		}

		connect(runJobDock_, &QDockWidget::visibilityChanged, this, [this](bool visible) {

			if (toggleRunJobDockAction_) {

				QSignalBlocker b(toggleRunJobDockAction_);

				toggleRunJobDockAction_->setChecked(visible);

			}

			if (visible) {

				refreshRunJobDock(true);

			} else if (preview_) {

				preview_->clearExternalPreview(this, QStringLiteral("toolpath"));

			}

		});



		refreshRunJobDock(false);

}

void MainWindow::createRasterSettingsDock() {

		// Raster settings overlay – floats on top of the canvas
		rasterSettingsDock_ = new QWidget(canvasContainer_);

		rasterSettingsDock_->setObjectName(QStringLiteral("RasterSettingsOverlay"));

		rasterSettingsDock_->setAttribute(Qt::WA_StyledBackground, true);

		rasterSettingsDock_->setStyleSheet(

			"QWidget#RasterSettingsOverlay { background: transparent; }");

		const int kRasterOverlayWidth = 300;
		rasterSettingsDock_->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Maximum);
		rasterSettingsDock_->setFixedWidth(kRasterOverlayWidth);


		const auto containerStyle = QStringLiteral(

			"background: qlineargradient(x1:0, y1:0, x2:0, y2:1, "
			"stop:0 rgba(12,16,24,0.88), stop:1 rgba(0,0,0,0.7)); "
			"border: 1px solid rgba(90,185,255,0.45); border-radius: 12px;");

		const auto sectionLabelStyle = QStringLiteral(

			"QLabel { color: rgba(110,200,255,0.8); font-size: 9px; font-weight: 700; "

			"letter-spacing: 0.5px; background: transparent; border: none; }");

		auto *rootLayout = new QVBoxLayout(rasterSettingsDock_);
		rootLayout->setContentsMargins(0, 0, 0, 0);
		rootLayout->setSpacing(6);

		auto *basicBox = new QWidget(rasterSettingsDock_);
		basicBox->setAttribute(Qt::WA_StyledBackground, true);
		basicBox->setStyleSheet(containerStyle);
		basicBox->setFixedWidth(kRasterOverlayWidth);
		auto *container = basicBox;

		auto *layout = new QVBoxLayout(container);

		layout->setContentsMargins(8, 8, 8, 8);

		layout->setSpacing(6);

		installAdvanceOnEnter(container);
		{
			auto *shadow = new QGraphicsDropShadowEffect(basicBox);
			shadow->setBlurRadius(18);
			shadow->setColor(QColor(40, 150, 255, 110));
			shadow->setOffset(0, 6);
			basicBox->setGraphicsEffect(shadow);
		}

		auto *title = new QLabel("RASTER", container);

		title->setStyleSheet(sectionLabelStyle);

		layout->addWidget(title);



		auto *form = new QFormLayout();

		form->setContentsMargins(0, 0, 0, 0);

		form->setSpacing(6);



		rasterQuickModeCombo_ = new QComboBox(container);

		populateRasterModeCombo(rasterQuickModeCombo_, true);

		form->addRow("Mode", rasterQuickModeCombo_);



		rasterQuickDpiSpin_ = new QSpinBox(container);

		rasterQuickDpiSpin_->setRange(50, 20000);

		rasterQuickDpiSpin_->setSuffix(" DPI");

		rasterQuickDpiSpin_->setKeyboardTracking(false);

		form->addRow("DPI", rasterQuickDpiSpin_);



		rasterQuickLevelsSpin_ = new QSpinBox(container);

		rasterQuickLevelsSpin_->setRange(2, 256);

		rasterQuickLevelsSpin_->setKeyboardTracking(false);

		form->addRow("Levels", rasterQuickLevelsSpin_);



		rasterQuickInvertCheck_ = new QCheckBox("Invert", container);

		rasterQuickInvertCheck_->setToolTip("Invert colors: white becomes black and black becomes white (useful for engraving on dark materials)");

		form->addRow(QString(), rasterQuickInvertCheck_);



		rasterQuickBidirCheck_ = new QCheckBox("Bidirectional", container);

		rasterQuickBidirCheck_->setToolTip("Scan in both directions to speed up raster engraving; disable for consistent single-direction passes");

		form->addRow(QString(), rasterQuickBidirCheck_);

		rasterQuickScanStrategyCombo_ = new QComboBox(container);
		rasterQuickScanStrategyCombo_->addItem("Standard", 0);
		rasterQuickScanStrategyCombo_->addItem("Skip Blanks", 1);
		rasterQuickScanStrategyCombo_->addItem("Islands", 2);
		rasterQuickScanStrategyCombo_->setCurrentIndex(1);
		rasterQuickScanStrategyCombo_->setToolTip("Controls how the laser traverses blank regions during raster engraving");
		form->addRow("Scan strategy:", rasterQuickScanStrategyCombo_);

		rasterQuickSkipBlankGapSpin_ = new QDoubleSpinBox(container);
		rasterQuickSkipBlankGapSpin_->setRange(0.1, 50.0);
		rasterQuickSkipBlankGapSpin_->setSingleStep(0.5);
		rasterQuickSkipBlankGapSpin_->setDecimals(1);
		rasterQuickSkipBlankGapSpin_->setSuffix(" mm");
		rasterQuickSkipBlankGapSpin_->setValue(5.0);
		rasterQuickSkipBlankGapSpin_->setKeyboardTracking(false);
		rasterQuickSkipBlankGapSpin_->setToolTip("Minimum blank gap (mm) before using a rapid move");
		form->addRow("Min gap:", rasterQuickSkipBlankGapSpin_);

		layout->addLayout(form);



		layout->addStretch(1);
		rootLayout->addWidget(basicBox);

		rasterQuickModeBox_ = new QWidget(rasterSettingsDock_);
		rasterQuickModeBox_->setAttribute(Qt::WA_StyledBackground, true);
		rasterQuickModeBox_->setStyleSheet(containerStyle);
		rasterQuickModeBox_->setFixedWidth(kRasterOverlayWidth);

		auto *modeLayout = new QVBoxLayout(rasterQuickModeBox_);
		modeLayout->setContentsMargins(8, 8, 8, 8);
		modeLayout->setSpacing(6);

		installAdvanceOnEnter(rasterQuickModeBox_);
		{
			auto *shadow = new QGraphicsDropShadowEffect(rasterQuickModeBox_);
			shadow->setBlurRadius(16);
			shadow->setColor(QColor(40, 150, 255, 90));
			shadow->setOffset(0, 5);
			rasterQuickModeBox_->setGraphicsEffect(shadow);
		}

		auto *modeLabel = new QLabel("MODE", rasterQuickModeBox_);
		modeLabel->setStyleSheet(sectionLabelStyle);
		modeLayout->addWidget(modeLabel);

		rasterQuickModeGroup_ = new QGroupBox(QString(), rasterQuickModeBox_);
		rasterQuickModeGroup_->setStyleSheet(

			"QGroupBox { border: none; margin: 0; padding: 0; }");

		modeLayout->addWidget(rasterQuickModeGroup_);
		rasterQuickModeBox_->setVisible(false);

		auto *modeForm = new QFormLayout(rasterQuickModeGroup_);

		modeForm->setContentsMargins(6, 6, 6, 6);

		modeForm->setSpacing(6);



		rasterQuickThresholdLabel_ = new QLabel("Threshold", rasterQuickModeGroup_);

		auto *thrRow = new QWidget(rasterQuickModeGroup_);

		auto *thrLayout = new QHBoxLayout(thrRow);

		thrLayout->setContentsMargins(0, 0, 0, 0);

		thrLayout->setSpacing(6);

		rasterQuickThresholdAutoCheck_ = new QCheckBox("Auto", thrRow);

		rasterQuickThresholdAutoCheck_->setToolTip("Use Otsu automatic threshold detection");

		rasterQuickThresholdSlider_ = new QSlider(Qt::Horizontal, thrRow);

		rasterQuickThresholdSlider_->setRange(0, 255);

		rasterQuickThresholdSlider_->setValue(128);

		rasterQuickThresholdSlider_->setToolTip("Set threshold: pixels below = black, above = white (0-255)");

		rasterQuickThresholdSpin_ = new QSpinBox(thrRow);

		rasterQuickThresholdSpin_->setRange(0, 255);

		rasterQuickThresholdSpin_->setValue(128);

		rasterQuickThresholdSpin_->setFixedWidth(55);

		rasterQuickThresholdSpin_->setKeyboardTracking(false);

		thrLayout->addWidget(rasterQuickThresholdAutoCheck_);

		thrLayout->addWidget(rasterQuickThresholdSlider_, 1);

		thrLayout->addWidget(rasterQuickThresholdSpin_, 0);

		modeForm->addRow(rasterQuickThresholdLabel_, thrRow);



		rasterQuickMinPowerLabel_ = new QLabel("Min power (S)", rasterQuickModeGroup_);

		rasterQuickMinPowerSpin_ = new QSpinBox(rasterQuickModeGroup_);

		rasterQuickMinPowerSpin_->setRange(0, 100000);

		rasterQuickMinPowerSpin_->setKeyboardTracking(false);

		rasterQuickMinPowerSpin_->setToolTip("Minimum laser power S value for non-white pixels");

		modeForm->addRow(rasterQuickMinPowerLabel_, rasterQuickMinPowerSpin_);



		rasterQuickHeightMapLabel_ = new QLabel("Height map steps", rasterQuickModeGroup_);

		rasterQuickHeightMapStepsSpin_ = new QSpinBox(rasterQuickModeGroup_);

		rasterQuickHeightMapStepsSpin_->setRange(2, 64);

		rasterQuickHeightMapStepsSpin_->setKeyboardTracking(false);

		rasterQuickHeightMapStepsSpin_->setToolTip("Height map steps (2-64). Higher = smoother depth transitions");

		modeForm->addRow(rasterQuickHeightMapLabel_, rasterQuickHeightMapStepsSpin_);



		rasterQuickModeGroup_->setVisible(false);

		rootLayout->addWidget(rasterQuickModeBox_);

		// Stack onto canvas grid cell (1,1) aligned to bottom-right
		if (auto *cGrid = qobject_cast<QGridLayout*>(canvasContainer_->layout())) {

			cGrid->addWidget(rasterSettingsDock_, 1, 1, Qt::AlignBottom | Qt::AlignRight);

		}
		rasterSettingsDock_->hide();



		if (rasterQuickModeCombo_) {

			connect(rasterQuickModeCombo_, QOverload<int>::of(&QComboBox::activated), this, [this](int) {

				if (syncingRasterUi_) return;

				const int mode = rasterQuickModeCombo_->currentData().toInt();

				updateRasterQuickModePanel(mode);

				if (mode < 0) {

					setRasterOverridesEnabledForSelectedImage(false);

					return;

				}

				setRasterOverridesEnabledForSelectedImage(true);

				setRasterOverrideFieldForSelectedImage("Raster Mode", [mode](laserapp::SvgShape &s) {

					s.rasterModeOverride = mode;

				});

			});

		}

		if (rasterQuickDpiSpin_) {

			connect(rasterQuickDpiSpin_, &QSpinBox::editingFinished, this, [this] {

				if (syncingRasterUi_) return;

				setRasterOverrideFieldForSelectedImage("Raster DPI", [this](laserapp::SvgShape &s) {

					s.rasterDpiOverride = rasterQuickDpiSpin_->value();

				});

			});

		}

		if (rasterQuickLevelsSpin_) {

			connect(rasterQuickLevelsSpin_, &QSpinBox::editingFinished, this, [this] {

				if (syncingRasterUi_) return;

				setRasterOverrideFieldForSelectedImage("Raster Power Levels", [this](laserapp::SvgShape &s) {

					s.rasterPowerLevelsOverride = rasterQuickLevelsSpin_->value();

				});

			});

		}

		if (rasterQuickInvertCheck_) {

			connect(rasterQuickInvertCheck_, &QCheckBox::stateChanged, this, [this](int state) {

				if (syncingRasterUi_) return;

				if (state == Qt::PartiallyChecked) return;

				setRasterOverrideFieldForSelectedImage("Raster Invert", [state](laserapp::SvgShape &s) {

					s.rasterInvertOverride = (state == Qt::Checked);

				});

			});

		}

		if (rasterQuickBidirCheck_) {

			connect(rasterQuickBidirCheck_, &QCheckBox::stateChanged, this, [this](int state) {

				if (syncingRasterUi_) return;

				if (state == Qt::PartiallyChecked) return;

				setRasterOverrideFieldForSelectedImage("Raster Bidirectional", [state](laserapp::SvgShape &s) {

					s.rasterBidirectionalOverride = (state == Qt::Checked);

				});

			});

		}

		if (rasterQuickScanStrategyCombo_) {
			connect(rasterQuickScanStrategyCombo_, &QComboBox::activated, this, [this](int) {
				if (syncingRasterUi_) return;
				const int strategy = rasterQuickScanStrategyCombo_->currentData().toInt();
				setRasterOverrideFieldForSelectedImage("Raster Scan Strategy", [strategy](laserapp::SvgShape &s) {
					s.rasterScanStrategyOverride = strategy;
				});
				if (rasterQuickSkipBlankGapSpin_) {
					rasterQuickSkipBlankGapSpin_->setVisible(strategy != 0);
				}
			});
		}

		if (rasterQuickSkipBlankGapSpin_) {
			connect(rasterQuickSkipBlankGapSpin_, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [this](double val) {
				if (syncingRasterUi_) return;
				setRasterOverrideFieldForSelectedImage("Raster Skip Blank Gap", [val](laserapp::SvgShape &s) {
					s.rasterSkipBlankGapMmOverride = val;
				});
			});
		}

		if (rasterQuickThresholdSlider_ && rasterQuickThresholdSpin_) {

			connect(rasterQuickThresholdSlider_, &QSlider::valueChanged, this, [this](int val) {

				if (syncingRasterUi_) return;

				syncingRasterUi_ = true;

				rasterQuickThresholdSpin_->setValue(val);

				syncingRasterUi_ = false;

				setRasterOverrideFieldForSelectedImage("Raster Threshold", [val](laserapp::SvgShape &s) {

					s.rasterThresholdEnabled = true;

					s.rasterThresholdAuto = false;

					s.rasterThresholdValue = val;

				});

			});

			connect(rasterQuickThresholdSpin_, QOverload<int>::of(&QSpinBox::valueChanged), this, [this](int val) {

				if (syncingRasterUi_) return;

				syncingRasterUi_ = true;

				rasterQuickThresholdSlider_->setValue(val);

				syncingRasterUi_ = false;

				setRasterOverrideFieldForSelectedImage("Raster Threshold", [val](laserapp::SvgShape &s) {

					s.rasterThresholdEnabled = true;

					s.rasterThresholdAuto = false;

					s.rasterThresholdValue = val;

				});

			});

		}

		if (rasterQuickThresholdAutoCheck_) {

			connect(rasterQuickThresholdAutoCheck_, &QCheckBox::stateChanged, this, [this](int state) {

				if (syncingRasterUi_) return;

				if (state == Qt::PartiallyChecked) return;

				const bool enabled = (state == Qt::Checked);

				setRasterOverrideFieldForSelectedImage("Raster Threshold Auto", [enabled](laserapp::SvgShape &s) {

					s.rasterThresholdEnabled = true;

					s.rasterThresholdAuto = enabled;

				});

			});

		}

		if (rasterQuickMinPowerSpin_) {

			connect(rasterQuickMinPowerSpin_, &QSpinBox::editingFinished, this, [this] {

				if (syncingRasterUi_) return;

				setRasterOverrideFieldForSelectedImage("Raster Min Power", [this](laserapp::SvgShape &s) {

					s.rasterMinPowerSOverride = rasterQuickMinPowerSpin_->value();

				});

			});

		}

		if (rasterQuickHeightMapStepsSpin_) {

			connect(rasterQuickHeightMapStepsSpin_, &QSpinBox::editingFinished, this, [this] {

				if (syncingRasterUi_) return;

				setRasterOverrideFieldForSelectedImage("Raster Height Map Steps", [this](laserapp::SvgShape &s) {

					s.rasterHeightMapStepsOverride = rasterQuickHeightMapStepsSpin_->value();

				});

			});

		}

}

void MainWindow::updateRasterQuickModePanel(int mode) {

		if (!rasterQuickModeGroup_) return;

		if (mode < 0) {

			rasterQuickModeGroup_->setVisible(false);
			if (rasterQuickModeBox_) rasterQuickModeBox_->setVisible(false);

			return;

		}

		const auto m = static_cast<laserapp::RasterMode>(mode);

		const bool showThreshold = (m == laserapp::RasterMode::AdaptiveThreshold

			|| m == laserapp::RasterMode::EdgeDetect

			|| m == laserapp::RasterMode::LineArt

			|| m == laserapp::RasterMode::Cartoon);

		const bool showMinPower = (m == laserapp::RasterMode::GrayscalePower

			|| m == laserapp::RasterMode::GrayscaleFixedPower);

		const bool showHeightMap = (m == laserapp::RasterMode::HeightMapRelief);



		const bool showModeBox = (showThreshold || showMinPower || showHeightMap);
		rasterQuickModeGroup_->setVisible(showModeBox);
		if (rasterQuickModeBox_) rasterQuickModeBox_->setVisible(showModeBox);

		if (rasterQuickThresholdLabel_) {

			if (m == laserapp::RasterMode::AdaptiveThreshold) {

				rasterQuickThresholdLabel_->setText("Bias");

			} else if (m == laserapp::RasterMode::EdgeDetect) {

				rasterQuickThresholdLabel_->setText("Edge Threshold");

			} else if (m == laserapp::RasterMode::LineArt) {

				rasterQuickThresholdLabel_->setText("Line Threshold");

			} else if (m == laserapp::RasterMode::Cartoon) {

				rasterQuickThresholdLabel_->setText("Edge Threshold");

			} else {

				rasterQuickThresholdLabel_->setText("Threshold");

			}

		}

		if (rasterQuickThresholdAutoCheck_) rasterQuickThresholdAutoCheck_->setVisible(showThreshold);

		if (rasterQuickThresholdSlider_) rasterQuickThresholdSlider_->setVisible(showThreshold);

		if (rasterQuickThresholdSpin_) rasterQuickThresholdSpin_->setVisible(showThreshold);

		if (rasterQuickMinPowerLabel_) rasterQuickMinPowerLabel_->setVisible(showMinPower);

		if (rasterQuickMinPowerSpin_) rasterQuickMinPowerSpin_->setVisible(showMinPower);

		if (rasterQuickHeightMapLabel_) rasterQuickHeightMapLabel_->setVisible(showHeightMap);

		if (rasterQuickHeightMapStepsSpin_) rasterQuickHeightMapStepsSpin_->setVisible(showHeightMap);

	}

void MainWindow::updateRasterSummaryStripFromUi() {
		if (!rasterSummaryModeLabel_) return;

		QString modeText = QStringLiteral("Mode: Off");
		if (rasterModeCombo_ && rasterModeCombo_->isEnabled()) {
			const int mode = rasterModeCombo_->currentData().toInt();
			if (mode >= 0) {
				const QString raw = rasterModeCombo_->currentText();
				const QString clean = raw.section('(', 0, 0).trimmed();
				modeText = QStringLiteral("Mode: %1").arg(clean.isEmpty() ? QStringLiteral("Active") : clean);
			}
		}

		QString dpiText = QStringLiteral("DPI: --");
		if (rasterDpiSpin_ && rasterDpiSpin_->isEnabled()) {
			dpiText = QStringLiteral("DPI: %1").arg(rasterDpiSpin_->value());
		}

		QString levelsText = QStringLiteral("Levels: --");
		if (rasterLevelsSpin_ && rasterLevelsSpin_->isEnabled()) {
			levelsText = QStringLiteral("Levels: %1").arg(rasterLevelsSpin_->value());
		}

		QString invertText = QStringLiteral("Invert: Off");
		if (rasterInvertCheck_ && rasterInvertCheck_->isEnabled() && rasterInvertCheck_->isChecked()) {
			invertText = QStringLiteral("Invert: On");
		}

		rasterSummaryModeLabel_->setText(modeText);
		if (rasterSummaryDpiLabel_) rasterSummaryDpiLabel_->setText(dpiText);
		if (rasterSummaryLevelsLabel_) rasterSummaryLevelsLabel_->setText(levelsText);
		if (rasterSummaryInvertLabel_) rasterSummaryInvertLabel_->setText(invertText);
	}
