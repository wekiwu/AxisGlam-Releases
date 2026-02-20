#include "mainwindow.h"
#include "main_parts/dialogs_chunk1.h"
#include "penbox.h"
#include "icons_helpers.h"

#include <QToolBar>
#include <QTabBar>
#include <QToolButton>
#include <QMenu>
#include <QLabel>
#include <QDoubleSpinBox>
#include <QCheckBox>
#include <QLineEdit>
#include <QComboBox>
#include <QSpinBox>
#include <QGroupBox>
#include <QActionGroup>
#include <QListWidget>
#include <QTextBrowser>
#include <QGraphicsDropShadowEffect>
#include <QStackedWidget>
#include <QPropertyAnimation>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QFrame>
#include <QTimer>
#include <QSettings>

void MainWindow::createToolBar() {

		// Top toolbars are split into logical rows to avoid overflow and improve scanning.

		auto configureToolbar = [](QToolBar *tb) {

			tb->setMovable(false);

			tb->setFloatable(false);

			tb->setAllowedAreas(Qt::TopToolBarArea);

			tb->setOrientation(Qt::Horizontal);

			tb->setIconSize(QSize(20, 20));

			// Icon-only keeps the toolbar compact; tooltips provide text.

			tb->setToolButtonStyle(Qt::ToolButtonIconOnly);

			tb->setStyleSheet(QStringLiteral(

				"QToolBar { spacing: 6px; padding: 4px; }"

				"QToolButton { padding: 4px 6px; border-radius: 6px; }"

				"QToolButton:hover { background: rgba(255,255,255,0.12); }"

				"QToolButton:checked { background: rgba(64,180,255,0.22); border: 1px solid rgba(64,180,255,0.6); }"

				"QToolButton[primary=\"true\"] {"

				" background: qlineargradient(x1:0, y1:0, x2:0, y2:1, stop:0 rgba(64,180,255,0.95), stop:1 rgba(52,120,240,0.95));"

				" border: 1px solid rgba(120,200,255,0.9); color: white; font-weight: 600; }"

				"QToolButton[primary=\"true\"]:hover {"

				" background: qlineargradient(x1:0, y1:0, x2:0, y2:1, stop:0 rgba(80,200,255,1.0), stop:1 rgba(64,140,255,1.0)); }"

			));

		};



		// Project tabs as floating overlay on canvas
		projectTabsOverlay_ = new QWidget(canvasContainer_);
		projectTabsOverlay_->setObjectName(QStringLiteral("ProjectTabsOverlay"));
		projectTabsOverlay_->setAttribute(Qt::WA_StyledBackground, true);
		projectTabsOverlay_->setProperty("compartmentIgnoreDismiss", true);
		projectTabsOverlay_->setStyleSheet(QStringLiteral(
			"#ProjectTabsOverlay {"
			" background: rgba(20, 28, 40, 0.65);"
			" border: 1px solid rgba(80, 160, 255, 0.2);"
			" border-radius: 8px;"
			"}"));
		{
			auto *shadow = new QGraphicsDropShadowEffect(projectTabsOverlay_);
			shadow->setBlurRadius(12);
			shadow->setOffset(0, 2);
			shadow->setColor(QColor(0, 0, 0, 100));
			projectTabsOverlay_->setGraphicsEffect(shadow);
		}

		auto *tabsLayout = new QHBoxLayout(projectTabsOverlay_);
		tabsLayout->setContentsMargins(6, 5, 6, 5);
		tabsLayout->setSpacing(0);

		projectTabsBar_ = new QTabBar(projectTabsOverlay_);
		projectTabsBar_->setDocumentMode(true);
		projectTabsBar_->setTabsClosable(true);
		projectTabsBar_->setMovable(false);
		projectTabsBar_->setElideMode(Qt::ElideMiddle);
		projectTabsBar_->setUsesScrollButtons(true);
		projectTabsBar_->setExpanding(false);
		projectTabsBar_->setStyleSheet(QStringLiteral(
			"QTabBar { background: transparent; border: none; }"
			"QTabBar::tab {"
			" background: rgba(30, 40, 55, 0.75);"
			" color: #a0aec0;"
			" border: 1px solid rgba(80, 160, 255, 0.15);"
			" border-radius: 6px;"
			" padding: 7px 14px;"
			" margin-right: 3px;"
			" min-width: 80px;"
			" font-size: 11px;"
			"}"
			"QTabBar::tab:selected {"
			" background: qlineargradient(x1:0,y1:0,x2:0,y2:1,"
			"   stop:0 rgba(50,120,220,0.95), stop:1 rgba(35,80,170,0.95));"
			" color: #ffffff;"
			" border: 1px solid rgba(80, 160, 255, 0.5);"
			"}"
			"QTabBar::tab:hover:!selected {"
			" background: rgba(40, 60, 90, 0.9);"
			" color: #d0d8e8;"
			"}"
			"QTabBar::tab:last {"
			" min-width: 0px;"
			" padding: 5px 8px;"
			" font-size: 14px;"
			" font-weight: bold;"
			" color: rgba(160, 174, 192, 0.7);"
			" background: rgba(255, 255, 255, 0.06);"
			" border: 1px solid rgba(255, 255, 255, 0.08);"
			"}"
			"QTabBar::tab:last:hover {"
			" color: #d0d8e8;"
			" background: rgba(40, 60, 90, 0.9);"
			" border: 1px solid rgba(80, 160, 255, 0.3);"
			"}"
			"QTabBar::close-button {"
			" image: url(none);"
			" subcontrol-position: right;"
			" padding: 2px;"
			"}"
			"QTabBar::close-button:last {"
			" width: 0px; max-width: 0px; padding: 0px; margin: 0px;"
			"}"
		));

		tabsLayout->addWidget(projectTabsBar_);

		// Helper: resize overlay to exactly fit tab bar contents.
		auto resizeTabsOverlay = [this]() {
			if (!projectTabsOverlay_ || !projectTabsBar_) return;
			const QSize bar = projectTabsBar_->sizeHint();
			// margins: 6+6 horizontal, 5+5 vertical, +2 for border
			projectTabsOverlay_->setFixedSize(bar.width() + 14, bar.height() + 12);
		};

		// Catch LayoutRequest on the tab bar — fires on tab insert/remove/resize
		projectTabsBar_->installEventFilter(this);

		if (compartmentManager_) {
			compartmentManager_->registerCompartment("ProjectTabs", projectTabsOverlay_, 60);
			// Clear any stale saved position so the new default is used
			{
				QSettings s("AxisGlam", "AxisGlam");
				s.remove(QStringLiteral("ui/compartments/ProjectTabs/x"));
				s.remove(QStringLiteral("ui/compartments/ProjectTabs/y"));
			}
			QTimer::singleShot(0, this, [this, resizeTabsOverlay]() {
				if (!canvasContainer_ || !projectTabsOverlay_ || !compartmentManager_) return;
				resizeTabsOverlay();
				const int cx = (canvasContainer_->width() - projectTabsOverlay_->width()) / 2;
				compartmentManager_->setCompartmentDefaultPosition("ProjectTabs", QPointF(qMax(0, cx), 26));
				compartmentManager_->setCompartmentPosition("ProjectTabs", QPointF(qMax(0, cx), 26), true);
			});
		}

		connect(projectTabsBar_, &QTabBar::currentChanged, this, [this, resizeTabsOverlay](int idx) {
			// Deferred resize so the tab bar has settled its layout
			QTimer::singleShot(0, this, resizeTabsOverlay);
			if (switchingTabs_) return;
			if (isPlusTabIndex(idx)) {
				createNewTab();
				return;
			}
			switchToTab(idx);
		});

		connect(projectTabsBar_, &QTabBar::tabCloseRequested, this, [this](int idx) {
			if (isPlusTabIndex(idx)) return;
			closeTab(idx);
		});



		// Row 1: File Operations
		mainToolbar_ = addToolBar("File");
		mainToolbar_->setObjectName("FileToolbar");
		configureToolbar(mainToolbar_);
		if (newAction_) mainToolbar_->addAction(newAction_);
		if (openAction_) mainToolbar_->addAction(openAction_);
		if (saveAction_) mainToolbar_->addAction(saveAction_);
		mainToolbar_->addSeparator();
		// Export G-code is available via File menu and Laser menu — kept off the toolbar per user request.
		if (processJobAction_) {
			auto *processBtn = new QToolButton(this);
			processBtn->setDefaultAction(processJobAction_);
			processBtn->setProperty("primary", true);
			mainToolbar_->addWidget(processBtn);
		}
		// Hide traditional toolbar - now using floating compartment instead
		mainToolbar_->setVisible(false);

		// Row 1b: Profiles & Materials
		machineToolbar_ = addToolBar("Profiles");
		machineToolbar_->setObjectName("ProfilesToolbar");
		configureToolbar(machineToolbar_);

		materialProfileButton_ = new QToolButton(this);
		materialProfileButton_->setToolTip("Materials");
		materialProfileButton_->setPopupMode(QToolButton::InstantPopup);
		materialProfileButton_->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
		machineToolbar_->addWidget(materialProfileButton_);
		if (quickStartAction_) {
			machineToolbar_->addSeparator();
			machineToolbar_->addAction(quickStartAction_);
		}

		if (manageMachinesAction_) {
			machineToolbar_->addAction(manageMachinesAction_);
		}
		// Hide traditional toolbar - now using floating compartment instead
		machineToolbar_->setVisible(false);

		// Materials library now uses compartment overlay - create panel widget directly
		if (!materialsPanelWidget_) {
			createMaterialsDock();  // This creates the panel widget we need
		}
		if (materialsLibraryCompartment_ && materialsPanelWidget_) {
			if (materialsDock_) materialsDock_->setWidget(nullptr);
			materialsLibraryCompartment_->setPanelWidget(materialsPanelWidget_);
			syncMaterialsUiFromProfiles();
		}
		// Note: materialsDock_ is created but NOT added to dock area - only used as a container
		forceHideMaterialsDock();



		auto updateMaterialButton = [this]() {

			const QString name = ProfilesManager::instance().activeMaterialName();

			materialProfileButton_->setText(name.trimmed().isEmpty() ? QStringLiteral("Materials") : name);

			materialProfileButton_->setIcon(makeMaterialIcon(palette().color(QPalette::Highlight), palette().color(QPalette::WindowText)));

		};

		updateMaterialButton();



		QMenu *materialsMenu = new QMenu(materialProfileButton_);
		auto *popOutAct = materialsMenu->addAction("Open Materials Panel");
		connect(popOutAct, &QAction::triggered, this, [this]() {
			showMaterialsLibrary(true);
		});
		materialProfileButton_->setMenu(materialsMenu);



		connect(&ProfilesManager::instance(), &ProfilesManager::profilesChanged, this, [this, updateMaterialButton]() {

			updateMaterialButton();

			updateMachineStatus();

		});



		// Row 2: Edit + View (kept on the same row as File/Profiles)

		editToolbar_ = addToolBar("Edit");

		editToolbar_->setObjectName("EditToolbar");

		configureToolbar(editToolbar_);

		if (undoAction_) editToolbar_->addAction(undoAction_);

		if (redoAction_) editToolbar_->addAction(redoAction_);

		if (deleteSelectionAction_) editToolbar_->addAction(deleteSelectionAction_);



		viewToolbar_ = addToolBar("View");

		viewToolbar_->setObjectName("ViewToolbar");

		configureToolbar(viewToolbar_);		// Snap is controlled via the status chip to keep the top toolbar clean.

		if (toggle3dViewAction_) {

			toggle3dViewAction_->setIcon(make3DViewIcon(palette().color(QPalette::Highlight), palette().color(QPalette::WindowText)));

			viewToolbar_->addAction(toggle3dViewAction_);

		}		// Ensure actions used by the selection toolbar exist before building it.

		if (!toolEditNodesAction_) {

			toolEditNodesAction_ = new QAction(toolIconFor("nodes", palette()), "Edit Nodes", this);

			toolEditNodesAction_->setCheckable(true);

			toolEditNodesAction_->setToolTip("Edit Nodes (A) - Edit path points and curves");

			toolEditNodesAction_->setShortcut(QKeySequence("A"));

		}

		if (!toolCropAction_) {

			toolCropAction_ = new QAction(toolIconFor("crop", palette()), "Crop", this);

			toolCropAction_->setCheckable(true);

			toolCropAction_->setToolTip("Crop - Drag handles to resize canvas");

		}

		if (!toolOffsetAction_) {

			toolOffsetAction_ = new QAction(toolIconFor("offset", palette()), "Offset", this);

			toolOffsetAction_->setToolTip("Offset Path - Create inset or outset of selection");

			toolOffsetAction_->setEnabled(false);

			connect(toolOffsetAction_, &QAction::triggered, this, [this] {

				dialogs_chunk1::offsetSelection(this);

			});

		}

		if (!toolTraceAction_) {

			toolTraceAction_ = new QAction(toolIconFor("trace", palette()), "Trace", this);

			toolTraceAction_->setToolTip("Trace Image - Convert bitmap to vector paths");

			toolTraceAction_->setEnabled(false);

			connect(toolTraceAction_, &QAction::triggered, this, [this] {

				dialogs_chunk1::traceSelectedImage(this);

			});

		}



		// Keep the selection toolbar on its own row when it appears.

		addToolBarBreak();



		// Contextual selection toolbar (LightBurn-like): appears only when there is a selection.

		selectionToolbar_ = addToolBar("Selection");

		selectionToolbar_->setObjectName("SelectionToolbar");

		selectionToolbar_->setMovable(false);

		selectionToolbar_->setFloatable(false);

		selectionToolbar_->setOrientation(Qt::Horizontal);

		selectionToolbar_->setIconSize(QSize(20, 20));

		selectionToolbar_->setIconSize(QSize(32, 32));

		selectionToolbar_->setToolButtonStyle(Qt::ToolButtonIconOnly);

		selectionToolbar_->setStyleSheet(QStringLiteral(

			"QToolBar { spacing: 6px; padding: 4px; }"

			"QToolButton { padding: 4px 6px; border-radius: 6px; }"

			"QToolButton:hover { background: rgba(255,255,255,0.12); }"

			"QToolButton:checked { background: rgba(64,180,255,0.22); border: 1px solid rgba(64,180,255,0.6); }"

		));



		auto addSel = [this](QAction *a) {

			if (a && selectionToolbar_) selectionToolbar_->addAction(a);

		};



		addSel(groupAction_);

		addSel(ungroupAction_);

		// toolEditNodesAction_ moved to shape tools compartment

		if (toolCropAction_) {

			if (toolCropAction_->icon().isNull()) {

				toolCropAction_->setIcon(toolIconFor("crop", selectionToolbar_->palette()));

			}

			selectionToolbar_->addAction(toolCropAction_);

		}

		selectionToolbar_->addSeparator();

		{
			// Individual Boolean buttons so each one can show a live preview on hover.
			auto makeBtn = [&](QAction *action) -> QToolButton * {
				auto *btn = new QToolButton(selectionToolbar_);
				btn->setAutoRaise(true);
				btn->setDefaultAction(action);
				btn->installEventFilter(this);
				selectionToolbar_->addWidget(btn);
				return btn;
			};
			if (boolUnionAction_)    boolUnionButton_    = makeBtn(boolUnionAction_);
			if (boolSubtractAction_) boolSubtractButton_ = makeBtn(boolSubtractAction_);
			if (boolIntersectAction_) boolIntersectButton_ = makeBtn(boolIntersectAction_);
		}

		selectionToolbar_->addSeparator();

		{

			auto *alignMenuBtn = new QToolButton(selectionToolbar_);

			alignMenuBtn->setAutoRaise(true);

			alignMenuBtn->setPopupMode(QToolButton::InstantPopup);

			alignMenuBtn->setToolTip("Align / Distribute");

			if (alignHCenterAction_) {

				alignMenuBtn->setIcon(alignHCenterAction_->icon());

			} else {

				alignMenuBtn->setIcon(neonIcon(QStyle::SP_ArrowUp));

			}

			auto *alignMenu = new QMenu(alignMenuBtn);

			if (alignLeftAction_) alignMenu->addAction(alignLeftAction_);

			if (alignHCenterAction_) alignMenu->addAction(alignHCenterAction_);

			if (alignRightAction_) alignMenu->addAction(alignRightAction_);

			alignMenu->addSeparator();

			if (alignTopAction_) alignMenu->addAction(alignTopAction_);

			if (alignVCenterAction_) alignMenu->addAction(alignVCenterAction_);

			if (alignBottomAction_) alignMenu->addAction(alignBottomAction_);

			alignMenu->addSeparator();

			if (distributeHCentersAction_) alignMenu->addAction(distributeHCentersAction_);

			if (distributeVCentersAction_) alignMenu->addAction(distributeVCentersAction_);

			if (distributeHGapsAction_) alignMenu->addAction(distributeHGapsAction_);

			if (distributeVGapsAction_) alignMenu->addAction(distributeVGapsAction_);

			if (distributeHGapsAllAction_) alignMenu->addAction(distributeHGapsAllAction_);

			if (distributeVGapsAllAction_) alignMenu->addAction(distributeVGapsAllAction_);

			alignMenuBtn->setMenu(alignMenu);

			selectionToolbar_->addWidget(alignMenuBtn);

		}

		selectionToolbar_->addSeparator();

		{

			auto *centerMenuBtn = new QToolButton(selectionToolbar_);

			centerMenuBtn->setAutoRaise(true);

			centerMenuBtn->setPopupMode(QToolButton::InstantPopup);

			centerMenuBtn->setToolTip("Center");

			if (centerBothAction_) {

				centerMenuBtn->setIcon(centerBothAction_->icon());

			} else {

				centerMenuBtn->setIcon(neonIcon(QStyle::SP_ArrowUp));

			}

			auto *centerMenu = new QMenu(centerMenuBtn);

			if (centerXAction_) centerMenu->addAction(centerXAction_);

			if (centerYAction_) centerMenu->addAction(centerYAction_);

			if (centerBothAction_) centerMenu->addAction(centerBothAction_);

			centerMenuBtn->setMenu(centerMenu);

			selectionToolbar_->addWidget(centerMenuBtn);

		}

		selectionToolbar_->addSeparator();

		{

			auto *flipMenuBtn = new QToolButton(selectionToolbar_);

			flipMenuBtn->setAutoRaise(true);

			flipMenuBtn->setPopupMode(QToolButton::InstantPopup);

			flipMenuBtn->setToolTip("Flip");

			if (flipHorizontalAction_) {

				flipMenuBtn->setIcon(flipHorizontalAction_->icon());

			} else {

				flipMenuBtn->setIcon(neonIcon(QStyle::SP_BrowserReload));

			}

			auto *flipMenu = new QMenu(flipMenuBtn);

			if (flipHorizontalAction_) flipMenu->addAction(flipHorizontalAction_);

			if (flipVerticalAction_) flipMenu->addAction(flipVerticalAction_);

			flipMenuBtn->setMenu(flipMenu);

			selectionToolbar_->addWidget(flipMenuBtn);

		}

		selectionToolbar_->addSeparator();

		{

			auto *arrangeMenuBtn = new QToolButton(selectionToolbar_);

			arrangeMenuBtn->setAutoRaise(true);

			arrangeMenuBtn->setPopupMode(QToolButton::InstantPopup);

			arrangeMenuBtn->setToolTip("Arrange");

			if (bringToFrontAction_) {

				arrangeMenuBtn->setIcon(bringToFrontAction_->icon());

			} else {

				arrangeMenuBtn->setIcon(neonIcon(QStyle::SP_ArrowUp));

			}

			auto *arrangeMenu = new QMenu(arrangeMenuBtn);

			if (bringToFrontAction_) arrangeMenu->addAction(bringToFrontAction_);

			if (sendToBackAction_) arrangeMenu->addAction(sendToBackAction_);

			arrangeMenu->addSeparator();

			if (bringForwardAction_) arrangeMenu->addAction(bringForwardAction_);

			if (sendBackwardAction_) arrangeMenu->addAction(sendBackwardAction_);

			arrangeMenuBtn->setMenu(arrangeMenu);

			selectionToolbar_->addWidget(arrangeMenuBtn);

		}

		selectionToolbar_->addSeparator();

		{

			auto *layerMenuBtn = new QToolButton(selectionToolbar_);

			layerMenuBtn->setAutoRaise(true);

			layerMenuBtn->setPopupMode(QToolButton::InstantPopup);

			layerMenuBtn->setToolTip("Layer");

			if (layerUpAction_) {

				layerMenuBtn->setIcon(layerUpAction_->icon());

			} else {

				layerMenuBtn->setIcon(neonIcon(QStyle::SP_ArrowUp));

			}

			auto *layerMenu = new QMenu(layerMenuBtn);

			if (layerUpAction_) layerMenu->addAction(layerUpAction_);

			if (layerDownAction_) layerMenu->addAction(layerDownAction_);

			layerMenu->addSeparator();

			if (layerNewAction_) layerMenu->addAction(layerNewAction_);

			if (layerMaskAction_) layerMenu->addAction(layerMaskAction_);

			layerMenuBtn->setMenu(layerMenu);

			selectionToolbar_->addWidget(layerMenuBtn);

		}

		if (arrayAction_) {

			selectionToolbar_->addAction(arrayAction_);

		}

		selectionToolbar_->addSeparator();



		// Output checkbox

		auto *outputCheck = new QCheckBox("Output", selectionToolbar_);

		outputCheck->setTristate(true);

		outputCheck->setToolTip("Enable/disable selected objects for output");

		selectionToolbar_->addWidget(outputCheck);

		connect(outputCheck, &QCheckBox::stateChanged, this, [this, outputCheck](int state) {

			if (state == Qt::PartiallyChecked) {

				return;

			}

			if (!preview_) return;

			const QVector<int> sel = preview_->selectedShapeIndices();

			if (sel.isEmpty()) return;

			setOutputEnabledForSelection(sel, state == Qt::Checked);

		});



		selectionToolbar_->addSeparator();



		// Size controls

		auto *widthLabel = new QLabel("W:", selectionToolbar_);

		selectionToolbar_->addWidget(widthLabel);

		auto *widthSpin = new QDoubleSpinBox(selectionToolbar_);

		widthSpin->setDecimals(2);

		widthSpin->setRange(0.01, 100000.0);

		widthSpin->setSuffix(" mm");

		widthSpin->setKeyboardTracking(false);

		widthSpin->setMaximumWidth(100);

		widthSpin->setToolTip("Selection width");

		selectionToolbar_->addWidget(widthSpin);



		auto *heightLabel = new QLabel("H:", selectionToolbar_);

		selectionToolbar_->addWidget(heightLabel);

		auto *heightSpin = new QDoubleSpinBox(selectionToolbar_);

		heightSpin->setDecimals(2);

		heightSpin->setRange(0.01, 100000.0);

		heightSpin->setSuffix(" mm");

		heightSpin->setKeyboardTracking(false);

		heightSpin->setMaximumWidth(100);

		heightSpin->setToolTip("Selection height");

		selectionToolbar_->addWidget(heightSpin);



		auto *lockAspect = new QCheckBox("Lock", selectionToolbar_);

		lockAspect->setToolTip("Lock aspect ratio");
		lockAspect->setChecked(true);

		selectionToolbar_->addWidget(lockAspect);



		// Store references for later updates

		selectionOutputCheck_ = outputCheck;

		selectionWidthSpin_ = widthSpin;

		selectionHeightSpin_ = heightSpin;

		selectionLockAspectCheck_ = lockAspect;



		// Connect size spinboxes

		connect(widthSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [this, widthSpin, heightSpin, lockAspect](double w) {

			if (!preview_ || syncingSelectionSizeUi_) return;

			const QVector<int> sel = preview_->selectedShapeIndices();

			if (sel.isEmpty()) return;

			syncingSelectionSizeUi_ = true;

			if (lockAspect->isChecked() && selectionAspectRatio_ > 0.0) {

				const double h = w / selectionAspectRatio_;

				heightSpin->setValue(h);

				resizeSelection(sel, w, h);

			} else {

				resizeSelection(sel, w, heightSpin->value());

			}

			syncingSelectionSizeUi_ = false;

		});

		connect(heightSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [this, widthSpin, heightSpin, lockAspect](double h) {

			if (!preview_ || syncingSelectionSizeUi_) return;

			const QVector<int> sel = preview_->selectedShapeIndices();

			if (sel.isEmpty()) return;

			syncingSelectionSizeUi_ = true;

			if (lockAspect->isChecked() && selectionAspectRatio_ > 0.0) {

				const double w = h * selectionAspectRatio_;

				widthSpin->setValue(w);

				resizeSelection(sel, w, h);

			} else {

				resizeSelection(sel, widthSpin->value(), h);

			}

			syncingSelectionSizeUi_ = false;

		});



		// Add Offset/Trace actions and Image Tools button

		selectionToolbar_->addSeparator();

		if (toolOffsetAction_) {

			if (toolOffsetAction_->icon().isNull()) {

				toolOffsetAction_->setIcon(toolIconFor("offset", selectionToolbar_->palette()));

			}

			selectionToolbar_->addAction(toolOffsetAction_);

		}

		if (toolTraceAction_) {

			if (toolTraceAction_->icon().isNull()) {

				toolTraceAction_->setIcon(toolIconFor("trace", selectionToolbar_->palette()));

			}

			selectionToolbar_->addAction(toolTraceAction_);

		}

		selectionToolbar_->addSeparator();



		// Raster settings button (opens compact raster settings panel)

		auto *rasterSettingsBtn = new QToolButton(selectionToolbar_);

		rasterSettingsBtn->setIcon(makeRasterSettingsIcon(QColor(125, 249, 255), QColor(255, 255, 255)));

		rasterSettingsBtn->setToolTip("Image Raster Settings - Open compact raster mode panel");

		rasterSettingsBtn->setAutoRaise(true);

		rasterSettingsBtn->setCheckable(true);

		connect(rasterSettingsBtn, &QToolButton::toggled, this, [this](bool checked) {

			if (!rasterSettingsDock_) return;

			rasterSettingsDock_->setVisible(checked);

			if (checked) {

				rasterSettingsDock_->raise();

				if (preview_ && preview_->isStructuredMode()) {

					const QVector<int> indices = preview_->selectedShapeIndices();

					if (!indices.isEmpty()) {

						updateImageRasterOverrideUi(indices);

					}

				}

			}

		});

		selectionToolbar_->addWidget(rasterSettingsBtn);

		if (rasterSettingsDock_) {

			QSignalBlocker b(rasterSettingsBtn);

			rasterSettingsBtn->setChecked(rasterSettingsDock_->isVisible());

		}



		// AI Tools button (toggle AI Tools dock panel)

		auto *aiToolsBtn = new QToolButton(selectionToolbar_);

		aiToolsBtn->setIcon(makeAiToolsIcon(QColor(160, 32, 240), QColor(255, 255, 255)));

		aiToolsBtn->setToolTip("AI Tools - Remove background, upscale, enhance images with AI");

		aiToolsBtn->setAutoRaise(true);

		aiToolsBtn->setCheckable(true);

		connect(aiToolsBtn, &QToolButton::clicked, this, [this, aiToolsBtn](bool checked) {

			// Directly set dock visibility instead of going through the toggle action

			// to avoid Qt's dock resizing/un-maximizing the window.

			if (aiToolsDock_) {

				const bool wasMax = isMaximized();

				aiToolsDock_->setVisible(checked);

				if (checked) aiToolsDock_->raise();

				// Restore maximized state if Qt's dock layout un-maximized us

				if (wasMax && !isMaximized()) showMaximized();

			}

			if (toggleAiToolsDockAction_) {

				QSignalBlocker b(toggleAiToolsDockAction_);

				toggleAiToolsDockAction_->setChecked(checked);

			}

		});

		selectionToolbar_->addWidget(aiToolsBtn);



		// Sync button state with dock visibility

		if (aiToolsDock_) {

			connect(aiToolsDock_, &QDockWidget::visibilityChanged, aiToolsBtn, [aiToolsBtn](bool visible) {

				QSignalBlocker b(aiToolsBtn);

				aiToolsBtn->setChecked(visible);

			});

		}



		auto *imageToolsBtn = new QToolButton(selectionToolbar_);

		imageToolsBtn->setText("Image Tools");

		imageToolsBtn->setAutoRaise(true);

		imageToolsBtn->setPopupMode(QToolButton::InstantPopup);

		imageToolsBtn->setToolTip("Image processing and tools");

		auto *imageMenu = new QMenu(imageToolsBtn);

		auto *traceAct = imageMenu->addAction("Trace Image…");

		auto *alphaOutlineAct = imageMenu->addAction("Alpha Outline");

		auto *autoSplitAct = imageMenu->addAction("Auto-split (preview)…");

		auto *hueSplitAct = imageMenu->addAction("Split into hue layers");

		imageMenu->addSeparator();

		auto *imagePropsAct = imageMenu->addAction("Image Properties…");

		connect(traceAct, &QAction::triggered, this, [this] { traceSelectedImage(); });

		connect(alphaOutlineAct, &QAction::triggered, this, [this] { traceSelectedImageAlphaOutline(); });

		connect(autoSplitAct, &QAction::triggered, this, [this] { autoSplitSelectedImagePreview(); });

		connect(hueSplitAct, &QAction::triggered, this, [this] { splitSelectedImageIntoHueLayers(); });

		connect(imagePropsAct, &QAction::triggered, this, [this] { showImagePropertiesDialog(); });

		imageToolsBtn->setMenu(imageMenu);

		selectionToolbar_->addWidget(imageToolsBtn);

		imageToolsButton_ = imageToolsBtn;



		updateSelectionToolbarVisibility();



		// Layer properties toolbar (shown when layer swatch clicked)

		addToolBarBreak();

		layerPropsToolbar_ = addToolBar("Layer Properties");

		layerPropsToolbar_->setObjectName("LayerPropertiesToolbar");

		layerPropsToolbar_->setMovable(false);

		layerPropsToolbar_->setFloatable(false);

		layerPropsToolbar_->setStyleSheet(QStringLiteral(

			"QToolBar { spacing: 6px; padding: 4px; }"

		));



		auto *layerNameLabel = new QLabel("Layer:", layerPropsToolbar_);

		layerPropsToolbar_->addWidget(layerNameLabel);

		auto *layerName = new QLineEdit(layerPropsToolbar_);

		layerName->setPlaceholderText("Layer name");

		layerName->setMaximumWidth(150);

		layerPropsToolbar_->addWidget(layerName);

		layerPropsToolbarName_ = layerName;



		layerPropsToolbar_->addSeparator();



		auto *layerTypeLabel = new QLabel("Type:", layerPropsToolbar_);

		layerPropsToolbar_->addWidget(layerTypeLabel);

		auto *layerType = new QComboBox(layerPropsToolbar_);

		layerType->addItem(opTypeToDisplayName(laserapp::LayerOperationType::Cut));

		layerType->addItem(opTypeToDisplayName(laserapp::LayerOperationType::Engrave));

		layerType->setMaximumWidth(100);

		layerPropsToolbar_->addWidget(layerType);

		layerPropsToolbarType_ = layerType;



		layerPropsToolbar_->addSeparator();



		auto *layerModeLabel = new QLabel("Mode:", layerPropsToolbar_);

		layerPropsToolbar_->addWidget(layerModeLabel);

		auto *layerMode = new QComboBox(layerPropsToolbar_);

		layerMode->addItem(engraveModeToDisplayName(laserapp::EngraveMode::Fill));

		layerMode->addItem(engraveModeToDisplayName(laserapp::EngraveMode::Line));

		layerMode->setMaximumWidth(100);

		layerPropsToolbar_->addWidget(layerMode);

		layerPropsToolbarMode_ = layerMode;



		layerPropsToolbar_->addSeparator();



		auto *layerSpeedLabel = new QLabel("Speed:", layerPropsToolbar_);

		layerPropsToolbar_->addWidget(layerSpeedLabel);

		auto *layerSpeed = new QDoubleSpinBox(layerPropsToolbar_);

		layerSpeed->setDecimals(2);

		layerSpeed->setRange(0.01, 2000.0);

		layerSpeed->setSuffix(" mm/s");

		layerSpeed->setMaximumWidth(100);

		layerSpeed->setKeyboardTracking(false);

		layerPropsToolbar_->addWidget(layerSpeed);

		layerPropsToolbarSpeed_ = layerSpeed;



		layerPropsToolbar_->addSeparator();



		auto *layerPowerLabel = new QLabel("Power:", layerPropsToolbar_);

		layerPropsToolbar_->addWidget(layerPowerLabel);

		auto *layerPower = new QDoubleSpinBox(layerPropsToolbar_);

		layerPower->setDecimals(1);

		layerPower->setRange(0.0, 100.0);

		layerPower->setSuffix(" %");

		layerPower->setMaximumWidth(80);

		layerPower->setKeyboardTracking(false);

		layerPropsToolbar_->addWidget(layerPower);

		layerPropsToolbarPower_ = layerPower;



		layerPropsToolbar_->addSeparator();



		auto *layerPassesLabel = new QLabel("Passes:", layerPropsToolbar_);

		layerPropsToolbar_->addWidget(layerPassesLabel);

		auto *layerPasses = new QSpinBox(layerPropsToolbar_);

		layerPasses->setRange(1, 100);

		layerPasses->setMaximumWidth(70);

		layerPasses->setKeyboardTracking(false);

		layerPropsToolbar_->addWidget(layerPasses);

		layerPropsToolbarPasses_ = layerPasses;

		layerPropsToolbar_->addSeparator();

		// --- Wobble effect toggle ---
		auto *layerWobbleCheck = new QCheckBox("Wobble", layerPropsToolbar_);
		layerWobbleCheck->setToolTip("Apply wobble oscillation to cut paths for wider kerf or textured engraving");
		layerPropsToolbar_->addWidget(layerWobbleCheck);
		layerPropsToolbarWobble_ = layerWobbleCheck;

		auto *layerWobblePattern = new QComboBox(layerPropsToolbar_);
		layerWobblePattern->addItem("Circle", 0);
		layerWobblePattern->addItem("Sine", 1);
		layerWobblePattern->addItem("SawTooth", 2);
		layerWobblePattern->addItem("Square", 3);
		layerWobblePattern->addItem("Gear", 5);
		layerWobblePattern->addItem("Meander", 6);
		layerWobblePattern->addItem("Figure-8", 7);
		layerWobblePattern->addItem("Spiral", 9);
		layerWobblePattern->setMaximumWidth(85);
		layerWobblePattern->setEnabled(false);
		layerPropsToolbar_->addWidget(layerWobblePattern);
		layerPropsToolbarWobblePattern_ = layerWobblePattern;

		layerPropsToolbar_->addSeparator();

		// --- Fill strategy override ---
		auto *layerFillLabel = new QLabel("Fill:", layerPropsToolbar_);
		layerPropsToolbar_->addWidget(layerFillLabel);
		auto *layerFillStrategy = new QComboBox(layerPropsToolbar_);
		layerFillStrategy->addItem("Default", -1);
		layerFillStrategy->addItem("Scanline", 0);
		layerFillStrategy->addItem("Cross-Hatch", 1);
		layerFillStrategy->addItem("Eulerian", 2);
		layerFillStrategy->addItem("Spiral", 3);
		layerFillStrategy->setMaximumWidth(95);
		layerFillStrategy->setToolTip("Fill pattern strategy for engrave-fill layers");
		layerPropsToolbar_->addWidget(layerFillStrategy);
		layerPropsToolbarFillStrategy_ = layerFillStrategy;

		layerPropsToolbar_->addSeparator();

		// --- Penbox selector ---
		auto *layerPenboxLabel = new QLabel("Penbox:", layerPropsToolbar_);
		layerPropsToolbar_->addWidget(layerPenboxLabel);
		auto *layerPenbox = new QComboBox(layerPropsToolbar_);
		layerPenbox->addItem("(None)", QString());
		// Populate from PenboxLibrary
		{
			const auto allPb = laserapp::PenboxLibrary::instance().allPenboxes();
			for (const auto &pb : allPb) {
				layerPenbox->addItem(pb.name, pb.name);
			}
		}
		layerPenbox->setMaximumWidth(120);
		layerPenbox->setToolTip("Per-pass parameter modifier (power ramp, Z step, speed ramp)");
		layerPropsToolbar_->addWidget(layerPenbox);
		layerPropsToolbarPenbox_ = layerPenbox;

		layerPropsToolbar_->addSeparator();



		auto *layerVisibleCheck = new QCheckBox("Visible", layerPropsToolbar_);

		layerPropsToolbar_->addWidget(layerVisibleCheck);

		layerPropsToolbarVisible_ = layerVisibleCheck;



		auto *layerLockedCheck = new QCheckBox("Locked", layerPropsToolbar_);

		layerPropsToolbar_->addWidget(layerLockedCheck);

		layerPropsToolbarLocked_ = layerLockedCheck;



		layerPropsToolbar_->setVisible(false);



		// Connect layer property changes

		connect(layerName, &QLineEdit::editingFinished, this, [this, layerName]() {

			if (syncingLayerBasicUi_ || !structuredDoc_.has_value()) return;

			const int idx = qBound(0, activeLayerIndex_, structuredDoc_->layers.size() - 1);

			if (idx >= 0 && idx < structuredDoc_->layers.size()) {

				structuredDoc_->layers[idx].name = layerName->text();

				keepLayerPropsOnSelectionChange_ = true;
				applyDocument(*structuredDoc_, true);

				syncLayersUiFromDoc();

			}

		});

		connect(layerType, QOverload<int>::of(&QComboBox::activated), this, [this, layerType](int) {

			if (syncingLayerBasicUi_ || !structuredDoc_.has_value()) return;

			const int idx = qBound(0, activeLayerIndex_, structuredDoc_->layers.size() - 1);

			if (idx >= 0 && idx < structuredDoc_->layers.size()) {

				structuredDoc_->layers[idx].opType = opTypeFromIndex(layerType->currentIndex());

				if (structuredDoc_->layers[idx].opType == laserapp::LayerOperationType::Engrave) {

					structuredDoc_->layers[idx].engraveMode = laserapp::EngraveMode::Fill;

				}

				keepLayerPropsOnSelectionChange_ = true;
				applyDocument(*structuredDoc_, true);

				syncLayersUiFromDoc();

				syncLayerToolbarFromDoc();

			}

		});

		connect(layerMode, QOverload<int>::of(&QComboBox::activated), this, [this, layerMode](int) {

			if (syncingLayerBasicUi_ || !structuredDoc_.has_value()) return;

			const int idx = qBound(0, activeLayerIndex_, structuredDoc_->layers.size() - 1);

			if (idx >= 0 && idx < structuredDoc_->layers.size() &&

				structuredDoc_->layers[idx].opType == laserapp::LayerOperationType::Engrave) {

				structuredDoc_->layers[idx].engraveMode = engraveModeFromIndex(layerMode->currentIndex());

				keepLayerPropsOnSelectionChange_ = true;
				applyDocument(*structuredDoc_, true);

				syncLayersUiFromDoc();

			}

		});

		connect(layerSpeed, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [this, layerSpeed](double) {

			if (syncingLayerBasicUi_ || !structuredDoc_.has_value()) return;

			const int idx = qBound(0, activeLayerIndex_, structuredDoc_->layers.size() - 1);

			if (idx >= 0 && idx < structuredDoc_->layers.size()) {

				structuredDoc_->layers[idx].feedRateMmPerMin = std::max(0.01, layerSpeed->value()) * 60.0;

				keepLayerPropsOnSelectionChange_ = true;
				applyDocument(*structuredDoc_, true);

			}

		});

		connect(layerPower, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [this, layerPower](double) {

			if (syncingLayerBasicUi_ || !structuredDoc_.has_value()) return;

			const int idx = qBound(0, activeLayerIndex_, structuredDoc_->layers.size() - 1);

			if (idx >= 0 && idx < structuredDoc_->layers.size()) {

				const int s = int(std::lround(std::clamp(layerPower->value(), 0.0, 100.0) * 10.0));

				structuredDoc_->layers[idx].powerS = std::clamp(s, 0, 1000);

				keepLayerPropsOnSelectionChange_ = true;
				applyDocument(*structuredDoc_, true);

			}

		});

		connect(layerPasses, QOverload<int>::of(&QSpinBox::valueChanged), this, [this, layerPasses](int) {

			if (syncingLayerBasicUi_ || !structuredDoc_.has_value()) return;

			const int idx = qBound(0, activeLayerIndex_, structuredDoc_->layers.size() - 1);

			if (idx >= 0 && idx < structuredDoc_->layers.size()) {

				structuredDoc_->layers[idx].passes = layerPasses->value();

				keepLayerPropsOnSelectionChange_ = true;
				applyDocument(*structuredDoc_, true);

			}

		});

		// --- Wobble connections ---
		connect(layerWobbleCheck, &QCheckBox::toggled, this, [this, layerWobbleCheck, layerWobblePattern](bool on) {
			layerWobblePattern->setEnabled(on);
			if (syncingLayerBasicUi_ || !structuredDoc_.has_value()) return;
			const int idx = qBound(0, activeLayerIndex_, structuredDoc_->layers.size() - 1);
			if (idx >= 0 && idx < structuredDoc_->layers.size()) {
				structuredDoc_->layers[idx].wobbleEnabled = on;
				keepLayerPropsOnSelectionChange_ = true;
				applyDocument(*structuredDoc_, true);
			}
		});
		connect(layerWobblePattern, QOverload<int>::of(&QComboBox::activated), this, [this, layerWobblePattern](int) {
			if (syncingLayerBasicUi_ || !structuredDoc_.has_value()) return;
			const int idx = qBound(0, activeLayerIndex_, structuredDoc_->layers.size() - 1);
			if (idx >= 0 && idx < structuredDoc_->layers.size()) {
				structuredDoc_->layers[idx].wobblePattern = layerWobblePattern->currentData().toInt();
				keepLayerPropsOnSelectionChange_ = true;
				applyDocument(*structuredDoc_, true);
			}
		});

		// --- Fill strategy connection ---
		connect(layerFillStrategy, QOverload<int>::of(&QComboBox::activated), this, [this, layerFillStrategy](int) {
			if (syncingLayerBasicUi_ || !structuredDoc_.has_value()) return;
			const int idx = qBound(0, activeLayerIndex_, structuredDoc_->layers.size() - 1);
			if (idx >= 0 && idx < structuredDoc_->layers.size()) {
				structuredDoc_->layers[idx].fillStrategy = layerFillStrategy->currentData().toInt();
				keepLayerPropsOnSelectionChange_ = true;
				applyDocument(*structuredDoc_, true);
			}
		});

		// --- Penbox connection ---
		connect(layerPenbox, QOverload<int>::of(&QComboBox::activated), this, [this, layerPenbox](int) {
			if (syncingLayerBasicUi_ || !structuredDoc_.has_value()) return;
			const int idx = qBound(0, activeLayerIndex_, structuredDoc_->layers.size() - 1);
			if (idx >= 0 && idx < structuredDoc_->layers.size()) {
				structuredDoc_->layers[idx].penboxName = layerPenbox->currentData().toString();
				keepLayerPropsOnSelectionChange_ = true;
				applyDocument(*structuredDoc_, true);
			}
		});

		connect(layerVisibleCheck, &QCheckBox::toggled, this, [this, layerVisibleCheck](bool on) {

			if (syncingLayerBasicUi_ || !structuredDoc_.has_value()) return;

			const int idx = qBound(0, activeLayerIndex_, structuredDoc_->layers.size() - 1);

			if (idx >= 0 && idx < structuredDoc_->layers.size()) {

				structuredDoc_->layers[idx].visible = on;

				keepLayerPropsOnSelectionChange_ = true;
				applyDocument(*structuredDoc_, true);

				syncLayersUiFromDoc();

			}

		});

		connect(layerLockedCheck, &QCheckBox::toggled, this, [this, layerLockedCheck](bool on) {

			if (syncingLayerBasicUi_ || !structuredDoc_.has_value()) return;

			const int idx = qBound(0, activeLayerIndex_, structuredDoc_->layers.size() - 1);

			if (idx >= 0 && idx < structuredDoc_->layers.size()) {

				structuredDoc_->layers[idx].locked = on;

				keepLayerPropsOnSelectionChange_ = true;
				applyDocument(*structuredDoc_, true);

				syncLayersUiFromDoc();

			}

		});



		// Image properties toolbar (shown when image selected)

		addToolBarBreak();

		imagePropsToolbar_ = addToolBar("Image Properties");

		imagePropsToolbar_->setObjectName("ImagePropertiesToolbar");

		imagePropsToolbar_->setMovable(false);

		imagePropsToolbar_->setFloatable(false);

		imagePropsToolbar_->setStyleSheet(QStringLiteral(

			"QToolBar { spacing: 8px; padding: 6px; background: rgba(30,40,50,0.8); border-bottom: 1px solid rgba(255,255,255,0.1); }"

			"QComboBox, QSpinBox { background: rgba(255,255,255,0.05); border: 1px solid rgba(255,255,255,0.15); border-radius: 4px; padding: 2px 4px; }"

			"QComboBox:focus, QSpinBox:focus { border: 1px solid rgba(64,180,255,0.6); }"

		));



		auto *rasterModeLabel = new QLabel("Raster:", imagePropsToolbar_);

		rasterModeLabel->setStyleSheet("color: rgba(255,255,255,170); font-weight: 600; font-size: 11px;");

		imagePropsToolbar_->addWidget(rasterModeLabel);

		auto *rasterMode = new QComboBox(imagePropsToolbar_);

		rasterMode->addItem("None", -1);

		rasterMode->addItem("Grayscale (var)", int(laserapp::RasterMode::GrayscalePower));

		rasterMode->addItem("Grayscale (fix)", int(laserapp::RasterMode::GrayscaleFixedPower));

		rasterMode->addItem("Jarvis", int(laserapp::RasterMode::JarvisDither));

		rasterMode->addItem("F-S", int(laserapp::RasterMode::FloydSteinbergDither));

		rasterMode->addItem("Atkinson", int(laserapp::RasterMode::AtkinsonDither));

		rasterMode->addItem("Bayer 4x4", int(laserapp::RasterMode::Bayer4x4Halftone));

		rasterMode->addItem("Bayer 8x8", int(laserapp::RasterMode::Bayer8x8Halftone));

		rasterMode->setMaximumWidth(110);

		imagePropsToolbar_->addWidget(rasterMode);

		imagePropsToolbarMode_ = rasterMode;



		imagePropsToolbar_->addSeparator();



		// Brightness with drag-adjustable label

		auto *brightness = new QSpinBox(imagePropsToolbar_);

		brightness->setRange(-100, 100);

		brightness->setMaximumWidth(60);

		auto *brightnessLabel = new DragAdjustLabel("Brightness", brightness, imagePropsToolbar_);

		brightnessLabel->setMaximumWidth(70);

		imagePropsToolbar_->addWidget(brightnessLabel);

		imagePropsToolbar_->addWidget(brightness);

		imagePropsToolbarBrightness_ = brightness;



		// Contrast with drag-adjustable label

		auto *contrast = new QSpinBox(imagePropsToolbar_);

		contrast->setRange(-100, 100);

		contrast->setMaximumWidth(60);

		auto *contrastLabel = new DragAdjustLabel("Contrast", contrast, imagePropsToolbar_);

		contrastLabel->setMaximumWidth(70);

		imagePropsToolbar_->addWidget(contrastLabel);

		imagePropsToolbar_->addWidget(contrast);

		imagePropsToolbarContrast_ = contrast;



		// Sharpen with drag-adjustable label

		auto *sharpen = new QSpinBox(imagePropsToolbar_);

		sharpen->setRange(0, 100);

		sharpen->setMaximumWidth(60);

		auto *sharpenLabel = new DragAdjustLabel("Sharpen", sharpen, imagePropsToolbar_);

		sharpenLabel->setMaximumWidth(70);

		imagePropsToolbar_->addWidget(sharpenLabel);

		imagePropsToolbar_->addWidget(sharpen);

		imagePropsToolbarSharpen_ = sharpen;



		imagePropsToolbar_->addSeparator();



		// DPI with drag-adjustable label

		auto *dpi = new QSpinBox(imagePropsToolbar_);

		dpi->setRange(50, 20000);

		dpi->setValue(254);

		dpi->setMaximumWidth(60);

		auto *dpiLabel = new DragAdjustLabel("DPI", dpi, imagePropsToolbar_);

		dpiLabel->setMaximumWidth(50);

		imagePropsToolbar_->addWidget(dpiLabel);

		imagePropsToolbar_->addWidget(dpi);

		imagePropsToolbarDpi_ = dpi;



		// Levels with drag-adjustable label

		auto *levels = new QSpinBox(imagePropsToolbar_);

		levels->setRange(2, 256);

		levels->setValue(256);

		levels->setMaximumWidth(60);

		auto *levelsLabel = new DragAdjustLabel("Levels", levels, imagePropsToolbar_);

		levelsLabel->setMaximumWidth(50);

		imagePropsToolbar_->addWidget(levelsLabel);

		imagePropsToolbar_->addWidget(levels);

		imagePropsToolbarLevels_ = levels;



		imagePropsToolbar_->addSeparator();



		auto *invertCheck = new QCheckBox("Invert", imagePropsToolbar_);

		imagePropsToolbar_->addWidget(invertCheck);

		imagePropsToolbarInvert_ = invertCheck;



		auto *bidirCheck = new QCheckBox("Bidirectional", imagePropsToolbar_);

		imagePropsToolbar_->addWidget(bidirCheck);

		imagePropsToolbarBidir_ = bidirCheck;



		imagePropsToolbar_->setVisible(false);
		// Hide permanently - raster compartment handles this now
		imagePropsToolbar_->setMaximumHeight(0);

		if (mainToolbar_) {
			mainToolbar_->setVisible(false);
			mainToolbar_->setMaximumHeight(0);
		}
		if (machineToolbar_) {
			machineToolbar_->setVisible(false);
			machineToolbar_->setMaximumHeight(0);
		}
		if (editToolbar_) {
			editToolbar_->setVisible(false);
			editToolbar_->setMaximumHeight(0);
		}
		if (viewToolbar_) {
			viewToolbar_->setVisible(false);
			viewToolbar_->setMaximumHeight(0);
		}
		if (selectionToolbar_) {
			selectionToolbar_->setVisible(false);
			selectionToolbar_->setMaximumHeight(0);
		}
		if (layerPropsToolbar_) {
			layerPropsToolbar_->setVisible(false);
			layerPropsToolbar_->setMaximumHeight(0);
		}

		// Connect image property changes

		connect(rasterMode, QOverload<int>::of(&QComboBox::activated), this, [this, rasterMode](int) {

			if (syncingRasterUi_) return;

			const int mode = rasterMode->currentData().toInt();

			if (mode < 0) {

				setRasterOverridesEnabledForSelectedImage(false);

				return;

			}

			setRasterOverridesEnabledForSelectedImage(true);

			setRasterOverrideFieldForSelectedImage("Raster Mode", [mode](laserapp::SvgShape &s) {

				s.rasterModeOverride = mode;

			});

		});

		connect(brightness, QOverload<int>::of(&QSpinBox::valueChanged), this, [this, brightness](int) {

			if (syncingRasterUi_) return;

			setRasterOverrideFieldForSelectedImage("Brightness", [brightness](laserapp::SvgShape &s) {

				s.rasterBrightnessOverride = brightness->value();

			});

		});

		connect(contrast, QOverload<int>::of(&QSpinBox::valueChanged), this, [this, contrast](int) {

			if (syncingRasterUi_) return;

			setRasterOverrideFieldForSelectedImage("Contrast", [contrast](laserapp::SvgShape &s) {

				s.rasterContrastOverride = contrast->value();

			});

		});

		connect(sharpen, QOverload<int>::of(&QSpinBox::valueChanged), this, [this, sharpen](int) {

			if (syncingRasterUi_) return;

			setRasterOverrideFieldForSelectedImage("Sharpen", [sharpen](laserapp::SvgShape &s) {

				s.rasterSharpenOverride = sharpen->value();

			});

		});

		connect(dpi, QOverload<int>::of(&QSpinBox::valueChanged), this, [this, dpi](int) {

			if (syncingRasterUi_) return;

			setRasterOverrideFieldForSelectedImage("DPI", [dpi](laserapp::SvgShape &s) {

				s.rasterDpiOverride = dpi->value();

			});

		});

		connect(levels, QOverload<int>::of(&QSpinBox::valueChanged), this, [this, levels](int) {

			if (syncingRasterUi_) return;

			setRasterOverrideFieldForSelectedImage("Power Levels", [levels](laserapp::SvgShape &s) {

				s.rasterPowerLevelsOverride = levels->value();

			});

		});

		connect(invertCheck, &QCheckBox::toggled, this, [this, invertCheck](bool on) {

			if (syncingRasterUi_) return;

			setRasterOverrideFieldForSelectedImage("Invert", [on](laserapp::SvgShape &s) {

				s.rasterInvertOverride = on;

			});

		});

		connect(bidirCheck, &QCheckBox::toggled, this, [this, bidirCheck](bool on) {

			if (syncingRasterUi_) return;

			setRasterOverrideFieldForSelectedImage("Bidirectional", [on](laserapp::SvgShape &s) {

				s.rasterBidirectionalOverride = on;

			});

		});

	}

