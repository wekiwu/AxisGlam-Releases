// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "mainwindow.h"

#include "profiles_manager.h"
#include "svg_view.h"
#include "gcode_export.h"
#include "machine_helpers.h"
#include "misc_helpers.h"
#include "icons_helpers.h"
#include "start_screen_helpers.h"
#include "onboarding_tour.h"
#include "license_manager.h"
#include "license_dialog.h"
#include "reorderable_operations_table.h"
#include "welcome_dialog.h"

#include <QtNetwork/QNetworkAccessManager>
#include <QtNetwork/QNetworkRequest>
#include <QtNetwork/QNetworkReply>
#include <QVersionNumber>
#include <QDesktopServices>
#include "apply_futuristic_theme.h"
#include "controller_registry.h"
#include <QWizard>
#include <QWizardPage>
#include <QLabel>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QGridLayout>
#include <QFormLayout>
#include <QPushButton>
#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QLineEdit>
#include <QGroupBox>
#include <QScrollArea>
#include <QSettings>
#include <QFileDialog>
#include <QMessageBox>
#include <QFile>
#include <QDir>
#include <QStandardPaths>
#include <QTimer>
#include <QtGui/QDesktopServices>
#include <QGraphicsDropShadowEffect>

static constexpr const char *kMaterialSetExtrasKey = "laserappMaterialSet";

