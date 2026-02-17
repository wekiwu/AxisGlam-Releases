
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
	// On Android, fit dialog to screen size
	QScreen *screen = QGuiApplication::primaryScreen();
	if (screen) {
		QSize sz = screen->availableSize();
		dlg.setMinimumSize(qMin(760, sz.width()), qMin(580, sz.height()));
		dlg.resize(sz);
	} else {
		dlg.setMinimumSize(320, 480);
	}
#else
	dlg.setMinimumSize(760, 580);
#endif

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

	auto *mainLayout = new QVBoxLayout(mainPage);

	mainLayout->setSpacing(20);

	mainLayout->setContentsMargins(32, 24, 32, 24);



	// Welcoming Header

	auto *welcomeLabel = new QLabel(isFirstTime ? "Welcome to AxisGlam!" : "What would you like to do?");

	QFont wf = welcomeLabel->font();

	wf.setBold(true);

	wf.setPointSizeF(wf.pointSizeF() * 1.8);

	welcomeLabel->setFont(wf);

	welcomeLabel->setAlignment(Qt::AlignCenter);

	mainLayout->addWidget(welcomeLabel);



	if (isFirstTime) {

		auto *subLabel = new QLabel("Let's get you set up and making something awesome.");

		subLabel->setAlignment(Qt::AlignCenter);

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



	cardsGrid->addWidget(cardEngravePhoto, 0, 0);

	cardsGrid->addWidget(cardCutDesign, 0, 1);

	cardsGrid->addWidget(cardCreateNew, 0, 2);



	// Row 2: Secondary options

	auto *cardOpenProject = makeGoalCard("open", "Open Project",

		"Resume a saved .laserapp project", "#2d2d3d");

	auto *cardBlankCanvas = makeGoalCard("blank", "Blank Canvas",

		"Start from scratch and draw or import", "#2d3d2d");

	auto *cardTestCard = makeGoalCard("test", "Test My Settings",

		"Run a calibration test on your material", "#3d2d2d");



	cardsGrid->addWidget(cardOpenProject, 1, 0);

	cardsGrid->addWidget(cardBlankCanvas, 1, 1);

	cardsGrid->addWidget(cardTestCard, 1, 2);



	// Bottom Row: Machine info + preferences

	auto *bottomRow = new QHBoxLayout();

	bottomRow->setSpacing(16);

	mainLayout->addLayout(bottomRow);



	auto *machineInfo = new QWidget();

	auto *machineInfoLayout = new QHBoxLayout(machineInfo);

	machineInfoLayout->setContentsMargins(0, 0, 0, 0);

	machineInfoLayout->setSpacing(8);

	auto *machineIcon = new QLabel("Machine:");

	machineInfoLayout->addWidget(machineIcon);

	QString machineText = activeMachine.isEmpty() ? "No machine selected" : activeMachine;

	auto *machineLabel = new QLabel(machineText);

	machineLabel->setStyleSheet(activeMachine.isEmpty() ? "color: #f88;" : "color: #888;");

	machineInfoLayout->addWidget(machineLabel);

	auto *changeMachineBtn = new QPushButton(activeMachine.isEmpty() ? "Select" : "Change");

	changeMachineBtn->setStyleSheet("QPushButton { padding: 4px 12px; }");

	machineInfoLayout->addWidget(changeMachineBtn);

	bottomRow->addWidget(machineInfo);



	bottomRow->addStretch();



	auto *cbDefaultNew = new QCheckBox("Start with a new blank document");

	cbDefaultNew->setChecked(defaultNew);

	cbDefaultNew->setStyleSheet("color: #666;");

	bottomRow->addWidget(cbDefaultNew);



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



	// Generator cards grid - larger preview-style buttons

	auto *genGrid = new QGridLayout();

	genGrid->setSpacing(14);

	createLayout->addLayout(genGrid, 1);



	// Use helper from start_screen_helpers

	(void)0; // marker - implementation moved to start_screen_helpers



	// Row 1

	auto *genQrCode = makeGenCard("qr", "QR Code", "Scannable codes", "#2a3a4a");

	auto *genBarcode = makeGenCard("barcode", "Barcode", "Product labels", "#3a2a4a");

	auto *genPuzzle = makeGenCard("puzzle", "Jigsaw Puzzle", "Custom puzzles", "#4a3a2a");

	auto *genBox = makeGenCard("box", "Box / Enclosure", "Finger-joint boxes", "#2a4a3a");



	genGrid->addWidget(genQrCode, 0, 0);

	genGrid->addWidget(genBarcode, 0, 1);

	genGrid->addWidget(genPuzzle, 0, 2);

	genGrid->addWidget(genBox, 0, 3);



	// Row 2

	auto *genOrnament = makeGenCard("ornament", "Ornament", "Keychains & tags", "#3a4a2a");

	auto *genGear = makeGenCard("gear", "Gear", "Mechanical gears", "#4a2a3a");

	auto *gen3dSlice = makeGenCard("3d", "3D Slices", "Stacked layers", "#2a3a3a");

	auto *genKerf = makeGenCard("kerf", "Kerf Test", "Calibration grid", "#3a3a2a");



	genGrid->addWidget(genOrnament, 1, 0);

	genGrid->addWidget(genGear, 1, 1);

	genGrid->addWidget(gen3dSlice, 1, 2);

	genGrid->addWidget(genKerf, 1, 3);



	// Row 3 (2D codes)

	auto *genDataMatrix = makeGenCard("qr", "Data Matrix", "Industrial 2D code", "#2a4a4a");

	auto *genAztec = makeGenCard("qr", "Aztec", "Tickets & transport", "#2a4a2a");

	auto *genMicroQr = makeGenCard("qr", "Micro QR", "Compact QR-style code", "#4a2a2a");



	genGrid->addWidget(genDataMatrix, 2, 0);

	genGrid->addWidget(genAztec, 2, 1);

	genGrid->addWidget(genMicroQr, 2, 2);



	createLayout->addStretch();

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

			machineLabel->setStyleSheet(newMachine.isEmpty() ? "color: #f88;" : "color: #888;");

			changeMachineBtn->setText(newMachine.isEmpty() ? "Select" : "Change");

		});

	}



	QObject::connect(changeMachineBtn, &QPushButton::clicked, &dlg, [&]() {

		selectMachineType(false);

		const QString newMachine = ProfilesManager::instance().activeMachineName();

		machineLabel->setText(newMachine.isEmpty() ? "No machine selected" : newMachine);

		machineLabel->setStyleSheet(newMachine.isEmpty() ? "color: #f88;" : "color: #888;");

		changeMachineBtn->setText(newMachine.isEmpty() ? "Select" : "Change");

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

			"AxisGlam Project (*.laserapp);;SVG Files (*.svg);;All Files (*.*)");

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

	QObject::connect(genPuzzle, &QPushButton::clicked, &dlg, [&]() { triggerGen(generatePuzzleAction_); });

	QObject::connect(genBox, &QPushButton::clicked, &dlg, [&]() { triggerGen(generateBoxAction_); });

	QObject::connect(genOrnament, &QPushButton::clicked, &dlg, [&]() { triggerGen(generateOrnamentAction_); });

	QObject::connect(genGear, &QPushButton::clicked, &dlg, [&]() { triggerGen(generateGearAction_); });

	QObject::connect(gen3dSlice, &QPushButton::clicked, &dlg, [&]() { triggerGen(generate3dSlicesAction_); });

	QObject::connect(genKerf, &QPushButton::clicked, &dlg, [&]() { triggerGen(generateKerfTestAction_); });



	dlg.exec();

}