void MainWindow::createLeftToolBar() {

		auto *tools = new QToolBar("Tools", this);

		leftToolsBar_ = tools;

		tools->setMovable(false);

		tools->setOrientation(Qt::Vertical);

		tools->setToolButtonStyle(Qt::ToolButtonIconOnly);

		tools->setIconSize(QSize(20, 20));

		tools->setContentsMargins(2, 2, 2, 2);

		tools->setStyleSheet(

			"QToolBar { spacing: 6px; padding: 4px; }"

			"QToolButton { padding: 4px; border-radius: 6px; }"

			"QToolButton:hover { background: rgba(255,255,255,0.12); }"

			"QToolButton:checked { background: rgba(64,180,255,0.22); border: 1px solid rgba(64,180,255,0.6); }");

		addToolBar(Qt::LeftToolBarArea, tools);



		auto addSmallSeparator = [tools]() {

			QAction *sep = tools->addSeparator();

			if (auto *w = tools->widgetForAction(sep)) {

				w->setFixedHeight(6);

			}

			return sep;

		};

		if (toggleToolsBarAction_) {

			QSignalBlocker b(toggleToolsBarAction_);

			toggleToolsBarAction_->setChecked(tools->isVisible());

			connect(toggleToolsBarAction_, &QAction::toggled, this, [this](bool visible) {

				// Toggle compartment visibility instead of old toolbar
				if (leftToolCompartmentContainer_) leftToolCompartmentContainer_->setVisible(visible);

			});

			connect(tools, &QToolBar::visibilityChanged, this, [this](bool visible) {

				if (!toggleToolsBarAction_) return;

				QSignalBlocker b2(toggleToolsBarAction_);

				toggleToolsBarAction_->setChecked(visible);

			});

		}



		auto *group = new QActionGroup(this);

		group->setExclusive(true);



		// Selection & Editing tools

		toolSelectAction_ = tools->addAction(toolIconFor("select", tools->palette()), "Select");

		toolSelectAction_->setCheckable(true);

		toolSelectAction_->setChecked(true);

		group->addAction(toolSelectAction_);

		toolSelectAction_->setToolTip("Select (V) - Click to select, drag to move");

		toolSelectAction_->setShortcut(QKeySequence("V"));



		if (!toolEditNodesAction_) {

			toolEditNodesAction_ = new QAction(toolIconFor("nodes", tools->palette()), "Edit Nodes", this);

			toolEditNodesAction_->setCheckable(true);

			toolEditNodesAction_->setToolTip("Edit Nodes (A) - Edit path points and curves");

			toolEditNodesAction_->setShortcut(QKeySequence("A"));

		}

		group->addAction(toolEditNodesAction_);



		addSmallSeparator();



		// Shape tools

		toolRectAction_ = tools->addAction(toolIconFor("rect", tools->palette()), "Rectangle");

		toolRectAction_->setCheckable(true);

		group->addAction(toolRectAction_);

		toolRectAction_->setToolTip("Rectangle (R) - Click and drag to draw");

		toolRectAction_->setShortcut(QKeySequence("R"));



		toolCircleAction_ = tools->addAction(toolIconFor("circle", tools->palette()), "Ellipse");

		toolCircleAction_->setCheckable(true);

		group->addAction(toolCircleAction_);

		toolCircleAction_->setToolTip("Ellipse (E) - Click and drag to draw");

		toolCircleAction_->setShortcut(QKeySequence("E"));



		if (addPolygonAction_) {

			tools->addAction(addPolygonAction_);

			addPolygonAction_->setToolTip("Polygon (G) - Insert a regular polygon");

			addPolygonAction_->setShortcut(QKeySequence("G"));

		}



		toolLineAction_ = tools->addAction(toolIconFor("line", tools->palette()), "Line");

		toolLineAction_->setCheckable(true);

		group->addAction(toolLineAction_);

		toolLineAction_->setToolTip("Line (L) - Click start and end points");

		toolLineAction_->setShortcut(QKeySequence("L"));



		addSmallSeparator();



		// Drawing tools

		toolPencilAction_ = tools->addAction(toolIconFor("pencil", tools->palette()), "Pencil");

		toolPencilAction_->setCheckable(true);

		group->addAction(toolPencilAction_);

		toolPencilAction_->setToolTip("Pencil (P) - Freehand drawing");

		toolPencilAction_->setShortcut(QKeySequence("P"));



		toolBezierPenAction_ = tools->addAction(toolIconFor("pen", tools->palette()), "Pen");

		toolBezierPenAction_->setCheckable(true);

		group->addAction(toolBezierPenAction_);

		toolBezierPenAction_->setToolTip("Pen (B) - Click to add points, drag for curves");

		toolBezierPenAction_->setShortcut(QKeySequence("B"));



		toolTextAction_ = tools->addAction(toolIconFor("text", tools->palette()), "Text");

		toolTextAction_->setCheckable(true);

		group->addAction(toolTextAction_);

		toolTextAction_->setToolTip("Text (T) - Click to place text");

		toolTextAction_->setShortcut(QKeySequence("T"));



		addSmallSeparator();



		// Utility tools

		toolMeasureAction_ = tools->addAction(toolIconFor("measure", tools->palette()), "Measure");

		toolMeasureAction_->setCheckable(true);

		group->addAction(toolMeasureAction_);

		toolMeasureAction_->setToolTip("Measure (M) - Click and drag to measure distance");

		toolMeasureAction_->setShortcut(QKeySequence("M"));



		// Non-exclusive actions (operations, not tools)

		addSmallSeparator();



		if (importImageIntoLayerAction_) {

			importImageIntoLayerAction_->setIcon(toolIconFor("import", tools->palette()));

			tools->addAction(importImageIntoLayerAction_);

		}



		if (!toolOffsetAction_) {

			toolOffsetAction_ = new QAction(toolIconFor("offset", tools->palette()), "Offset", this);

			toolOffsetAction_->setToolTip("Offset Path - Create inset or outset of selection");

			toolOffsetAction_->setEnabled(false);

			connect(toolOffsetAction_, &QAction::triggered, this, [this] {

				dialogs_chunk1::offsetSelection(this);

			});

		}



		if (!toolTraceAction_) {

			toolTraceAction_ = new QAction(toolIconFor("trace", tools->palette()), "Trace", this);

			toolTraceAction_->setToolTip("Trace Image - Convert bitmap to vector paths");

			toolTraceAction_->setEnabled(false);

			connect(toolTraceAction_, &QAction::triggered, this, [this] {

				dialogs_chunk1::traceSelectedImage(this);

			});

		}



		if (!toolCropAction_) {

			toolCropAction_ = new QAction(toolIconFor("crop", tools->palette()), "Crop", this);

			toolCropAction_->setCheckable(true);

			toolCropAction_->setToolTip("Crop - Drag handles to resize canvas");

		}

		group->addAction(toolCropAction_);



		connect(toolSelectAction_, &QAction::triggered, this, [this] {

			preview_->setTool(SvgView::Tool::Select);

			if (measureStatusLabel_) measureStatusLabel_->setVisible(false);

			if (editNodesStatusLabel_) editNodesStatusLabel_->setVisible(false);

			if (filletRadiusLabel_) filletRadiusLabel_->setVisible(false);
			if (filletRadiusSpin_) filletRadiusSpin_->setVisible(false);

		});

		connect(toolEditNodesAction_, &QAction::triggered, this, [this] {

			preview_->setTool(SvgView::Tool::EditNodes);

			if (measureStatusLabel_) measureStatusLabel_->setVisible(false);

			if (editNodesStatusLabel_) editNodesStatusLabel_->setVisible(true);

			if (filletRadiusLabel_) filletRadiusLabel_->setVisible(true);
			if (filletRadiusSpin_) filletRadiusSpin_->setVisible(true);

		});

		connect(toolCropAction_, &QAction::triggered, this, [this] {

			if (preview_->tool() == SvgView::Tool::Crop) {
				// Toggle off: switch back to Select
				preview_->setTool(SvgView::Tool::Select);
				statusBar()->showMessage("Select tool", 1500);
			} else {
				preview_->setTool(SvgView::Tool::Crop);
				statusBar()->showMessage("Crop tool: drag handles to resize, drag inside to pan, wheel to zoom", 3000);
			}

			if (measureStatusLabel_) measureStatusLabel_->setVisible(false);

			if (editNodesStatusLabel_) editNodesStatusLabel_->setVisible(false);

			if (filletRadiusLabel_) filletRadiusLabel_->setVisible(false);
			if (filletRadiusSpin_) filletRadiusSpin_->setVisible(false);

		});

		connect(toolMeasureAction_, &QAction::triggered, this, [this] {

			preview_->setTool(SvgView::Tool::Measure);

			if (measureStatusLabel_) {

				measureStatusLabel_->setVisible(true);

				measureStatusLabel_->setText("Measure: 0.000 mm");

			}

			if (editNodesStatusLabel_) editNodesStatusLabel_->setVisible(false);

			if (filletRadiusLabel_) filletRadiusLabel_->setVisible(false);
			if (filletRadiusSpin_) filletRadiusSpin_->setVisible(false);

		});

		connect(toolRectAction_, &QAction::triggered, this, [this] {

			preview_->setTool(SvgView::Tool::Rect);

			if (measureStatusLabel_) measureStatusLabel_->setVisible(false);

			if (editNodesStatusLabel_) editNodesStatusLabel_->setVisible(false);

			if (filletRadiusLabel_) filletRadiusLabel_->setVisible(false);
			if (filletRadiusSpin_) filletRadiusSpin_->setVisible(false);

		});

		connect(toolCircleAction_, &QAction::triggered, this, [this] {

			preview_->setTool(SvgView::Tool::Circle);

			if (measureStatusLabel_) measureStatusLabel_->setVisible(false);

			if (editNodesStatusLabel_) editNodesStatusLabel_->setVisible(false);

			if (filletRadiusLabel_) filletRadiusLabel_->setVisible(false);
			if (filletRadiusSpin_) filletRadiusSpin_->setVisible(false);

		});

		connect(toolLineAction_, &QAction::triggered, this, [this] {

			preview_->setTool(SvgView::Tool::Line);

			if (measureStatusLabel_) measureStatusLabel_->setVisible(false);

			if (editNodesStatusLabel_) editNodesStatusLabel_->setVisible(false);

			if (filletRadiusLabel_) filletRadiusLabel_->setVisible(false);
			if (filletRadiusSpin_) filletRadiusSpin_->setVisible(false);

		});

		connect(toolPencilAction_, &QAction::triggered, this, [this] {

			preview_->setTool(SvgView::Tool::Pencil);

			if (measureStatusLabel_) measureStatusLabel_->setVisible(false);

			if (editNodesStatusLabel_) editNodesStatusLabel_->setVisible(false);

			if (filletRadiusLabel_) filletRadiusLabel_->setVisible(false);
			if (filletRadiusSpin_) filletRadiusSpin_->setVisible(false);

		});

		connect(toolBezierPenAction_, &QAction::triggered, this, [this] {

			preview_->setTool(SvgView::Tool::BezierPen);

			if (measureStatusLabel_) measureStatusLabel_->setVisible(false);

			if (editNodesStatusLabel_) editNodesStatusLabel_->setVisible(false);

			if (filletRadiusLabel_) filletRadiusLabel_->setVisible(false);
			if (filletRadiusSpin_) filletRadiusSpin_->setVisible(false);

			statusBar()->showMessage("Pen: Click to add points, drag for curves, Enter to finish, Esc to cancel", 5000);

		});

		connect(toolTextAction_, &QAction::triggered, this, [this] {

			preview_->setTool(SvgView::Tool::Text);

			if (measureStatusLabel_) measureStatusLabel_->setVisible(false);

			if (editNodesStatusLabel_) editNodesStatusLabel_->setVisible(false);

			if (filletRadiusLabel_) filletRadiusLabel_->setVisible(false);
			if (filletRadiusSpin_) filletRadiusSpin_->setVisible(false);

		});



		setToolActionsEnabled(false);

	}