void MainWindow::showStartupWorkflow(bool forceShow) {

	QSettings s;

	const bool defaultNew = s.value("Startup/defaultNewDocument", false).toBool();

	if (!forceShow && defaultNew) {

		// Honor the preference by starting directly with a blank document.

		if (newDocumentFromTemplate()) {

			if (preview_) {

				preview_->fitToView();

			}

			statusBar()->showMessage("New document created.", 2000);

		}

		return;

	}



	// Check if this is a first-time user (no machine configured yet)

	const QString activeMachine = ProfilesManager::instance().activeMachineName();

	const bool isFirstTime = activeMachine.trimmed().isEmpty();



	QDialog dlg(this);

	dlg.setWindowTitle("AxisGlam");

	dlg.setModal(true);

#if defined(__ANDROID__)
	// On Android, fill the entire screen
	{
		QScreen *screen = QGuiApplication::primaryScreen();
		if (screen) {
			const QSize sz = screen->availableSize();
			dlg.setMinimumSize(sz.width(), sz.height());
			dlg.resize(sz);
		} else {
			dlg.setMinimumSize(320, 480);
		}
	}
#elif defined(Q_OS_IOS)
	// On iOS, fill the entire screen
	{
		QScreen *screen = QGuiApplication::primaryScreen();
		if (screen) {
			const QSize sz = screen->availableSize();
			dlg.setMinimumSize(sz.width(), sz.height());
			dlg.resize(sz);
		} else {
			dlg.setMinimumSize(320, 568);
		}
	}
#else
	dlg.setMinimumSize(760, 580);
#endif

	// Narrow layout mode: portrait phones and small tablets (<600 logical px wide)
	const bool isNarrow = [&]() -> bool {
		const QScreen *ps = QGuiApplication::primaryScreen();
		return ps && ps->availableSize().width() < 600;
	}();

	auto *outerLayout = new QVBoxLayout(&dlg);

	outerLayout->setSpacing(0);

	outerLayout->setContentsMargins(0, 0, 0, 0);



	// Use a stacked widget for main screen and "Create Something" sub-screen

	auto *stack = new QStackedWidget(&dlg);

	outerLayout->addWidget(stack);



	// ═══════════════════════════════════════════════════════════════════════════

	// PAGE 0: Main Start Screen

	// ═══════════════════════════════════════════════════════════════════════════

	auto *mainPage = new QWidget();

	// ── Two-panel layout: left sidebar + right action cards ─────────────────
	auto *outerPageLayout = new QHBoxLayout(mainPage);
	outerPageLayout->setContentsMargins(0, 0, 0, 0);
	outerPageLayout->setSpacing(0);

	// ── Left sidebar: branding, machine info, recent files ──────────────────
	auto *leftSidebar = new QWidget(mainPage);
	leftSidebar->setObjectName(QStringLiteral("startLeftSidebar"));
	leftSidebar->setFixedWidth(240);
	leftSidebar->setStyleSheet(QStringLiteral(
		"QWidget#startLeftSidebar { background: #060c14; border-right: 1px solid #1a2535; }"
		"QLabel { background: transparent; }"));
	auto *leftL = new QVBoxLayout(leftSidebar);
	leftL->setContentsMargins(22, 26, 18, 20);
	leftL->setSpacing(0);

	// Logo
	auto *logoLabel = new QLabel(leftSidebar);
	logoLabel->setTextFormat(Qt::RichText);
	logoLabel->setText(QStringLiteral(
		"<span style='font-size:22px;font-weight:700;color:#e0e6f0;'>Axis</span>"
		"<span style='font-size:22px;font-weight:700;color:#7b6ef6;'>Glam</span>"));
	leftL->addWidget(logoLabel);
	leftL->addSpacing(5);

	auto *tagLabel = new QLabel(QStringLiteral("Laser cutter design & control"), leftSidebar);
	tagLabel->setStyleSheet(QStringLiteral("color: #475569; font-size: 11px;"));
	leftL->addWidget(tagLabel);
	leftL->addSpacing(22);

	// Machine info (compact)
	auto *machineInfo = new QWidget(leftSidebar);
	auto *machineInfoLayout = new QHBoxLayout(machineInfo);
	machineInfoLayout->setContentsMargins(0, 0, 0, 0);
	machineInfoLayout->setSpacing(5);
	QString machineText = activeMachine.isEmpty() ? "No machine selected" : activeMachine;
	auto *machineLabel = new QLabel(machineText, leftSidebar);
	machineLabel->setStyleSheet(activeMachine.isEmpty()
		? QStringLiteral("color: #f87171; font-size: 11px;")
		: QStringLiteral("color: #7b6ef6; font-size: 11px;"));
	machineLabel->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
	machineInfoLayout->addWidget(machineLabel, 1);
	auto *changeMachineBtn = new QPushButton(
		activeMachine.isEmpty() ? "Select" : "Change", leftSidebar);
	changeMachineBtn->setStyleSheet(QStringLiteral(
		"QPushButton { color: #94a3b8; font-size: 10px; padding: 2px 8px;"
		"  background: #1e293b; border: 1px solid #334155; border-radius: 4px; }"
		"QPushButton:hover { color: #e0e6f0; border-color: #475569; }"));
	machineInfoLayout->addWidget(changeMachineBtn);
	auto *openExamplesBtn = new QPushButton(QStringLiteral("Examples"), leftSidebar);
	openExamplesBtn->setStyleSheet(QStringLiteral(
		"QPushButton { color: #475569; font-size: 10px; padding: 2px 8px;"
		"  background: transparent; border: 1px solid #1a2535; border-radius: 4px; }"
		"QPushButton:hover { color: #7b6ef6; border-color: #334155; }"));
	openExamplesBtn->setToolTip(QStringLiteral("Open free-use showcase artwork folder"));
	machineInfoLayout->addWidget(openExamplesBtn);
	leftL->addWidget(machineInfo);
	leftL->addSpacing(20);

	// Recent files
	{
		auto *recentHdr = new QLabel(QStringLiteral("RECENT FILES"), leftSidebar);
		recentHdr->setStyleSheet(QStringLiteral(
			"color: #27364d; font-size: 10px; font-weight: 700; letter-spacing: 1.5px;"));
		leftL->addWidget(recentHdr);
		leftL->addSpacing(8);
		const QStringList recentFilesForSidebar = loadRecentFiles();
		if (recentFilesForSidebar.isEmpty()) {
			auto *noRecent = new QLabel(QStringLiteral("No recent files"), leftSidebar);
			noRecent->setStyleSheet(QStringLiteral(
				"color: #27364d; font-size: 11px; font-style: italic;"));
			leftL->addWidget(noRecent);
		} else {
			const int maxRecent = qMin(recentFilesForSidebar.size(), 7);
			for (int ri = 0; ri < maxRecent; ++ri) {
				const QString &rpath = recentFilesForSidebar.at(ri);
				const QFileInfo rfi(rpath);
				auto *rbtn = new QPushButton(rfi.fileName(), leftSidebar);
				rbtn->setToolTip(rpath);
				rbtn->setCursor(Qt::PointingHandCursor);
				rbtn->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
				rbtn->setStyleSheet(QStringLiteral(
					"QPushButton { text-align: left; background: transparent; border: none;"
					"  color: #475569; font-size: 11px; padding: 4px 0; }"
					"QPushButton:hover { color: #7b6ef6; }"));
				connect(rbtn, &QPushButton::clicked, &dlg, [this, rpath, &dlg]() {
					dlg.accept();
					openFileInNewTab(rpath);
				});
				leftL->addWidget(rbtn);
			}
		}
	}

	leftL->addStretch(1);

	auto *cbDefaultNew = new QCheckBox(QStringLiteral("New document on startup"), leftSidebar);
	cbDefaultNew->setChecked(defaultNew);
	cbDefaultNew->setStyleSheet(QStringLiteral(
		"QCheckBox { color: #334155; font-size: 11px; spacing: 6px; }"
		"QCheckBox::indicator { width: 13px; height: 13px; border-radius: 3px;"
		"  border: 1px solid #1e293b; background: #0d1117; }"
		"QCheckBox::indicator:checked { background: #7b6ef6; border-color: #7b6ef6; }"));
	leftL->addWidget(cbDefaultNew);
	if (!isNarrow) {
		outerPageLayout->addWidget(leftSidebar);
	}

	// Mobile machine status label (only shown in the narrow-mode masthead)
	QLabel *mobileMachLbl = nullptr;

	// ── Right panel: action cards ────────────────────────────────────────────
	auto *rightPanel = new QWidget(mainPage);
	rightPanel->setObjectName(QStringLiteral("startRightPanel"));
	rightPanel->setStyleSheet(QStringLiteral("QWidget#startRightPanel { background: #090e18; }"));
	auto *mainLayout = new QVBoxLayout(rightPanel);
	mainLayout->setSpacing(isNarrow ? 12 : 16);
	// Top margin set to 0 on narrow so the masthead bar can butt against the dialog edge
	mainLayout->setContentsMargins(isNarrow ? 16 : 28, 0, isNarrow ? 16 : 28, isNarrow ? 12 : 20);

	// Compact top bar for narrow (mobile) screens: branding + machine status
	if (isNarrow) {
		auto *mobileBar = new QWidget(rightPanel);
		mobileBar->setObjectName(QStringLiteral("mobileMasthead"));
		mobileBar->setStyleSheet(QStringLiteral(
			"QWidget#mobileMasthead { background: #060c14; border-bottom: 1px solid #1a2535; }"
			"QLabel { background: transparent; }"));
		auto *mobileBarL = new QHBoxLayout(mobileBar);
		mobileBarL->setContentsMargins(16, 10, 16, 10);
		mobileBarL->setSpacing(8);
		auto *mLogo = new QLabel(mobileBar);
		mLogo->setTextFormat(Qt::RichText);
		mLogo->setText(QStringLiteral(
			"<span style='font-size:16px;font-weight:700;color:#e0e6f0;'>Axis</span>"
			"<span style='font-size:16px;font-weight:700;color:#7b6ef6;'>Glam</span>"));
		mobileBarL->addWidget(mLogo);
		mobileBarL->addStretch();
		mobileMachLbl = new QLabel(
			activeMachine.isEmpty() ? QStringLiteral("No machine") : activeMachine,
			mobileBar);
		mobileMachLbl->setStyleSheet(activeMachine.isEmpty()
			? QStringLiteral("color: #f87171; font-size: 10px;")
			: QStringLiteral("color: #7b6ef6; font-size: 10px;"));
		mobileBarL->addWidget(mobileMachLbl);
		mainLayout->addWidget(mobileBar);
	} else {
		// Restore normal top margin on wide screens
		mainLayout->setContentsMargins(28, 24, 28, 20);
	}

	// Welcoming header
	auto *welcomeLabel = new QLabel(isFirstTime ? "Welcome to AxisGlam!" : "What would you like to do?");
	QFont wf = welcomeLabel->font();
	wf.setBold(true);
	wf.setPointSizeF(wf.pointSizeF() * 1.8);
	welcomeLabel->setFont(wf);
	mainLayout->addWidget(welcomeLabel);

	if (isFirstTime) {
		auto *subLabel = new QLabel("Let's get you set up and making something awesome.");
		subLabel->setStyleSheet("color: #888; margin-bottom: 8px;");
		mainLayout->addWidget(subLabel);
	}

	// First-time setup prompt
	QPushButton *setupMachineBtn = nullptr;

	if (isFirstTime) {

		auto *setupFrame = new QFrame();

		setupFrame->setStyleSheet(

			"QFrame { background: qlineargradient(x1:0, y1:0, x2:1, y2:0, stop:0 #2d5a3d, stop:1 #1e3d2a); "

			"border-radius: 12px; padding: 16px; }"

		);

		auto *setupLayout = new QHBoxLayout(setupFrame);

		setupLayout->setSpacing(16);



		auto *setupIcon = new QLabel("Setup");

		setupIcon->setStyleSheet("font-size: 24px; font-weight: bold;");

		setupLayout->addWidget(setupIcon);



		auto *setupText = new QVBoxLayout();

		auto *setupTitle = new QLabel("First, let's set up your laser");

		QFont stf = setupTitle->font();

		stf.setBold(true);

		stf.setPointSizeF(stf.pointSizeF() * 1.1);

		setupTitle->setFont(stf);

		setupTitle->setStyleSheet("color: white;");

		auto *setupDesc = new QLabel("Tell us what machine you have so we can configure the right settings.");

		setupDesc->setStyleSheet("color: #ccc;");

		setupDesc->setWordWrap(true);

		setupText->addWidget(setupTitle);

		setupText->addWidget(setupDesc);

		setupLayout->addLayout(setupText, 1);



		setupMachineBtn = new QPushButton("Set Up Machine");

		setupMachineBtn->setStyleSheet(

			"QPushButton { background: #4CAF50; color: white; font-weight: bold; "

			"padding: 12px 24px; border-radius: 8px; border: none; } "

			"QPushButton:hover { background: #66BB6A; }"

		);

		setupLayout->addWidget(setupMachineBtn);

		mainLayout->addWidget(setupFrame);

	}



	// Main Goal Cards Grid

	auto *cardsGrid = new QGridLayout();

	cardsGrid->setSpacing(16);

	mainLayout->addLayout(cardsGrid, 1);



	// Use helper from start_screen_helpers

	(void)0; // marker - implementation moved to start_screen_helpers



	// Row 1: Primary goals

	auto *cardEngravePhoto = makeGoalCard("photo", "Engrave a Photo",

		"Turn any image into a laser engraving", "#2a3f4d");

	auto *cardCutDesign = makeGoalCard("cut", "Cut a Design",

		"Import an SVG, DXF, or use a template", "#3d2a4d");

	auto *cardCreateNew = makeGoalCard("create", "Create Something",

		"Make a QR code, puzzle, box, or gear", "#4d3d2a");



	// Row 2 cards
	auto *cardOpenProject = makeGoalCard("open", "Open Project",
		"Resume a saved .axisglam project", "#2d2d3d");
	auto *cardBlankCanvas = makeGoalCard("blank", "Blank Canvas",
		"Start from scratch and draw or import", "#2d3d2d");
	auto *cardTestCard = makeGoalCard("test", "Test My Settings",
		"Run a calibration test on your material", "#3d2d2d");

	// Place goal cards: 2-column on narrow (mobile), 3-column on wide screens
	if (isNarrow) {
		cardsGrid->addWidget(cardEngravePhoto, 0, 0);
		cardsGrid->addWidget(cardCutDesign,    0, 1);
		cardsGrid->addWidget(cardCreateNew,    1, 0);
		cardsGrid->addWidget(cardOpenProject,  1, 1);
		cardsGrid->addWidget(cardBlankCanvas,  2, 0);
		cardsGrid->addWidget(cardTestCard,     2, 1);
	} else {
		cardsGrid->addWidget(cardEngravePhoto, 0, 0);
		cardsGrid->addWidget(cardCutDesign,    0, 1);
		cardsGrid->addWidget(cardCreateNew,    0, 2);
		cardsGrid->addWidget(cardOpenProject,  1, 0);
		cardsGrid->addWidget(cardBlankCanvas,  1, 1);
		cardsGrid->addWidget(cardTestCard,     1, 2);
	}

	outerPageLayout->addWidget(rightPanel, 1);

	stack->addWidget(mainPage);



	// ═══════════════════════════════════════════════════════════════════════════

	// PAGE 1: "Create Something" Sub-Screen with Generator Options

	// ═══════════════════════════════════════════════════════════════════════════

	auto *createPage = new QWidget();

	auto *createLayout = new QVBoxLayout(createPage);

	createLayout->setSpacing(16);

	createLayout->setContentsMargins(32, 24, 32, 24);



	// Header with back button

	auto *createHeader = new QHBoxLayout();

	auto *backBtn = new QPushButton("<- Back");

	backBtn->setStyleSheet(

		"QPushButton { background: transparent; color: #888; border: none; padding: 8px 16px; font-size: 14px; } "

		"QPushButton:hover { color: white; }"

	);

	backBtn->setCursor(Qt::PointingHandCursor);

	createHeader->addWidget(backBtn);

	createHeader->addStretch();

	createLayout->addLayout(createHeader);



	auto *createTitle = new QLabel("What would you like to create?");

	QFont ctf = createTitle->font();

	ctf.setBold(true);

	ctf.setPointSizeF(ctf.pointSizeF() * 1.6);

	createTitle->setFont(ctf);

	createTitle->setAlignment(Qt::AlignCenter);

	createLayout->addWidget(createTitle);



	auto *createSubtitle = new QLabel("Choose a generator to get started");

	createSubtitle->setAlignment(Qt::AlignCenter);

	createSubtitle->setStyleSheet("color: #888; margin-bottom: 12px;");

	createLayout->addWidget(createSubtitle);



	// Generator grid: 4-col on wide, 2-col + scrollable on narrow (mobile)
	auto *genGridWidget = new QWidget();
	auto *genGrid = new QGridLayout(genGridWidget);
	genGrid->setSpacing(isNarrow ? 10 : 14);

	auto *genQrCode      = makeGenCard("qr",       "QR Code",         "Scannable codes",         "#2a3a4a");
	auto *genBarcode     = makeGenCard("barcode",   "Barcode",         "Product labels",          "#3a2a4a");
	auto *genPuzzle      = makeGenCard("puzzle",    "Jigsaw Puzzle",   "Custom puzzles",          "#4a3a2a");
	auto *genBox         = makeGenCard("box",       "Box / Enclosure", "Finger-joint boxes",      "#2a4a3a");
	auto *genOrnament    = makeGenCard("ornament",  "Ornament",        "Keychains & tags",        "#3a4a2a");
	auto *genGear        = makeGenCard("gear",      "Gear",            "Mechanical gears",        "#4a2a3a");
	auto *gen3dSlice     = makeGenCard("3d",        "3D Slices",       "Stacked layers",          "#2a3a3a");
	auto *genKerf        = makeGenCard("kerf",      "Kerf Test",       "Calibration grid",        "#3a3a2a");
	auto *genDataMatrix  = makeGenCard("qr",        "Data Matrix",     "Industrial 2D code",      "#2a4a4a");
	auto *genAztec       = makeGenCard("qr",        "Aztec",           "Tickets & transport",     "#2a4a2a");
	auto *genMicroQr     = makeGenCard("qr",        "Micro QR",        "Compact QR-style code",   "#4a2a2a");
	auto *genPetProjects = makeGenCard("ornament",  "Pet Projects",    "Ornament, sign & stencil","#4a3a4a");

	if (isNarrow) {
		// 2-column, 6 rows — scrollable
		genGrid->addWidget(genQrCode,      0, 0); genGrid->addWidget(genBarcode,     0, 1);
		genGrid->addWidget(genPuzzle,      1, 0); genGrid->addWidget(genBox,         1, 1);
		genGrid->addWidget(genOrnament,    2, 0); genGrid->addWidget(genGear,        2, 1);
		genGrid->addWidget(gen3dSlice,     3, 0); genGrid->addWidget(genKerf,        3, 1);
		genGrid->addWidget(genDataMatrix,  4, 0); genGrid->addWidget(genAztec,       4, 1);
		genGrid->addWidget(genMicroQr,     5, 0); genGrid->addWidget(genPetProjects, 5, 1);
		auto *genScroll = new QScrollArea();
		genScroll->setWidgetResizable(true);
		genScroll->setFrameShape(QFrame::NoFrame);
		genScroll->setWidget(genGridWidget);
		createLayout->addWidget(genScroll, 1);
	} else {
		// 4-column, 3 rows
		genGrid->addWidget(genQrCode,      0, 0); genGrid->addWidget(genBarcode,     0, 1);
		genGrid->addWidget(genPuzzle,      0, 2); genGrid->addWidget(genBox,         0, 3);
		genGrid->addWidget(genOrnament,    1, 0); genGrid->addWidget(genGear,        1, 1);
		genGrid->addWidget(gen3dSlice,     1, 2); genGrid->addWidget(genKerf,        1, 3);
		genGrid->addWidget(genDataMatrix,  2, 0); genGrid->addWidget(genAztec,       2, 1);
		genGrid->addWidget(genMicroQr,     2, 2); genGrid->addWidget(genPetProjects, 2, 3);
		createLayout->addWidget(genGridWidget, 1);
		createLayout->addStretch();
	}

	stack->addWidget(createPage);



	// ═══════════════════════════════════════════════════════════════════════════

	// Connections

	// ═══════════════════════════════════════════════════════════════════════════

	QObject::connect(cbDefaultNew, &QCheckBox::toggled, &dlg, [&](bool checked) {

		s.setValue("Startup/defaultNewDocument", checked);

		if (defaultNewDocOnStartupAction_) {

			defaultNewDocOnStartupAction_->blockSignals(true);

			defaultNewDocOnStartupAction_->setChecked(checked);

			defaultNewDocOnStartupAction_->blockSignals(false);

		}

	});



	if (setupMachineBtn) {
		QObject::connect(setupMachineBtn, &QPushButton::clicked, &dlg, [&]() {
			selectMachineType(false);
			const QString newMachine = ProfilesManager::instance().activeMachineName();
			machineLabel->setText(newMachine.isEmpty() ? "No machine selected" : newMachine);
			machineLabel->setStyleSheet(newMachine.isEmpty()
				? "color: #f87171; font-size: 11px;"
				: "color: #7b6ef6; font-size: 11px;");
			changeMachineBtn->setText(newMachine.isEmpty() ? "Select" : "Change");
			if (mobileMachLbl) {
				mobileMachLbl->setText(newMachine.isEmpty() ? "No machine" : newMachine);
				mobileMachLbl->setStyleSheet(newMachine.isEmpty()
					? "color: #f87171; font-size: 10px;"
					: "color: #7b6ef6; font-size: 10px;");
			}
		});
	}

	QObject::connect(changeMachineBtn, &QPushButton::clicked, &dlg, [&]() {
		selectMachineType(false);
		const QString newMachine = ProfilesManager::instance().activeMachineName();
		machineLabel->setText(newMachine.isEmpty() ? "No machine selected" : newMachine);
		machineLabel->setStyleSheet(newMachine.isEmpty()
			? "color: #f87171; font-size: 11px;"
			: "color: #7b6ef6; font-size: 11px;");
		changeMachineBtn->setText(newMachine.isEmpty() ? "Select" : "Change");
		if (mobileMachLbl) {
			mobileMachLbl->setText(newMachine.isEmpty() ? "No machine" : newMachine);
			mobileMachLbl->setStyleSheet(newMachine.isEmpty()
				? "color: #f87171; font-size: 10px;"
				: "color: #7b6ef6; font-size: 10px;");
		}
	});

	QObject::connect(openExamplesBtn, &QPushButton::clicked, &dlg, [&]() {

		if (openExamplesFolderAction_) {

			openExamplesFolderAction_->trigger();

		}

	});



	// Main page card actions

	QObject::connect(cardEngravePhoto, &QPushButton::clicked, &dlg, [&]() {

		const QString path = QFileDialog::getOpenFileName(

			this, "Select Photo to Engrave", QString(),

			"Image Files (*.png *.jpg *.jpeg *.bmp *.gif *.tiff);;All Files (*.*)");

		if (path.isEmpty()) return;

		if (openFileInNewTab(path)) {

			statusBar()->showMessage("Photo imported! Adjust settings in the Properties panel, then Process Job to send.", 5000);

			dlg.accept();

		}

	});



	QObject::connect(cardCutDesign, &QPushButton::clicked, &dlg, [&]() {

		const QString path = QFileDialog::getOpenFileName(

			this, "Import Design for Cutting", QString(),

			"Vector Files (*.svg *.dxf *.lbrn *.lbrn2 *.plt *.hpgl *.pdf *.ai *.eps);;SVG Files (*.svg);;DXF Files (*.dxf);;LightBurn (*.lbrn *.lbrn2);;HPGL/PLT (*.plt *.hpgl);;PDF/AI/EPS (*.pdf *.ai *.eps);;All Files (*.*)");

		if (path.isEmpty()) return;

		if (openFileInNewTab(path)) {

			statusBar()->showMessage("Design imported! Set layer operations to Cut, then Process Job.", 5000);

			dlg.accept();

		}

	});



	// "Create Something" transitions to the generator sub-screen

	QObject::connect(cardCreateNew, &QPushButton::clicked, &dlg, [&, stack]() {

		stack->setCurrentIndex(1);

	});



	// Back button returns to main screen

	QObject::connect(backBtn, &QPushButton::clicked, &dlg, [&, stack]() {

		stack->setCurrentIndex(0);

	});



	QObject::connect(cardOpenProject, &QPushButton::clicked, &dlg, [&]() {

		const QString path = QFileDialog::getOpenFileName(

			this, "Open Project", QString(),

			"AxisGlam Project (*.axisglam *.laserapp);;SVG Files (*.svg);;All Files (*.*)");

		if (path.isEmpty()) return;

		if (openFileInNewTab(path)) {

			dlg.accept();

		}

	});



	QObject::connect(cardBlankCanvas, &QPushButton::clicked, &dlg, [&]() {

		if (newDocumentFromTemplate()) {

			dlg.accept();

		}

	});



	QObject::connect(cardTestCard, &QPushButton::clicked, &dlg, [&]() {

		if (createNewTab() < 0) return;

		laserapp::SvgDocument doc = makeQuickStartTestCardDoc();

		const QString matName = ProfilesManager::instance().activeMaterialName();

		if (!matName.trimmed().isEmpty()) {

			const auto mat = ProfilesManager::instance().materialByName(matName);

			applyMaterialProfileToAllLayers(doc, mat);

		}

		applyDocument(doc, true);

		preview_->fitToView();

		statusBar()->showMessage("Test card created! Adjust powers/speeds per layer, then Process Job.", 5000);

		dlg.accept();

	});



	// Generator card actions (on the Create sub-screen)

	auto triggerGen = [&](QAction *act) {

		if (!act) return;

		if (!maybeSave()) return;

		// Start screen is reachable with no document loaded; generators require structured mode.

		if (!structuredDoc_.has_value() || !preview_ || !preview_->isStructuredMode()) {

			// Create a blank structured document sized to the active workspace, then continue.

			const double w = (lastGcodeSettings_.canvasWidthMm > 0.0) ? lastGcodeSettings_.canvasWidthMm : 400.0;

			const double h = (lastGcodeSettings_.canvasHeightMm > 0.0) ? lastGcodeSettings_.canvasHeightMm : 400.0;

			laserapp::SvgDocument doc;

			doc.width = QString::number(w, 'f', 3);

			doc.height = QString::number(h, 'f', 3);

			doc.viewBox = QString("0 0 %1 %2").arg(QString::number(w, 'f', 3), QString::number(h, 'f', 3));

			applyDocument(doc, true);

			if (preview_) {

				preview_->fitToView();

			}

		}



		QString label = act->text();

		label.remove('&');

		label.replace(QStringLiteral("…"), QString());

		label.replace("...", QString());

		label = label.trimmed();

		if (!ensureStructuredForGenerator(label)) {

			return;

		}

		QPointer<QAction> actPtr(act);

		dlg.accept();

		// Trigger after the start dialog closes so the canvas remains visible.

		QTimer::singleShot(0, this, [actPtr]() {

			if (actPtr) actPtr->trigger();

		});

	};



	QObject::connect(genQrCode, &QPushButton::clicked, &dlg, [&]() { triggerGen(generateQrCodeAction_); });

	QObject::connect(genBarcode, &QPushButton::clicked, &dlg, [&]() { triggerGen(generateBarcodeAction_); });

	QObject::connect(genDataMatrix, &QPushButton::clicked, &dlg, [&]() { triggerGen(generateDataMatrixAction_); });

	QObject::connect(genAztec, &QPushButton::clicked, &dlg, [&]() { triggerGen(generateAztecAction_); });

	QObject::connect(genMicroQr, &QPushButton::clicked, &dlg, [&]() { triggerGen(generateMicroQrAction_); });

	QObject::connect(genPetProjects, &QPushButton::clicked, &dlg, [&]() {
		QSettings startupSettings;
		const bool tryCropFallback = startupSettings.value(QStringLiteral("Startup/petProjectsTryCropFallback"), true).toBool();
		QMessageBox picker(&dlg);
		picker.setWindowTitle(QStringLiteral("Pet Projects"));
		picker.setIcon(QMessageBox::Question);
		picker.setText(QStringLiteral("Choose a pet project template:"));
		picker.setInformativeText(QStringLiteral("Start with Ornament/Keychain, Nameplate Sign, Stencil Text, or Photo Engrave + Outline Cut."));
		auto *cropFallbackCheck = new QCheckBox(QStringLiteral("If AI fails, try Crop to Shape fallback"), &picker);
		cropFallbackCheck->setChecked(tryCropFallback);
		picker.setCheckBox(cropFallbackCheck);
		QAbstractButton *ornamentBtn = picker.addButton(QStringLiteral("Ornament / Keychain"), QMessageBox::AcceptRole);
		QAbstractButton *nameplateBtn = picker.addButton(QStringLiteral("Nameplate Sign"), QMessageBox::AcceptRole);
		QAbstractButton *stencilBtn = picker.addButton(QStringLiteral("Stencil Text"), QMessageBox::AcceptRole);
		QAbstractButton *photoOutlineBtn = picker.addButton(QStringLiteral("Photo Engrave + Outline Cut"), QMessageBox::AcceptRole);
		picker.addButton(QMessageBox::Cancel);
		picker.exec();
		startupSettings.setValue(QStringLiteral("Startup/petProjectsTryCropFallback"), cropFallbackCheck ? cropFallbackCheck->isChecked() : tryCropFallback);

		QAction *chosenAction = nullptr;
		if (picker.clickedButton() == ornamentBtn) {
			chosenAction = generateOrnamentAction_;
		} else if (picker.clickedButton() == nameplateBtn) {
			chosenAction = generateNameplateAction_;
		} else if (picker.clickedButton() == stencilBtn) {
			chosenAction = generateStencilTextAction_;
		} else if (picker.clickedButton() == photoOutlineBtn) {
			const QString path = QFileDialog::getOpenFileName(
				this,
				QStringLiteral("Select Pet Photo"),
				QString(),
				QStringLiteral("Image Files (*.png *.jpg *.jpeg *.bmp *.gif *.tiff *.webp);;All Files (*.*)"));
			if (path.isEmpty()) {
				return;
			}
			if (!openFileInNewTab(path)) {
				return;
			}
			QPointer<QAction> alphaAct(alphaOutlineAction_);
			const bool doCropFallback = cropFallbackCheck ? cropFallbackCheck->isChecked() : tryCropFallback;
			dlg.accept();
			QTimer::singleShot(0, this, [this, alphaAct, doCropFallback]() {
				int imageIndex = -1;
				QString hrefBefore;
				if (structuredDoc_.has_value()) {
					imageIndex = selectedImageShapeIndex();
					if (imageIndex >= 0 && imageIndex < structuredDoc_->shapes.size() &&
						structuredDoc_->shapes[imageIndex].type == laserapp::SvgShapeType::Image) {
						hrefBefore = structuredDoc_->shapes[imageIndex].href;
					}
				}

				aiRemoveBackgroundFromSelectedImage();

				bool aiSucceeded = false;
				if (structuredDoc_.has_value() && imageIndex >= 0 && imageIndex < structuredDoc_->shapes.size() &&
					structuredDoc_->shapes[imageIndex].type == laserapp::SvgShapeType::Image) {
					const QString hrefAfter = structuredDoc_->shapes[imageIndex].href;
					aiSucceeded = !hrefBefore.isEmpty() && (hrefAfter != hrefBefore);
				}

				if (aiSucceeded) {
					if (alphaAct) alphaAct->trigger();
					statusBar()->showMessage(QStringLiteral("Pet photo imported. AI background removal succeeded, then Alpha Outline was created."), 7000);
				} else if (doCropFallback) {
					bool cropFallbackApplied = false;
					if (cropToShapeAction_ && cropToShapeAction_->isEnabled()) {
						cropToShapeAction_->trigger();
						cropFallbackApplied = true;
					}
					if (cropFallbackApplied) {
						statusBar()->showMessage(QStringLiteral("Pet photo imported. AI background removal did not complete; applied Crop to Shape fallback."), 7000);
					} else {
						statusBar()->showMessage(QStringLiteral("Pet photo imported. AI background removal did not complete, and Crop to Shape needs an image + cutter shape selection."), 8000);
					}
				} else {
					statusBar()->showMessage(QStringLiteral("Pet photo imported. AI background removal did not complete; Crop to Shape fallback is disabled in Pet Projects options."), 8000);
				}
			});
			return;
		}

		if (chosenAction) {
			triggerGen(chosenAction);
		}
	});

	QObject::connect(genPuzzle, &QPushButton::clicked, &dlg, [&]() { triggerGen(generatePuzzleAction_); });

	QObject::connect(genBox, &QPushButton::clicked, &dlg, [&]() { triggerGen(generateBoxAction_); });

	QObject::connect(genOrnament, &QPushButton::clicked, &dlg, [&]() { triggerGen(generateOrnamentAction_); });

	QObject::connect(genGear, &QPushButton::clicked, &dlg, [&]() { triggerGen(generateGearAction_); });

	QObject::connect(gen3dSlice, &QPushButton::clicked, &dlg, [&]() { triggerGen(generate3dSlicesAction_); });

	QObject::connect(genKerf, &QPushButton::clicked, &dlg, [&]() { triggerGen(generateKerfTestAction_); });



	dlg.exec();

	// Launch onboarding tour for first-time users (or if never completed)
	QSettings tourSettings;
	const bool tourDone = tourSettings.value(QStringLiteral("Onboarding/tourCompleted"), false).toBool();
	if (isFirstTime && !tourDone) {
		QTimer::singleShot(500, this, [this] {
			auto *tour = new OnboardingTour(this);
			QVector<OnboardingTour::Step> steps;
			{
				OnboardingTour::Step s;
				s.title = QStringLiteral("Your Canvas");
				s.description = QStringLiteral("This is your design workspace. Import images, draw shapes, "
					"or use a generator to create content. Zoom with Ctrl+Scroll.");
				s.anchor = preview_;
				s.arrowEdge = Qt::BottomEdge;
				steps.append(s);
			}
			if (layersTable_) {
				OnboardingTour::Step s;
				s.title = QStringLiteral("Layers Panel");
				s.description = QStringLiteral("Each layer can be set to Cut, Engrave, or Tool. "
					"Adjust speed, power, and passes per layer.");
				s.anchor = static_cast<QWidget *>(layersTable_);
				s.arrowEdge = Qt::LeftEdge;
				steps.append(s);
			}
			if (materialsDock_) {
				OnboardingTour::Step s;
				s.title = QStringLiteral("Materials Library");
				s.description = QStringLiteral("Pick your material to auto-fill laser settings. "
					"Use Auto-Map to assign materials to all layers at once.");
				s.anchor = materialsDock_;
				s.arrowEdge = Qt::LeftEdge;
				steps.append(s);
			}

			{
				OnboardingTour::Step s;
				s.title = QStringLiteral("You're Ready!");
				s.description = QStringLiteral("That's the basics. Check Help \u2192 Quick Start Guide "
					"for more tips. Happy making!");
				s.anchor = nullptr;
				s.arrowEdge = Qt::BottomEdge;
				steps.append(s);
			}
			tour->setSteps(steps);
			// After tour finishes, prompt to set up machine if none configured
			connect(tour, &OnboardingTour::tourFinished, this, [this] {
				const QString machine = ProfilesManager::instance().activeMachineName();
				if (machine.trimmed().isEmpty()) {
					QTimer::singleShot(300, this, [this] {
						const auto result = QMessageBox::question(this,
							QStringLiteral("Set Up Your Machine"),
							QStringLiteral("Would you like to set up your laser machine now?\n\n"
							"This will configure work area size, connection settings, "
							"and controller type for best results."),
							QMessageBox::Yes | QMessageBox::No, QMessageBox::Yes);
						if (result == QMessageBox::Yes) {
							selectMachineType(true);
						}
					});
				}
			});
			tour->start();
		});
	}

	// Show license dialog if trial has expired and no valid license
	{
		auto &lm = LicenseManager::instance();
		if (!lm.isLicensed() && !lm.isTrialActive()) {
			QTimer::singleShot(isFirstTime ? 1500 : 300, this, [this]() {
				auto &lm2 = LicenseManager::instance();
				if (!lm2.isLicensed() && !lm2.isTrialActive()) {
					auto *dlg = new LicenseDialog(this);
					dlg->setMode(LicenseDialog::Mode::Expired);
					dlg->setAttribute(Qt::WA_DeleteOnClose);
					dlg->exec();
				}
			});
		}
	}

	// Auto-update check (non-blocking, silent on failure)
	checkForUpdatesOnStartup();
}

void MainWindow::checkForUpdatesOnStartup() {
	// Skip if user disabled update checks
	QSettings s;
	if (!s.value(QStringLiteral("app/checkForUpdates"), true).toBool()) {
		return;
	}

	// Don't check more than once per day
	const QDateTime lastCheck = s.value(QStringLiteral("app/lastUpdateCheck")).toDateTime();
	if (lastCheck.isValid() && lastCheck.daysTo(QDateTime::currentDateTime()) < 1) {
		return;
	}

	auto *nam = new QNetworkAccessManager(this);
	const QUrl url(QStringLiteral("https://api.axisglam.com/api/v1/updates/latest?platform=windows&arch=x64"));
	QNetworkRequest req(url);
	req.setHeader(QNetworkRequest::UserAgentHeader,
		QStringLiteral("AxisGlam/%1").arg(QCoreApplication::applicationVersion()));
	req.setTransferTimeout(10000);

	QNetworkReply *reply = nam->get(req);
	connect(reply, &QNetworkReply::finished, this, [this, reply, nam]() {
		reply->deleteLater();
		nam->deleteLater();

		QSettings s;
		s.setValue(QStringLiteral("app/lastUpdateCheck"), QDateTime::currentDateTime());

		if (reply->error() != QNetworkReply::NoError) {
			return; // Silent fail — don't bother user
		}

		const QJsonDocument doc = QJsonDocument::fromJson(reply->readAll());
		if (!doc.isObject()) return;

		const QJsonObject obj = doc.object();
		const QString latestVersion = obj.value(QStringLiteral("version")).toString();
		const QString downloadUrl = obj.value(QStringLiteral("download_url")).toString();
		const QString releaseNotes = obj.value(QStringLiteral("release_notes")).toString();

		if (latestVersion.isEmpty() || latestVersion == QCoreApplication::applicationVersion()) {
			return; // Up to date
		}

		// Simple version comparison (major.minor.patch)
		const QVersionNumber current = QVersionNumber::fromString(QCoreApplication::applicationVersion());
		const QVersionNumber latest = QVersionNumber::fromString(latestVersion);
		if (latest <= current) {
			return;
		}

		// Show non-modal update notification
		auto *msg = new QMessageBox(this);
		msg->setWindowTitle(QStringLiteral("Update Available"));
		msg->setIcon(QMessageBox::Information);
		msg->setTextFormat(Qt::RichText);
		msg->setText(QStringLiteral(
			"<b>AxisGlam %1</b> is available (you have %2)."
		).arg(latestVersion, QCoreApplication::applicationVersion()));
		if (!releaseNotes.isEmpty()) {
			msg->setInformativeText(releaseNotes);
		}
		msg->setStandardButtons(QMessageBox::Ok | QMessageBox::Ignore);
		msg->setDefaultButton(QMessageBox::Ok);
		msg->button(QMessageBox::Ok)->setText(QStringLiteral("Download"));
		msg->setAttribute(Qt::WA_DeleteOnClose);

		connect(msg, &QMessageBox::finished, this, [downloadUrl](int result) {
			if (result == QMessageBox::Ok && !downloadUrl.isEmpty()) {
				QDesktopServices::openUrl(QUrl(downloadUrl));
			}
		});

		// Delay slightly so it doesn't compete with other startup dialogs
		QTimer::singleShot(5000, msg, [msg]() { msg->show(); });
	});
}


laserapp::SvgDocument MainWindow::makeQuickStartTestCardDoc() const {

		const double w = std::max(50.0, std::min(140.0, lastGcodeSettings_.canvasWidthMm));

		const double h = std::max(40.0, std::min(90.0, lastGcodeSettings_.canvasHeightMm));

		laserapp::SvgDocument doc;

		doc.width = QString::number(w, 'f', 3);

		doc.height = QString::number(h, 'f', 3);

		doc.viewBox = QString("0 0 %1 %2").arg(QString::number(w, 'f', 3), QString::number(h, 'f', 3));



		const int engraveIdx = 0;

		const int scoreIdx = 1;

		const int cutIdx = 2;

		doc.layers.reserve(3);

		{

			laserapp::SvgLayer l;

			l.name = QStringLiteral("Engrave");

			l.color = nextLayerColor(engraveIdx);

			l.opType = laserapp::LayerOperationType::Engrave;

			l.engraveMode = laserapp::EngraveMode::Fill;

			l.feedRateMmPerMin = lastGcodeSettings_.feedRateMmPerMin;

			l.powerS = lastGcodeSettings_.powerS;

			l.passes = 1;

			doc.layers.push_back(l);

		}

		{

			laserapp::SvgLayer l;

			l.name = QStringLiteral("Score");

			l.color = nextLayerColor(scoreIdx);

			l.opType = laserapp::LayerOperationType::Engrave;

			l.engraveMode = laserapp::EngraveMode::Line;

			l.feedRateMmPerMin = lastGcodeSettings_.feedRateMmPerMin;

			l.powerS = lastGcodeSettings_.powerS;

			l.passes = 1;

			doc.layers.push_back(l);

		}

		{

			laserapp::SvgLayer l;

			l.name = QStringLiteral("Cut");

			l.color = nextLayerColor(cutIdx);

			l.opType = laserapp::LayerOperationType::Cut;

			l.engraveMode = laserapp::EngraveMode::Line;

			l.feedRateMmPerMin = lastGcodeSettings_.feedRateMmPerMin;

			l.powerS = lastGcodeSettings_.powerS;

			l.passes = 1;

			doc.layers.push_back(l);

		}



		const double m = 6.0;

		// Cut: outer frame.

		{

			laserapp::SvgShape s;

			s.type = laserapp::SvgShapeType::Rect;

			s.layerIndex = cutIdx;

			s.rect = QRectF(0.0, 0.0, w, h);

			s.style.stroke = doc.layers[cutIdx].color;

			s.style.strokeWidth = 0.2;

			s.style.fillNone = true;

			s.style.fill = Qt::transparent;

			doc.shapes.push_back(s);

		}

		// Engrave: patch.

		{

			laserapp::SvgShape s;

			s.type = laserapp::SvgShapeType::Rect;

			s.layerIndex = engraveIdx;

			s.rect = QRectF(m, m + 12.0, std::min(40.0, w - 2 * m), std::min(24.0, h - (m + 24.0)));

			s.style.stroke = doc.layers[engraveIdx].color;

			s.style.strokeWidth = 0.2;

			s.style.fillNone = true;

			s.style.fill = Qt::transparent;

			doc.shapes.push_back(s);

		}

		// Score: a few lines.

		for (int i = 0; i < 3; ++i) {

			laserapp::SvgShape s;

			s.type = laserapp::SvgShapeType::Line;

			s.layerIndex = scoreIdx;

			s.p1 = QPointF(m, m + 44.0 + i * 6.0);

			s.p2 = QPointF(std::min(w - m, m + 60.0), m + 44.0 + i * 6.0);

			s.style.stroke = doc.layers[scoreIdx].color;

			s.style.strokeWidth = 0.2;

			s.style.fillNone = true;

			doc.shapes.push_back(s);

		}

		// Labels on score layer.

		{

			laserapp::SvgShape t;

			t.type = laserapp::SvgShapeType::Text;

			t.layerIndex = scoreIdx;

			t.p1 = QPointF(m, m + 8.0);

			t.text = QStringLiteral("AxisGlam Test Card");

			t.fontSize = 7.0;

			t.style.stroke = doc.layers[scoreIdx].color;

			t.style.fillNone = true;

			doc.shapes.push_back(t);

		}

		{

			laserapp::SvgShape t;

			t.type = laserapp::SvgShapeType::Text;

			t.layerIndex = scoreIdx;

			t.p1 = QPointF(m, m + 22.0);

			t.text = QStringLiteral("Engrave patch");

			t.fontSize = 6.0;

			t.style.stroke = doc.layers[scoreIdx].color;

			t.style.fillNone = true;

			doc.shapes.push_back(t);

		}

		{

			laserapp::SvgShape t;

			t.type = laserapp::SvgShapeType::Text;

			t.layerIndex = scoreIdx;

			t.p1 = QPointF(m, m + 42.0);

			t.text = QStringLiteral("Score lines");

			t.fontSize = 6.0;

			t.style.stroke = doc.layers[scoreIdx].color;

			t.style.fillNone = true;

			doc.shapes.push_back(t);

		}

		{

			laserapp::SvgShape t;

			t.type = laserapp::SvgShapeType::Text;

			t.layerIndex = scoreIdx;

			t.p1 = QPointF(std::max(m, w * 0.62), std::max(m + 10.0, h - m));

			t.text = QStringLiteral("Cut frame");

			t.fontSize = 6.0;

			t.style.stroke = doc.layers[scoreIdx].color;

			t.style.fillNone = true;

			doc.shapes.push_back(t);

		}



		return doc;

	}

void MainWindow::showQuickStartWizard() {

		QWizard wiz(this);

		wiz.setWindowTitle(QStringLiteral("Quick Start"));

		wiz.setOption(QWizard::NoBackButtonOnStartPage, true);

		applyDarkThemeToWizard(wiz);



		// Page 1: Machine

		auto *p1 = new QWizardPage();

		p1->setTitle(QStringLiteral("Pick your machine"));

		auto *p1Layout = new QVBoxLayout(p1);

		auto *machineCombo = new QComboBox(p1);

		{

			QVector<ProfilesManager::MachineProfile> profiles = ProfilesManager::instance().machines();

			std::sort(profiles.begin(), profiles.end(), [](const auto &a, const auto &b) {

				return QString::localeAwareCompare(a.name, b.name) < 0;

			});

			for (const auto &mp : profiles) {

				if (mp.name.trimmed().isEmpty()) continue;

				machineCombo->addItem(mp.name, mp.name);

			}

			const QString active = ProfilesManager::instance().activeMachineName();

			const int idx = machineCombo->findData(active);

			if (idx >= 0) machineCombo->setCurrentIndex(idx);

		}

		p1Layout->addWidget(new QLabel(QStringLiteral("Machine profile:"), p1));

		p1Layout->addWidget(machineCombo);

		p1Layout->addWidget(new QLabel(QStringLiteral("This sets workspace size + recommended defaults."), p1));

		wiz.addPage(p1);



		// Page 2: Material

		auto *p2 = new QWizardPage();

		p2->setTitle(QStringLiteral("Pick your material preset"));

		auto *p2Layout = new QVBoxLayout(p2);

		auto *materialCombo = new QComboBox(p2);

		{

			QVector<ProfilesManager::MaterialProfile> mats = ProfilesManager::instance().materials();

			std::sort(mats.begin(), mats.end(), [](const auto &a, const auto &b) {

				return QString::localeAwareCompare(a.name, b.name) < 0;

			});

			for (const auto &m : mats) {

				if (m.name.trimmed().isEmpty()) continue;

				materialCombo->addItem(m.name, m.name);

			}

			const QString active = ProfilesManager::instance().activeMaterialName();

			const int idx = materialCombo->findData(active);

			if (idx >= 0) materialCombo->setCurrentIndex(idx);

		}

		p2Layout->addWidget(new QLabel(QStringLiteral("Material preset:"), p2));

		p2Layout->addWidget(materialCombo);

		p2Layout->addWidget(new QLabel(QStringLiteral("You can refine speeds/power after running the test card."), p2));

		wiz.addPage(p2);



		// Page 3: Test card

		auto *p3 = new QWizardPage();

		p3->setTitle(QStringLiteral("Run the test card"));

		auto *p3Layout = new QVBoxLayout(p3);

		auto *makeCardBtn = new QPushButton(QStringLiteral("Create Test Card"), p3);

		p3Layout->addWidget(new QLabel(QStringLiteral("Create a small 3-layer test (engrave/score/cut). Then export/process it."), p3));

		p3Layout->addWidget(makeCardBtn);

		p3Layout->addStretch(1);

		wiz.addPage(p3);



		// Page 4: Save preset

		auto *p4 = new QWizardPage();

		p4->setTitle(QStringLiteral("Save your tuned preset"));

		auto *form = new QFormLayout(p4);

		auto *presetName = new QLineEdit(p4);

		auto *thicknessSpin = new QDoubleSpinBox(p4);

		thicknessSpin->setRange(0.0, 200.0);

		thicknessSpin->setDecimals(2);

		thicknessSpin->setValue(3.0);

		auto *savePresetBtn = new QPushButton(QStringLiteral("Save Preset"), p4);

		form->addRow(QStringLiteral("Preset name"), presetName);

		form->addRow(QStringLiteral("Thickness (mm)"), thicknessSpin);

		form->addRow(QString(), savePresetBtn);

		wiz.addPage(p4);



		QObject::connect(&wiz, &QWizard::currentIdChanged, &wiz, [&](int id) {

			if (id >= 1) {

				const QString machineName = machineCombo->currentData().toString();

				if (!machineName.trimmed().isEmpty()) {

					applyMachineProfileToCurrentSettings(machineName);

				}

				const QString matName = materialCombo->currentData().toString();

				if (!matName.trimmed().isEmpty()) {

					ProfilesManager::instance().setActiveMaterial(matName);

				}

			}

		});



		QObject::connect(makeCardBtn, &QPushButton::clicked, &wiz, [&]() {

			const QString machineName = machineCombo->currentData().toString();

			if (!machineName.trimmed().isEmpty()) {

				applyMachineProfileToCurrentSettings(machineName);

			}

			const QString matName = materialCombo->currentData().toString();

			if (!matName.trimmed().isEmpty()) {

				ProfilesManager::instance().setActiveMaterial(matName);

			}

			laserapp::SvgDocument doc = makeQuickStartTestCardDoc();

			if (!matName.trimmed().isEmpty()) {

				const auto mat = ProfilesManager::instance().materialByName(matName);

				applyMaterialProfileToAllLayers(doc, mat);

			}

			applyDocument(doc, true);

			preview_->fitToView();

			statusBar()->showMessage(QStringLiteral("Test card created. Export G-code or Process to run it."), 3500);

		});



		QObject::connect(savePresetBtn, &QPushButton::clicked, &wiz, [&]() {

			if (!structuredDoc_.has_value() || structuredDoc_->layers.isEmpty()) {

				QMessageBox::information(&wiz, QStringLiteral("Save Preset"), QStringLiteral("Create or open a job with layers first."));

				return;

			}

			const QString name = presetName->text().trimmed();

			if (name.isEmpty()) {

				QMessageBox::information(&wiz, QStringLiteral("Save Preset"), QStringLiteral("Enter a preset name."));

				return;

			}

			ProfilesManager::MaterialProfile m;

			m.name = name;

			m.thicknessMm = thicknessSpin->value();

			m.speedMmPerMin = 800.0;

			m.powerPercent = 60;

			for (const auto &layer : structuredDoc_->layers) {

				if (layer.opType == laserapp::LayerOperationType::Engrave && layer.engraveMode == laserapp::EngraveMode::Fill) {

					m.speedMmPerMin = layer.feedRateMmPerMin;

					m.powerPercent = std::clamp(int(std::lround(double(layer.powerS) / 10.0)), 0, 100);

					break;

				}

			}

			const QJsonObject set = buildMaterialSetFromDocLayers(*structuredDoc_);

			if (!set.isEmpty()) {

				m.extras.insert(QString::fromUtf8(kMaterialSetExtrasKey), set);

				m.extras.insert(QStringLiteral("source"), QStringLiteral("laserapp_quickstart"));

				m.extras.insert(QStringLiteral("machineName"), ProfilesManager::instance().activeMachineName());

				if (machineType_ == laserapp::MachineType::GrblLaser && machineLaserWatts_ > 0) {

					m.extras.insert(QStringLiteral("laserWatts"), machineLaserWatts_);

				}

				m.extras.insert(QStringLiteral("surfaceMode"), machineSurfaceModeToInt(machineSurfaceMode_));

				const auto mp = ProfilesManager::instance().machineByName(ProfilesManager::instance().activeMachineName());

				const QString lens = mp.extras.value(QStringLiteral("lens")).toString().trimmed();

				if (!lens.isEmpty()) {

					m.extras.insert(QStringLiteral("lens"), lens);

				}

			}



			bool ok = ProfilesManager::instance().addMaterial(m);

			if (!ok) {

				const auto res = QMessageBox::question(

					&wiz,

					QStringLiteral("Save Preset"),

					QStringLiteral("A material with that name already exists. Overwrite it?"),

					QMessageBox::Yes | QMessageBox::No,

					QMessageBox::No);

				if (res != QMessageBox::Yes) {

					return;

				}

				ok = ProfilesManager::instance().updateMaterial(name, m);

			}

			if (!ok) {

				QMessageBox::warning(&wiz, QStringLiteral("Save Preset"), QStringLiteral("Failed to save preset."));

				return;

			}

			ProfilesManager::instance().setActiveMaterial(m.name);

			syncMaterialsUiFromProfiles();

			statusBar()->showMessage(QStringLiteral("Preset saved."), 5000);

		});



		wiz.exec();

	}

void MainWindow::applyDarkThemeToWizard(QWizard &wiz) const {

	// Prefer inheriting the app's global styling; if unset, fall back to a palette-derived dark theme.

	wiz.setWizardStyle(QWizard::ModernStyle);

	wiz.setAttribute(Qt::WA_StyledBackground, true);



	if (!qApp->styleSheet().trimmed().isEmpty()) {

		wiz.setStyleSheet(qApp->styleSheet());

		wiz.setPalette(qApp->palette());

		return;

	}



	QPalette pal = palette();

	// If the current palette is still light, synthesize a simple dark palette.

	if (pal.window().color().lightness() > 140) {

		pal.setColor(QPalette::Window, QColor(30, 32, 36));

		pal.setColor(QPalette::WindowText, QColor(230, 230, 230));

		pal.setColor(QPalette::Base, QColor(22, 24, 28));

		pal.setColor(QPalette::Text, QColor(230, 230, 230));

		pal.setColor(QPalette::Button, QColor(45, 48, 54));

		pal.setColor(QPalette::ButtonText, QColor(230, 230, 230));

		pal.setColor(QPalette::Highlight, QColor(90, 140, 255));

		pal.setColor(QPalette::HighlightedText, QColor(20, 20, 20));

		pal.setColor(QPalette::ToolTipBase, QColor(22, 24, 28));

		pal.setColor(QPalette::ToolTipText, QColor(230, 230, 230));

	}

	wiz.setPalette(pal);



	const QColor window = pal.window().color();

	const QColor windowText = pal.windowText().color();

	const QColor base = pal.base().color();

	const QColor text = pal.text().color();

	const QColor button = pal.button().color();

	const QColor buttonText = pal.buttonText().color();

	const QColor mid = pal.mid().color();

	const QColor highlight = pal.highlight().color();

	const QColor highlightedText = pal.highlightedText().color();



	wiz.setStyleSheet(QString(

		"QWizard, QWizardPage { background-color: %1; color: %2; }"

		"QLabel { color: %2; }"

		"QLineEdit, QComboBox, QDoubleSpinBox { background-color: %3; color: %4; border: 1px solid %5; padding: 4px; }"

		"QPushButton { background-color: %6; color: %7; border: 1px solid %5; padding: 6px 10px; }"

		"QPushButton:default { border: 1px solid %8; }"

		"QPushButton:disabled { color: %9; }"

		"QComboBox QAbstractItemView { background-color: %3; color: %4; selection-background-color: %8; selection-color: %10; }"

	)

		.arg(window.name(QColor::HexArgb))

		.arg(windowText.name(QColor::HexArgb))

		.arg(base.name(QColor::HexArgb))

		.arg(text.name(QColor::HexArgb))

		.arg(mid.name(QColor::HexArgb))

		.arg(button.name(QColor::HexArgb))

		.arg(buttonText.name(QColor::HexArgb))

		.arg(highlight.name(QColor::HexArgb))

		.arg(pal.color(QPalette::Disabled, QPalette::ButtonText).name(QColor::HexArgb))

		.arg(highlightedText.name(QColor::HexArgb)));

}

QJsonObject MainWindow::buildMaterialSetFromDocLayers(const laserapp::SvgDocument &doc) {

	QJsonObject set;

	bool haveCut = false;

	bool haveEngrave = false;

	bool haveScore = false;

	for (const auto &layer : doc.layers) {

		EasySetOpKind kind = EasySetOpKind::Unknown;

		if (layer.opType == laserapp::LayerOperationType::Cut) {

			if (haveCut) continue;

			haveCut = true;

			kind = EasySetOpKind::Cut;

		} else if (layer.opType == laserapp::LayerOperationType::Engrave) {

			if (layer.engraveMode == laserapp::EngraveMode::Fill) {

				if (haveEngrave) continue;

				haveEngrave = true;

				kind = EasySetOpKind::Engrave;

			} else {

				if (haveScore) continue;

				haveScore = true;

				kind = EasySetOpKind::Score;

			}

		}

		const QString key = materialSetKindKey(kind);

		if (key.isEmpty()) continue;

		QJsonObject entry;

		entry.insert(QStringLiteral("speedMmPerMin"), layer.feedRateMmPerMin);

		entry.insert(QStringLiteral("powerPercent"), std::clamp(int(std::lround(double(layer.powerS) / 10.0)), 0, 100));

		set.insert(key, entry);

	}

	return set;

}
