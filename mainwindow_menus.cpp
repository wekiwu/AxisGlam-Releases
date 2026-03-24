// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

// Menu and action creation for MainWindow
// Extracted from main.cpp to improve compilation performance

#include "mainwindow.h"
#include "themed_overlay_widget.h"
#include "auxiliary_dock_widget.h"
#include "camera_manager.h"
#include "height_map_compartment.h"
#include "license_manager.h"
#include "license_dialog.h"

// Icon helpers
#include "icons_helpers.h"
#include "shortcut_overlay.h"
#include "ruida_emulator.h"
#include "pcb_prompt_planner.h"
#include "pcb_design_types.h"
#include "pcb_autorouter.h"
#include "pcb_layout_canvas.h"
#include "pcb_visual_planner_dialog.h"

// Qt includes for actions and menus
#include <QAction>
#include <QActionGroup>
#include <QFileDialog>
#include <QFileInfo>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QInputDialog>
#include <QSettings>
#include <QApplication>
#include <QClipboard>
#include <QPainter>
#include <QPixmap>
#include <QCursor>
#include <QTimer>
#include <QKeySequence>
#include <QDialog>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QGroupBox>
#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QProgressDialog>
#include <QPointer>
#include <QPushButton>
#include <QColorDialog>
#include <QSpinBox>
#include <QStyle>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QTreeWidget>
#include <QTreeWidgetItem>
#include <QKeySequenceEdit>
#include <QPlainTextEdit>
#include <QTextBrowser>
#if defined(QT_FEATURE_process) && QT_FEATURE_process == 1
#include <QProcess>
#endif
#include <QDir>
#include <QDesktopServices>
#include <QUrl>
#include <QFormLayout>
#include <QStandardPaths>
#include <QSaveFile>
#if !defined(__ANDROID__) && !defined(Q_OS_IOS) && !defined(LASERAPP_WASM_BUILD)
#include <QPrinter>
#include <QPrintDialog>
#include <QPrintPreviewDialog>
#include <QTextDocument>
#endif

void MainWindow::createActions() {

		{

			QSettings s;

			varTextGlobalSerialNext_ = std::max(0, s.value(QStringLiteral("VariableText/serialNext"), 1).toInt());

		}

		quickStartAction_ = new QAction("&Quick Start…", this);

		quickStartAction_->setIcon(makeComputerIcon(palette().color(QPalette::Highlight), palette().color(QPalette::WindowText)));

		quickStartAction_->setToolTip("Guided setup: pick a machine, import/create, and export/send a job");

		connect(quickStartAction_, &QAction::triggered, this, [this] {

			showQuickStartWizard();

		});



		showStartScreenAction_ = new QAction("Show &Start Screen…", this);

		showStartScreenAction_->setIcon(makeComputerIcon(palette().color(QPalette::Highlight), palette().color(QPalette::WindowText)));

		connect(showStartScreenAction_, &QAction::triggered, this, [this] {

			showStartupWorkflow(true);

		});

		openExamplesFolderAction_ = new QAction("Open &Examples Folder", this);
		openExamplesFolderAction_->setIcon(makeOpenFileIcon(palette().color(QPalette::Highlight), palette().color(QPalette::WindowText)));
		openExamplesFolderAction_->setToolTip("Open built-in showcase artwork and free-use examples");
		connect(openExamplesFolderAction_, &QAction::triggered, this, [this] {
			const QStringList candidates = {
				QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("examples")),
				QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("../examples")),
				QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("../../examples")),
				QDir::current().filePath(QStringLiteral("examples"))
			};

			QString target;
			for (const QString &cand : candidates) {
				if (QDir(cand).exists()) {
					target = QDir(cand).absolutePath();
					break;
				}
			}

			if (target.isEmpty()) {
				statusBar()->showMessage(QStringLiteral("Examples folder not found."), 4000);
				return;
			}

			QDesktopServices::openUrl(QUrl::fromLocalFile(target));
			statusBar()->showMessage(QStringLiteral("Opened examples folder."), 2500);
		});



		defaultNewDocOnStartupAction_ = new QAction("Default to &New Document on Startup", this);

		defaultNewDocOnStartupAction_->setCheckable(true);

		{

			QSettings s;

			defaultNewDocOnStartupAction_->setChecked(s.value("Startup/defaultNewDocument", false).toBool());

		}

		connect(defaultNewDocOnStartupAction_, &QAction::toggled, this, [this](bool checked) {

			QSettings s;

			s.setValue("Startup/defaultNewDocument", checked);

		});



		openAction_ = new QAction("&Open…", this);

		openAction_->setIcon(makeOpenFileIcon(palette().color(QPalette::Highlight), palette().color(QPalette::WindowText)));

		openAction_->setToolTip("Open a project or SVG file");

		openAction_->setShortcut(QKeySequence::Open);

		connect(openAction_, &QAction::triggered, this, &MainWindow::openFile);



		openGcodeProcessAction_ = new QAction("Open &G-code…", this);

		openGcodeProcessAction_->setIcon(makePlayIcon(palette().color(QPalette::Highlight), palette().color(QPalette::WindowText)));

		openGcodeProcessAction_->setToolTip("Load a G-code file and open Process Job");

		connect(openGcodeProcessAction_, &QAction::triggered, this, [this] {

			openGcodeAndProcess();

		});



		newAction_ = new QAction("&New", this);

		newAction_->setIcon(makeNewFileIcon(palette().color(QPalette::Highlight), palette().color(QPalette::WindowText)));

		newAction_->setToolTip("Create a new blank document");

		newAction_->setShortcut(QKeySequence::New);

		connect(newAction_, &QAction::triggered, this, [this] {

			if (newDocumentFromTemplate()) {

				QTimer::singleShot(0, this, [this] {

					if (zoomFitAction_) {

						zoomFitAction_->trigger();

					}

				});

			}

		});



		newFromTemplateAction_ = new QAction("New from &Template\u2026", this);

		newFromTemplateAction_->setToolTip("Browse and open a built-in design template");

		newFromTemplateAction_->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_T));

		connect(newFromTemplateAction_, &QAction::triggered, this, [this] {

			showTemplateGallery();

		});



		importIntoLayerAction_ = new QAction("Import &File Into New Layer\u2026", this);

		importIntoLayerAction_->setIcon(makeImportIcon(palette().color(QPalette::Highlight), palette().color(QPalette::WindowText)));

		importIntoLayerAction_->setToolTip("Import SVG, PDF/AI/EPS, DXF, LightBurn, XCS, HPGL, or images into new layer(s)");

		connect(importIntoLayerAction_, &QAction::triggered, this, [this]() { importSvgIntoNewLayer(); });



		importImageIntoLayerAction_ = new QAction("Import &Image (Quick)…", this);

		importImageIntoLayerAction_->setIcon(makeImageIcon(palette().color(QPalette::Highlight), palette().color(QPalette::WindowText)));

		importImageIntoLayerAction_->setToolTip("Quick image-only import into a new layer");

		connect(importImageIntoLayerAction_, &QAction::triggered, this, [this]() { importImageIntoNewLayer(); });



		saveAction_ = new QAction("&Save", this);

		saveAction_->setIcon(makeSaveFileIcon(palette().color(QPalette::Highlight), palette().color(QPalette::WindowText)));

		saveAction_->setToolTip("Save the current project");

		saveAction_->setShortcut(QKeySequence::Save);

		connect(saveAction_, &QAction::triggered, this, &MainWindow::save);



		saveAsAction_ = new QAction("Save &As…", this);

		saveAsAction_->setIcon(makeSaveFileIcon(palette().color(QPalette::Highlight), palette().color(QPalette::WindowText)));

		saveAsAction_->setToolTip("Save the project under a new name");

		saveAsAction_->setShortcut(QKeySequence::SaveAs);

		connect(saveAsAction_, &QAction::triggered, this, &MainWindow::saveAs);



		saveCloudProjectAction_ = new QAction("Save Project to &Cloud…", this);

		saveCloudProjectAction_->setIcon(makeSaveFileIcon(palette().color(QPalette::Highlight), palette().color(QPalette::WindowText)));

		saveCloudProjectAction_->setToolTip("Save the current project to your AxisGlam cloud storage");

		connect(saveCloudProjectAction_, &QAction::triggered, this, &MainWindow::saveProjectToCloud);



		openCloudProjectAction_ = new QAction("Open Project from C&loud…", this);

		openCloudProjectAction_->setIcon(makeOpenFileIcon(palette().color(QPalette::Highlight), palette().color(QPalette::WindowText)));

		openCloudProjectAction_->setToolTip("Open a project from your AxisGlam cloud storage");

		connect(openCloudProjectAction_, &QAction::triggered, this, &MainWindow::openProjectFromCloud);



		renameCloudProjectAction_ = new QAction("Rename Cloud Project…", this);

		renameCloudProjectAction_->setToolTip("Rename a project in your AxisGlam cloud storage");

		connect(renameCloudProjectAction_, &QAction::triggered, this, &MainWindow::renameProjectInCloud);



		duplicateCloudProjectAction_ = new QAction("Duplicate Cloud Project…", this);

		duplicateCloudProjectAction_->setToolTip("Duplicate a project in your AxisGlam cloud storage");

		connect(duplicateCloudProjectAction_, &QAction::triggered, this, &MainWindow::duplicateProjectInCloud);



		deleteCloudProjectAction_ = new QAction("Delete Cloud Project…", this);

		deleteCloudProjectAction_->setIcon(makeDeleteIcon(palette().color(QPalette::Highlight), palette().color(QPalette::WindowText)));

		deleteCloudProjectAction_->setToolTip("Delete a project from your AxisGlam cloud storage");

		connect(deleteCloudProjectAction_, &QAction::triggered, this, &MainWindow::deleteProjectFromCloud);



		exitAction_ = new QAction("E&xit", this);

		exitAction_->setToolTip("Close the application");

		exitAction_->setShortcut(QKeySequence::Quit);

		connect(exitAction_, &QAction::triggered, this, &QWidget::close);

		keyboardShortcutsAction_ = new QAction("&Keyboard Shortcuts\u2026", this);

		keyboardShortcutsAction_->setToolTip("View and customize keyboard shortcuts");

		keyboardShortcutsAction_->setShortcut(QKeySequence(Qt::Key_Question));

		connect(keyboardShortcutsAction_, &QAction::triggered, this, [this] {

			showKeyboardShortcutsEditor();

		});

		runScriptAction_ = new QAction(QStringLiteral("JS Script Editor\u2026"), this);
		runScriptAction_->setToolTip(QStringLiteral("Open the JavaScript script editor for power-user automation"));
		runScriptAction_->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_J));
		connect(runScriptAction_, &QAction::triggered, this, &MainWindow::openScriptEditor);

		exportSvgAction_ = new QAction("Export &SVG…", this);

		exportSvgAction_->setIcon(makeExportIcon(palette().color(QPalette::Highlight), palette().color(QPalette::WindowText)));

		exportSvgAction_->setToolTip("Export the current document as SVG");

		exportSvgAction_->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_E));

		connect(exportSvgAction_, &QAction::triggered, this, [this] {

			exportSvg();

		});



		exportSelectionToSvgAction_ = new QAction("Export &Selection to SVG…", this);

		exportSelectionToSvgAction_->setIcon(makeExportIcon(palette().color(QPalette::Highlight), palette().color(QPalette::WindowText)));

		exportSelectionToSvgAction_->setToolTip("Export only the current selection as a standalone SVG file");

		connect(exportSelectionToSvgAction_, &QAction::triggered, this, [this] {

			exportSelectionToSvg();

		});



		exportSvgTextOutlinedAction_ = new QAction("Export SVG (Text to &Outline)…", this);

		exportSvgTextOutlinedAction_->setIcon(makeExportIcon(palette().color(QPalette::Highlight), palette().color(QPalette::WindowText)));

		connect(exportSvgTextOutlinedAction_, &QAction::triggered, this, [this] {

			exportSvgTextOutlined();

		});



		exportDspInterchangeAction_ = new QAction("Export for &DSP (SVG Outline)…", this);

		exportDspInterchangeAction_->setIcon(makeExportIcon(palette().color(QPalette::Highlight), palette().color(QPalette::WindowText)));

		exportDspInterchangeAction_->setToolTip("Export an outline-only SVG for DSP workflows (RDWorks/LightBurn)");

		connect(exportDspInterchangeAction_, &QAction::triggered, this, [this] {

			exportSvgTextOutlined();

			QMessageBox::information(this, QStringLiteral("DSP Export"),

				QStringLiteral("Exported an outline SVG. Import it into RDWorks/LightBurn for Ruida/Trocen controllers."));

		});



		uploadDspAction_ = new QAction("Upload to D&SP…", this);

		uploadDspAction_->setIcon(makeExportIcon(palette().color(QPalette::Highlight), palette().color(QPalette::WindowText)));

		uploadDspAction_->setToolTip("Export an outline SVG and upload via an external DSP uploader command");

		connect(uploadDspAction_, &QAction::triggered, this, [this] {

			showDspUploadDialog();

		});



		exportGcodeAction_ = new QAction("Export &G-code…", this);

		exportGcodeAction_->setIcon(makeExportIcon(palette().color(QPalette::Highlight), palette().color(QPalette::WindowText)));

		exportGcodeAction_->setToolTip("Export G-code for cutting/engraving");

		exportGcodeAction_->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_E));

		connect(exportGcodeAction_, &QAction::triggered, this, &MainWindow::exportGcode);



		exportBatchGcodeCsvAction_ = new QAction("Export Batch G-code (&CSV)…", this);

		exportBatchGcodeCsvAction_->setIcon(makeExportIcon(palette().color(QPalette::Highlight), palette().color(QPalette::WindowText)));

		connect(exportBatchGcodeCsvAction_, &QAction::triggered, this, &MainWindow::exportBatchGcodeCsv);

		exportListingPackAction_ = new QAction("Export &Listing Pack\u2026", this);
		exportListingPackAction_->setIcon(makeExportIcon(palette().color(QPalette::Highlight), palette().color(QPalette::WindowText)));
		exportListingPackAction_->setToolTip("Package this design as a complete Etsy / marketplace listing bundle (gallery images, mockups, instructions, and downloads)");
		connect(exportListingPackAction_, &QAction::triggered, this, &MainWindow::openMarketplaceExportDialog);

		orderCuttingAction_ = new QAction("Order Professional &Cutting\u2026", this);
		orderCuttingAction_->setIcon(makeExportIcon(palette().color(QPalette::Highlight), palette().color(QPalette::WindowText)));
		orderCuttingAction_->setToolTip("No machine? Send your design to a professional cutting service");
		connect(orderCuttingAction_, &QAction::triggered, this, &MainWindow::showOrderCuttingDialog);

		processJobAction_ = new QAction("&Process Job…", this);

		processJobAction_->setIcon(makePlayIcon(palette().color(QPalette::Highlight), palette().color(QPalette::WindowText)));

		processJobAction_->setToolTip("Preview and send the current job");

		connect(processJobAction_, &QAction::triggered, this, &MainWindow::processJob);

		runQfdAnalysisAction_ = new QAction("Run Mesh &QFD Analysis…", this);
		runQfdAnalysisAction_->setIcon(makeComputerIcon(palette().color(QPalette::Highlight), palette().color(QPalette::WindowText)));
		runQfdAnalysisAction_->setToolTip("Run mesh readiness QFD calculator and open generated report files");
		connect(runQfdAnalysisAction_, &QAction::triggered, this, &MainWindow::runMeshQfdAnalysis);



		printDesignAction_ = new QAction("&Print Design\u2026", this);
		printDesignAction_->setIcon(neonIcon(QStyle::SP_DialogSaveButton));
		printDesignAction_->setShortcut(QKeySequence::Print);
		printDesignAction_->setToolTip("Print the design layout to a printer");
		connect(printDesignAction_, &QAction::triggered, this, &MainWindow::printDesign);

		print3dAction_ = new QAction("3D &Print (Slice && Send)\u2026", this);
		print3dAction_->setToolTip("Slice an STL/OBJ model and send to a 3D printer via serial");
		connect(print3dAction_, &QAction::triggered, this, &MainWindow::show3dPrintDialog);

		auto *design3dAct = new QAction("3D &Design (CSG)\u2026", this);
		design3dAct->setObjectName(QStringLiteral("design3dAction"));
		design3dAct->setToolTip("Create 3D models with primitives and boolean operations");
		connect(design3dAct, &QAction::triggered, this, &MainWindow::show3dDesignDialog);

		auto *extrudeTo3dAct = new QAction("&Extrude Selection to 3D\u2026", this);
		extrudeTo3dAct->setObjectName(QStringLiteral("extrudeTo3dAction"));
		extrudeTo3dAct->setToolTip("Extrude selected 2D shapes into 3D solids");
		connect(extrudeTo3dAct, &QAction::triggered, this, &MainWindow::extrudeSelectedShapesTo3d);

		printPreviewDesignAction_ = new QAction("Print Pre&view\u2026", this);
		printPreviewDesignAction_->setIcon(neonIcon(QStyle::SP_FileDialogDetailedView));
		printPreviewDesignAction_->setToolTip("Preview the design layout before printing");
		connect(printPreviewDesignAction_, &QAction::triggered, this, &MainWindow::printPreviewDesign);



		frameXtoolWifiAction_ = new QAction("Frame", this);

		frameXtoolWifiAction_->setIcon(makeComputerIcon(palette().color(QPalette::Highlight), palette().color(QPalette::WindowText)));

		connect(frameXtoolWifiAction_, &QAction::triggered, this, [this] {

			frameActiveMachine();

		});




	// F7: Frame Selection (enters framing mode)
	frameSelectionAction_ = new QAction("Frame Selection", this);
	frameSelectionAction_->setShortcut(QKeySequence(Qt::Key_F7));
	frameSelectionAction_->setShortcutContext(Qt::WindowShortcut);
	frameSelectionAction_->setToolTip("Frame selected shapes (F7) - enters framing mode");
	addAction(frameSelectionAction_);
	connect(frameSelectionAction_, &QAction::triggered, this, [this] {
		handleFrameSelection();
	});

	// F8: Frame All/Rect
	frameAllAction_ = new QAction("Frame All", this);
	frameAllAction_->setShortcut(QKeySequence(Qt::Key_F8));
	frameAllAction_->setShortcutContext(Qt::WindowShortcut);
	frameAllAction_->setToolTip("Frame entire job bounds (F8)");
	addAction(frameAllAction_);
	connect(frameAllAction_, &QAction::triggered, this, [this] {
		handleFrameAll();
	});

	// F9: Frame Outlines
	frameOutlineAction_ = new QAction("Frame Outlines", this);
	frameOutlineAction_->setShortcut(QKeySequence(Qt::Key_F9));
	frameOutlineAction_->setShortcutContext(Qt::WindowShortcut);
	frameOutlineAction_->setToolTip("Frame shape outlines (F9)");
	addAction(frameOutlineAction_);
	connect(frameOutlineAction_, &QAction::triggered, this, [this] {
		handleFrameOutline();
	});

	// Emergency Stop (Ctrl+Shift+Escape)
	emergencyStopAction_ = new QAction(QStringLiteral("Emergency Stop"), this);
	emergencyStopAction_->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_Escape));
	emergencyStopAction_->setShortcutContext(Qt::WindowShortcut);
	emergencyStopAction_->setToolTip(QStringLiteral("Emergency stop — halt all machine outputs (Ctrl+Shift+Esc)"));
	addAction(emergencyStopAction_);
	connect(emergencyStopAction_, &QAction::triggered, this, &MainWindow::emergencyStopAll);

		selectMachineAction_ = new QAction("Select &Machine…", this);

		selectMachineAction_->setIcon(makeComputerIcon(palette().color(QPalette::Highlight), palette().color(QPalette::WindowText)));

		selectMachineAction_->setToolTip("Choose your machine profile (power, speeds, bed size)");

		connect(selectMachineAction_, &QAction::triggered, this, [this] { selectMachineType(false); });



		manageMachinesAction_ = new QAction("Manage &Machines…", this);

		manageMachinesAction_->setToolTip("Manage machine library with discovery - create, edit, delete profiles and auto-detect connected machines");

		connect(manageMachinesAction_, &QAction::triggered, this, [this] {
			// Show the machine library compartment
			if (machineLibraryCompartment_) {
				machineLibraryCompartment_->setVisible(!machineLibraryCompartment_->isVisible());
				machineLibraryCompartment_->raise();
			}
		});



		firmwareUpdateAction_ = new QAction("Firmware &Update…", this);

		firmwareUpdateAction_->setIcon(makeComputerIcon(palette().color(QPalette::Highlight), palette().color(QPalette::WindowText)));

		firmwareUpdateAction_->setToolTip("Open the firmware update helper");

		connect(firmwareUpdateAction_, &QAction::triggered, this, [this] {

			showFirmwareUpdateDialog();

		});



		zoomInAction_ = new QAction("Zoom &In", this);

		zoomInAction_->setIcon(makeZoomInIcon(palette().color(QPalette::Highlight), palette().color(QPalette::WindowText)));

		zoomInAction_->setShortcut(QKeySequence::ZoomIn);

		connect(zoomInAction_, &QAction::triggered, this, [this] { preview_->zoomIn(); });



		zoomOutAction_ = new QAction("Zoom &Out", this);

		zoomOutAction_->setIcon(makeZoomOutIcon(palette().color(QPalette::Highlight), palette().color(QPalette::WindowText)));

		zoomOutAction_->setShortcut(QKeySequence::ZoomOut);

		connect(zoomOutAction_, &QAction::triggered, this, [this] { preview_->zoomOut(); });



		zoomResetAction_ = new QAction("Zoom &Reset", this);

		zoomResetAction_->setIcon(makeZoomOutIcon(palette().color(QPalette::Highlight), palette().color(QPalette::WindowText)));

		connect(zoomResetAction_, &QAction::triggered, this, [this] { preview_->resetZoom(); });



		zoomFitAction_ = new QAction("Zoom &Fit", this);

		zoomFitAction_->setIcon(makeZoomFitIcon(palette().color(QPalette::Highlight), palette().color(QPalette::WindowText)));

		connect(zoomFitAction_, &QAction::triggered, this, [this] { preview_->fitToView(); });



		if (!undoGroup_) {
			undoGroup_ = new QUndoGroup(this);
			undoGroup_->addStack(&undoStack_);
			undoGroup_->setActiveStack(&undoStack_);
			undoStack_.setUndoLimit(100);
		}

		undoAction_ = undoGroup_->createUndoAction(this, "&Undo");

		undoAction_->setShortcut(QKeySequence::Undo);

		undoAction_->setIcon(makeUndoIcon(palette().color(QPalette::Highlight), palette().color(QPalette::WindowText)));

		redoAction_ = undoGroup_->createRedoAction(this, "&Redo");

		redoAction_->setShortcut(QKeySequence::Redo);

		redoAction_->setIcon(makeRedoIcon(palette().color(QPalette::Highlight), palette().color(QPalette::WindowText)));

		// Add undo history action
		undoHistoryAction_ = new QAction("Undo &History…", this);
		connect(undoHistoryAction_, &QAction::triggered, this, [this]() {
			QUndoStack *active = undoGroup_ ? undoGroup_->activeStack() : &undoStack_;
			if (!active || active->count() == 0) {
				QMessageBox::information(this, "Undo History", "No undo history available.");
				return;
			}
			QMenu historyMenu;
			const int currentIdx = active->index();
			for (int i = currentIdx - 1; i >= 0 && i >= currentIdx - 10; --i) {
				const QString text = active->text(i);
				auto *act = historyMenu.addAction(QString("%1. %2").arg(currentIdx - i).arg(text.isEmpty() ? "(Action)" : text));
				connect(act, &QAction::triggered, this, [active, i]() {
					if (active) {
						active->setIndex(i);
					}
				});
			}
			if (historyMenu.actions().isEmpty()) {
				auto *empty = historyMenu.addAction("(No undo steps)");
				empty->setEnabled(false);
			}
			historyMenu.exec(QCursor::pos());
		});



		copyAction_ = new QAction("&Copy", this);

		copyAction_->setShortcut(QKeySequence::Copy);

		copyAction_->setShortcutContext(Qt::WindowShortcut);

		addAction(copyAction_);

		copyAction_->setEnabled(false);

		connect(copyAction_, &QAction::triggered, this, [this] {

			copySelectionToClipboard();

		});



		pasteAction_ = new QAction("&Paste", this);

		pasteAction_->setShortcut(QKeySequence::Paste);

		pasteAction_->setShortcutContext(Qt::WindowShortcut);

		addAction(pasteAction_);

		pasteAction_->setEnabled(false);

		connect(pasteAction_, &QAction::triggered, this, [this] {

			pasteFromClipboard();

		});

		pasteInPlaceAction_ = new QAction("Paste In &Place", this);
		pasteInPlaceAction_->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_V));
		pasteInPlaceAction_->setShortcutContext(Qt::WindowShortcut);
		addAction(pasteInPlaceAction_);
		pasteInPlaceAction_->setEnabled(false);
		connect(pasteInPlaceAction_, &QAction::triggered, this, [this] {
			pasteFromClipboard(true);
		});

		selectAllAction_ = new QAction("Select &All", this);
		selectAllAction_->setShortcut(QKeySequence::SelectAll);
		selectAllAction_->setShortcutContext(Qt::WindowShortcut);
		addAction(selectAllAction_);
		connect(selectAllAction_, &QAction::triggered, this, [this] {
			if (!structuredDoc_.has_value() || !preview_) return;
			QVector<int> all;
			all.reserve(structuredDoc_->shapes.size());
			for (int i = 0; i < structuredDoc_->shapes.size(); ++i) {
				if (structuredDoc_->shapes[i].outputEnabled)
					all.append(i);
			}
			preview_->setSelectedShapeIndices(all);
		});

		const QColor selectionAccent = palette().color(QPalette::Highlight);

		const QColor selectionStroke = palette().color(QPalette::Text);



		groupAction_ = new QAction("&Group", this);

		groupAction_->setIcon(makeGroupIcon(false, selectionAccent, selectionStroke));

		groupAction_->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_G));

		groupAction_->setShortcutContext(Qt::WindowShortcut);

		addAction(groupAction_);

		groupAction_->setEnabled(false);

		connect(groupAction_, &QAction::triggered, this, [this] {

			groupSelection();

		});



		ungroupAction_ = new QAction("&Ungroup", this);

		ungroupAction_->setIcon(makeGroupIcon(true, selectionAccent, selectionStroke));

		ungroupAction_->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_G));

		ungroupAction_->setShortcutContext(Qt::WindowShortcut);

		addAction(ungroupAction_);

		ungroupAction_->setEnabled(false);

		connect(ungroupAction_, &QAction::triggered, this, [this] {

			ungroupSelection();

		});



		bringForwardAction_ = new QAction("Bring &Forward", this);

		bringForwardAction_->setIcon(makeArrangeIcon(ArrangeOp::BringForward, palette().color(QPalette::Highlight), palette().color(QPalette::WindowText)));

		bringForwardAction_->setShortcut(QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_Up));

		bringForwardAction_->setShortcutContext(Qt::WindowShortcut);

		addAction(bringForwardAction_);

		bringForwardAction_->setEnabled(false);

		connect(bringForwardAction_, &QAction::triggered, this, [this] {

			arrangeSelection(ArrangeOp::BringForward);

		});



		sendBackwardAction_ = new QAction("Send &Backward", this);

		sendBackwardAction_->setIcon(makeArrangeIcon(ArrangeOp::SendBackward, palette().color(QPalette::Highlight), palette().color(QPalette::WindowText)));

		sendBackwardAction_->setShortcut(QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_Down));

		sendBackwardAction_->setShortcutContext(Qt::WindowShortcut);

		addAction(sendBackwardAction_);

		sendBackwardAction_->setEnabled(false);

		connect(sendBackwardAction_, &QAction::triggered, this, [this] {

			arrangeSelection(ArrangeOp::SendBackward);

		});



		bringToFrontAction_ = new QAction("Bring To &Front", this);

		bringToFrontAction_->setIcon(makeArrangeIcon(ArrangeOp::BringToFront, palette().color(QPalette::Highlight), palette().color(QPalette::WindowText)));

		bringToFrontAction_->setShortcut(QKeySequence(Qt::CTRL | Qt::ALT | Qt::SHIFT | Qt::Key_Up));

		bringToFrontAction_->setShortcutContext(Qt::WindowShortcut);

		addAction(bringToFrontAction_);

		bringToFrontAction_->setEnabled(false);

		connect(bringToFrontAction_, &QAction::triggered, this, [this] {

			arrangeSelection(ArrangeOp::BringToFront);

		});



		sendToBackAction_ = new QAction("Send To &Back", this);

		sendToBackAction_->setIcon(makeArrangeIcon(ArrangeOp::SendToBack, palette().color(QPalette::Highlight), palette().color(QPalette::WindowText)));

		sendToBackAction_->setShortcut(QKeySequence(Qt::CTRL | Qt::ALT | Qt::SHIFT | Qt::Key_Down));

		sendToBackAction_->setShortcutContext(Qt::WindowShortcut);

		addAction(sendToBackAction_);

		sendToBackAction_->setEnabled(false);

		connect(sendToBackAction_, &QAction::triggered, this, [this] {

			arrangeSelection(ArrangeOp::SendToBack);

		});



		const QColor alignAccent = palette().color(QPalette::Highlight);

		const QColor alignStroke = palette().color(QPalette::Text);



		alignLeftAction_ = new QAction("Align &Left", this);

		alignLeftAction_->setIcon(makeAlignIcon(AlignOp::Left, alignAccent, alignStroke));

		alignLeftAction_->setShortcut(QKeySequence(Qt::ALT | Qt::SHIFT | Qt::Key_Left));

		alignLeftAction_->setEnabled(false);

		connect(alignLeftAction_, &QAction::triggered, this, [this] { alignSelection(AlignOp::Left); });



		alignHCenterAction_ = new QAction("Align &Horizontal Center", this);

		alignHCenterAction_->setIcon(makeAlignIcon(AlignOp::HCenter, alignAccent, alignStroke));

		alignHCenterAction_->setShortcut(QKeySequence(Qt::ALT | Qt::SHIFT | Qt::Key_H));

		alignHCenterAction_->setEnabled(false);

		connect(alignHCenterAction_, &QAction::triggered, this, [this] { alignSelection(AlignOp::HCenter); });



		alignRightAction_ = new QAction("Align &Right", this);

		alignRightAction_->setIcon(makeAlignIcon(AlignOp::Right, alignAccent, alignStroke));

		alignRightAction_->setShortcut(QKeySequence(Qt::ALT | Qt::SHIFT | Qt::Key_Right));

		alignRightAction_->setEnabled(false);

		connect(alignRightAction_, &QAction::triggered, this, [this] { alignSelection(AlignOp::Right); });



		alignTopAction_ = new QAction("Align &Top", this);

		alignTopAction_->setIcon(makeAlignIcon(AlignOp::Top, alignAccent, alignStroke));

		alignTopAction_->setShortcut(QKeySequence(Qt::ALT | Qt::SHIFT | Qt::Key_Up));

		alignTopAction_->setEnabled(false);

		connect(alignTopAction_, &QAction::triggered, this, [this] { alignSelection(AlignOp::Top); });



		alignVCenterAction_ = new QAction("Align &Vertical Center", this);

		alignVCenterAction_->setIcon(makeAlignIcon(AlignOp::VCenter, alignAccent, alignStroke));

		alignVCenterAction_->setShortcut(QKeySequence(Qt::ALT | Qt::SHIFT | Qt::Key_V));

		alignVCenterAction_->setEnabled(false);

		connect(alignVCenterAction_, &QAction::triggered, this, [this] { alignSelection(AlignOp::VCenter); });



		alignBottomAction_ = new QAction("Align &Bottom", this);

		alignBottomAction_->setIcon(makeAlignIcon(AlignOp::Bottom, alignAccent, alignStroke));

		alignBottomAction_->setShortcut(QKeySequence(Qt::ALT | Qt::SHIFT | Qt::Key_Down));

		alignBottomAction_->setEnabled(false);

		connect(alignBottomAction_, &QAction::triggered, this, [this] { alignSelection(AlignOp::Bottom); });



		distributeHCentersAction_ = new QAction("Distribute &Horizontally (Centers)", this);

		distributeHCentersAction_->setIcon(makeDistributeIcon(DistributeOp::HCenters, alignAccent, alignStroke));

		distributeHCentersAction_->setEnabled(false);

		connect(distributeHCentersAction_, &QAction::triggered, this, [this] { distributeSelection(DistributeOp::HCenters); });



		distributeVCentersAction_ = new QAction("Distribute &Vertically (Centers)", this);

		distributeVCentersAction_->setIcon(makeDistributeIcon(DistributeOp::VCenters, alignAccent, alignStroke));

		distributeVCentersAction_->setEnabled(false);

		connect(distributeVCentersAction_, &QAction::triggered, this, [this] { distributeSelection(DistributeOp::VCenters); });



		distributeHGapsAction_ = new QAction("Distribute H&orizontally (Gaps, Keep Ends)", this);

		distributeHGapsAction_->setIcon(makeDistributeIcon(DistributeOp::HGaps, alignAccent, alignStroke));

		distributeHGapsAction_->setEnabled(false);

		connect(distributeHGapsAction_, &QAction::triggered, this, [this] { distributeSelection(DistributeOp::HGaps); });



		distributeVGapsAction_ = new QAction("Distribute V&ertically (Gaps, Keep Ends)", this);

		distributeVGapsAction_->setIcon(makeDistributeIcon(DistributeOp::VGaps, alignAccent, alignStroke));

		distributeVGapsAction_->setEnabled(false);

		connect(distributeVGapsAction_, &QAction::triggered, this, [this] { distributeSelection(DistributeOp::VGaps); });



		distributeHGapsAllAction_ = new QAction("Distribute Horizontally (Gaps, Keep &Center)", this);

		distributeHGapsAllAction_->setIcon(makeDistributeIcon(DistributeOp::HGapsAll, alignAccent, alignStroke));

		distributeHGapsAllAction_->setEnabled(false);

		connect(distributeHGapsAllAction_, &QAction::triggered, this, [this] { distributeSelection(DistributeOp::HGapsAll); });



		distributeVGapsAllAction_ = new QAction("Distribute Vertically (Gaps, Keep C&enter)", this);

		distributeVGapsAllAction_->setIcon(makeDistributeIcon(DistributeOp::VGapsAll, alignAccent, alignStroke));

		distributeVGapsAllAction_->setEnabled(false);

		connect(distributeVGapsAllAction_, &QAction::triggered, this, [this] { distributeSelection(DistributeOp::VGapsAll); });



		moveSelectionUpLayerAction_ = new QAction("Move To Layer &Up", this);

		moveSelectionUpLayerAction_->setIcon(neonIcon(QStyle::SP_ArrowUp));

		moveSelectionUpLayerAction_->setEnabled(false);

		connect(moveSelectionUpLayerAction_, &QAction::triggered, this, [this] { moveSelectionToRelativeLayer(-1); });



		moveSelectionDownLayerAction_ = new QAction("Move To Layer &Down", this);

		moveSelectionDownLayerAction_->setIcon(neonIcon(QStyle::SP_ArrowDown));

		moveSelectionDownLayerAction_->setEnabled(false);

		connect(moveSelectionDownLayerAction_, &QAction::triggered, this, [this] {

			moveSelectionToRelativeLayer(+1);

		});



		moveSelectionNewLayerAction_ = new QAction("Move To &New Layer", this);

		moveSelectionNewLayerAction_->setEnabled(false);

		connect(moveSelectionNewLayerAction_, &QAction::triggered, this, [this] {

			moveSelectionToNewLayer();

		});



		maskSelectionAction_ = new QAction("&Mask Selection…", this);

		maskSelectionAction_->setEnabled(false);

		connect(maskSelectionAction_, &QAction::triggered, this, [this] {

			createMaskForSelection();

		});

		if (QClipboard *cb = QApplication::clipboard()) {

			connect(cb, &QClipboard::dataChanged, this, [this] {

				updateClipboardActionEnabled();

			});

		}



		deleteSelectionAction_ = new QAction("&Delete", this);

		deleteSelectionAction_->setIcon(neonIcon(QStyle::SP_TrashIcon));

		deleteSelectionAction_->setShortcut(QKeySequence(Qt::Key_Delete));

		deleteSelectionAction_->setShortcutContext(Qt::WindowShortcut);

		deleteSelectionAction_->setEnabled(false);

		// Explicitly register the action so its shortcut works even when focus is in the view/viewport.

		addAction(deleteSelectionAction_);

		connect(deleteSelectionAction_, &QAction::triggered, this, [this] {

			deleteSelection();

		});



		const QColor toolbarAccent = palette().color(QPalette::Highlight);

		const QColor toolbarStroke = palette().color(QPalette::Text);

		boolUnionAction_ = new QAction("Boolean &Union", this);

		boolUnionAction_->setIcon(makeBooleanIcon(BooleanOp::Union, toolbarAccent, toolbarStroke));

		boolUnionAction_->setEnabled(false);

		connect(boolUnionAction_, &QAction::triggered, this, [this] {

			doBoolean(BooleanOp::Union);

		});

		boolSubtractAction_ = new QAction("Boolean &Subtract", this);

		boolSubtractAction_->setIcon(makeBooleanIcon(BooleanOp::Subtract, toolbarAccent, toolbarStroke));

		boolSubtractAction_->setEnabled(false);

		connect(boolSubtractAction_, &QAction::triggered, this, [this] {

			doBoolean(BooleanOp::Subtract);

		});

		boolIntersectAction_ = new QAction("Boolean &Intersect", this);

		boolIntersectAction_->setIcon(makeBooleanIcon(BooleanOp::Intersect, toolbarAccent, toolbarStroke));

		boolIntersectAction_->setEnabled(false);

		connect(boolIntersectAction_, &QAction::triggered, this, [this] {

			doBoolean(BooleanOp::Intersect);

		});

		// Crop to Shape action
		cropToShapeAction_ = new QAction("Crop to S&hape", this);
		{
			QPixmap pm(18, 18);
			pm.fill(Qt::transparent);
			QPainter ip(&pm);
			ip.setRenderHint(QPainter::Antialiasing, true);
			// Dimmed rect outline (content being cropped)
			QPen dimPen(toolbarStroke, 1.0, Qt::DotLine);
			dimPen.setColor(QColor(toolbarStroke.red(), toolbarStroke.green(), toolbarStroke.blue(), 80));
			ip.setPen(dimPen);
			ip.setBrush(Qt::NoBrush);
			ip.drawRect(QRectF(1, 3, 11, 12));
			// Cutter circle outline
			ip.setPen(QPen(toolbarAccent, 1.5));
			ip.drawEllipse(QRectF(5, 1, 12, 12));
			// Filled intersection area — use painter clip instead of QPainterPath::intersected()
			// to avoid Qt's internal boolean clipper which crashes on Windows Qt 6.
			QPainterPath rp, cp;
			rp.addRect(QRectF(1, 3, 11, 12));
			cp.addEllipse(QRectF(5, 1, 12, 12));
			ip.setPen(Qt::NoPen);
			ip.setBrush(QColor(toolbarAccent.red(), toolbarAccent.green(), toolbarAccent.blue(), 120));
			ip.save();
			ip.setClipPath(cp, Qt::ReplaceClip);
			ip.drawPath(rp);
			ip.restore();
			ip.end();
			cropToShapeAction_->setIcon(QIcon(pm));
		}
		cropToShapeAction_->setEnabled(false);
		connect(cropToShapeAction_, &QAction::triggered, this, [this] {
			cropToShape();
		});



		centerXAction_ = new QAction("Center &X", this);

		centerXAction_->setIcon(makeCenterIcon(CenterAxis::X, toolbarAccent, toolbarStroke));

		centerXAction_->setEnabled(false);

		connect(centerXAction_, &QAction::triggered, this, [this] {

			centerTwoSelected(CenterAxis::X);

		});

		centerYAction_ = new QAction("Center &Y", this);

		centerYAction_->setIcon(makeCenterIcon(CenterAxis::Y, toolbarAccent, toolbarStroke));

		centerYAction_->setEnabled(false);

		connect(centerYAction_, &QAction::triggered, this, [this] {

			centerTwoSelected(CenterAxis::Y);

		});

		centerBothAction_ = new QAction("Center &Both", this);

		centerBothAction_->setIcon(makeCenterIcon(CenterAxis::Both, toolbarAccent, toolbarStroke));

		centerBothAction_->setEnabled(false);

		connect(centerBothAction_, &QAction::triggered, this, [this] {

			centerTwoSelected(CenterAxis::Both);

		});



		layerUpAction_ = new QAction("Layer &Up", this);

		layerUpAction_->setIcon(makeArrowUpIcon(toolbarAccent, toolbarStroke));

		layerUpAction_->setToolTip("Move selection to layer above (front)");

		layerUpAction_->setEnabled(false);

		connect(layerUpAction_, &QAction::triggered, this, [this] {

			moveSelectionToRelativeLayer(-1);

		});

		layerDownAction_ = new QAction("Layer &Down", this);

		layerDownAction_->setIcon(makeArrowDownIcon(toolbarAccent, toolbarStroke));

		layerDownAction_->setToolTip("Move selection to layer below (back)");

		layerDownAction_->setEnabled(false);

		connect(layerDownAction_, &QAction::triggered, this, [this] {

			moveSelectionToRelativeLayer(+1);

		});

		layerNewAction_ = new QAction("&New Layer", this);

		layerNewAction_->setIcon(makeAddLayerIcon(toolbarAccent, toolbarStroke));

		layerNewAction_->setToolTip("Create a new layer and move selection into it");

		layerNewAction_->setEnabled(false);

		connect(layerNewAction_, &QAction::triggered, this, [this] {

			moveSelectionToNewLayer();

		});

		layerMaskAction_ = new QAction("&Mask", this);

		layerMaskAction_->setIcon(makeDeleteIcon(toolbarAccent, toolbarStroke));

		layerMaskAction_->setToolTip("Create a rectangle mask around the selection (optionally on a new layer behind it)");

		layerMaskAction_->setEnabled(false);

		connect(layerMaskAction_, &QAction::triggered, this, [this] {

			createMaskForSelection();

		});



		arrayAction_ = new QAction("&Array…", this);

		arrayAction_->setIcon(toolIconFor("array", palette()));

		arrayAction_->setToolTip("Create linear or circular arrays (with optional test grid power/speed variation)");

		arrayAction_->setEnabled(false);

		connect(arrayAction_, &QAction::triggered, this, [this] {

			createTestGridSelection();

		});



		autoArrangeAction_ = new QAction("Auto-&Arrange…", this);

		autoArrangeAction_->setIcon(neonIcon(QStyle::SP_BrowserReload));

		autoArrangeAction_->setToolTip("Pack the selected shapes into the work area");

		autoArrangeAction_->setEnabled(false);

		connect(autoArrangeAction_, &QAction::triggered, this, [this] {

			autoArrangeSelection();

		});



		releasePathAction_ = new QAction("&Release Path", this);

		releasePathAction_->setToolTip("Decompose a path into separate contours");

		connect(releasePathAction_, &QAction::triggered, this, [this] {

			releaseSelection();

		});



		breakApartPathAction_ = new QAction("&Break Apart", this);

		breakApartPathAction_->setToolTip("Break paths into separate contours");

		connect(breakApartPathAction_, &QAction::triggered, this, [this] {

			releaseSelection();

		});



		reversePathAction_ = new QAction("&Reverse Path Direction", this);

		reversePathAction_->setToolTip("Reverse the direction of selected paths (affects cut order and lead-ins)");

		connect(reversePathAction_, &QAction::triggered, this, [this] {

			reverseSelectedPaths();

		});



		joinPathsAction_ = new QAction("&Join Paths…", this);

		joinPathsAction_->setToolTip("Join open path endpoints to form continuous cuts");

		connect(joinPathsAction_, &QAction::triggered, this, [this] {

			weldJoinSelection();

		});



		traceImageAction_ = new QAction("&Trace Image…", this);

		traceImageAction_->setIcon(neonIcon(QStyle::SP_FileDialogDetailedView));

		traceImageAction_->setToolTip("Convert a selected image into vector paths");

		connect(traceImageAction_, &QAction::triggered, this, [this] {

			traceSelectedImage();

		});



		alphaOutlineAction_ = new QAction("Alpha &Outline", this);

		alphaOutlineAction_->setIcon(neonIcon(QStyle::SP_FileDialogDetailedView));

		alphaOutlineAction_->setToolTip("Outline non-transparent regions of a selected image");

		connect(alphaOutlineAction_, &QAction::triggered, this, [this] {

			traceSelectedImageAlphaOutline();

		});



		maskImageWithSelectionAction_ = new QAction("Mask &Image With Selection", this);

		maskImageWithSelectionAction_->setIcon(neonIcon(QStyle::SP_DialogApplyButton));

		maskImageWithSelectionAction_->setEnabled(false);

		connect(maskImageWithSelectionAction_, &QAction::triggered, this, [this] {

			maskSelectedImageWithSelection();

		});



		maskImageWithSelectionEvenOddAction_ = new QAction("Mask Image With Selection (&Even-Odd)", this);

		maskImageWithSelectionEvenOddAction_->setIcon(neonIcon(QStyle::SP_DialogApplyButton));

		maskImageWithSelectionEvenOddAction_->setEnabled(false);

		connect(maskImageWithSelectionEvenOddAction_, &QAction::triggered, this, [this] {

			maskSelectedImageWithSelection(Qt::OddEvenFill);

		});



		clearImageMaskAction_ = new QAction("Clear Image &Mask", this);

		clearImageMaskAction_->setIcon(neonIcon(QStyle::SP_DialogResetButton));

		clearImageMaskAction_->setEnabled(false);

		connect(clearImageMaskAction_, &QAction::triggered, this, [this] {

			clearMaskForSelectedImage();

		});



		aiRemoveBackgroundAction_ = new QAction("AI: Remove &Background…", this);

		aiRemoveBackgroundAction_->setIcon(neonIcon(QStyle::SP_DialogApplyButton));

		aiRemoveBackgroundAction_->setEnabled(false);

		aiRemoveBackgroundAction_->setToolTip("Remove background using an embedded AI model (U2Net)");

		connect(aiRemoveBackgroundAction_, &QAction::triggered, this, [this] {

			aiRemoveBackgroundFromSelectedImage();

		});



		aiUpscaleImage2xAction_ = new QAction("AI: Upscale &2x…", this);

		aiUpscaleImage2xAction_->setIcon(neonIcon(QStyle::SP_ArrowUp));

		aiUpscaleImage2xAction_->setEnabled(false);

		aiUpscaleImage2xAction_->setToolTip("Upscale image 2x using an embedded AI model");

		connect(aiUpscaleImage2xAction_, &QAction::triggered, this, [this] {

			aiUpscaleSelectedImage2x();

		});



		offsetSelectionAction_ = new QAction("&Offset…", this);

		offsetSelectionAction_->setIcon(neonIcon(QStyle::SP_ArrowRight));

		offsetSelectionAction_->setToolTip("Offset selected paths (kerf compensation, outlines)");

		connect(offsetSelectionAction_, &QAction::triggered, this, [this] {

			offsetSelection();

		});



		addPolygonAction_ = new QAction("Add &Polygon…", this);

		addPolygonAction_->setIcon(toolIconFor("hex", palette()));

		addPolygonAction_->setToolTip("Create a regular polygon in the work area");

		addPolygonAction_->setEnabled(false);

		connect(addPolygonAction_, &QAction::triggered, this, [this] {

			addPolygon();

		});



		addTabsAction_ = new QAction("Add &Tabs…", this);

		addTabsAction_->setIcon(neonIcon(QStyle::SP_FileDialogInfoView));

		addTabsAction_->setToolTip("Add holding tabs to selected outlines");

		addTabsAction_->setEnabled(false);

		connect(addTabsAction_, &QAction::triggered, this, [this] {

			addTabsToSelection();

		});



		showGearAnimatorAction_ = new QAction("Gear &Generator…", this);

		showGearAnimatorAction_->setEnabled(false);

		connect(showGearAnimatorAction_, &QAction::triggered, this, [this] {

			showGearAnimator();

		});



		generatePlanetaryGearAction_ = new QAction("&Planetary Gears…", this);

		generatePlanetaryGearAction_->setEnabled(false);

		connect(generatePlanetaryGearAction_, &QAction::triggered, this, [this] {

			showGeneratorOverlay(QStringLiteral("planetary-gears"));

		});



		generateGearTrainSolverAction_ = new QAction("Gear &Train Solver…", this);

		generateGearTrainSolverAction_->setEnabled(false);

		connect(generateGearTrainSolverAction_, &QAction::triggered, this, [this] {

			showGeneratorOverlay(QStringLiteral("gear-train"));

		});



		generateBearingAction_ = new QAction("&Bearing…", this);

		generateBearingAction_->setEnabled(false);

		connect(generateBearingAction_, &QAction::triggered, this, [this] { showGeneratorOverlay(QStringLiteral("bearing")); });



		generateShaftAction_ = new QAction("&Shaft…", this);

		generateShaftAction_->setEnabled(false);

		connect(generateShaftAction_, &QAction::triggered, this, [this] { showGeneratorOverlay(QStringLiteral("shaft")); });



		generateMountingPlateAction_ = new QAction("&Mounting Plate…", this);

		generateMountingPlateAction_->setEnabled(false);

		connect(generateMountingPlateAction_, &QAction::triggered, this, [this] { showGeneratorOverlay(QStringLiteral("mounting-plate")); });



		generateBoxAction_ = new QAction("&Box…", this);

		generateBoxAction_->setEnabled(false);

		connect(generateBoxAction_, &QAction::triggered, this, [this] {

			showGeneratorOverlay(QStringLiteral("box"));

		});



		generateCardboardBoxAction_ = new QAction("&Cardboard Box…", this);

		generateCardboardBoxAction_->setEnabled(false);

		connect(generateCardboardBoxAction_, &QAction::triggered, this, [this] {

			showGeneratorOverlay(QStringLiteral("cardboard-box"));

		});



		generateMapSignAction_ = new QAction("&Map Sign…", this);

		generateMapSignAction_->setEnabled(false);

		connect(generateMapSignAction_, &QAction::triggered, this, [this] {

			showGeneratorOverlay(QStringLiteral("map-sign"));

		});



		generateOrnamentAction_ = new QAction("&Ornament / Keychain…", this);

		generateOrnamentAction_->setEnabled(false);

		connect(generateOrnamentAction_, &QAction::triggered, this, [this] {

			showGeneratorOverlay(QStringLiteral("ornament"));

		});



		generateKerfTestAction_ = new QAction("&Kerf Test…", this);

		generateKerfTestAction_->setEnabled(false);

		connect(generateKerfTestAction_, &QAction::triggered, this, [this] {

			showGeneratorOverlay(QStringLiteral("kerf-test"));

		});



		generate3dSlicesAction_ = new QAction("Slice &Mesh (STL/OBJ)…", this);

		generate3dSlicesAction_->setToolTip("Slice a 3D mesh (STL/OBJ) into 2D cuttable parts");

		generate3dSlicesAction_->setEnabled(true);

		connect(generate3dSlicesAction_, &QAction::triggered, this, [this] {
			REQUIRE_PRO_LICENSE();
			showGeneratorOverlay(QStringLiteral("3d-slices"));

		});

		photogrammetryAction_ = new QAction(tr("&Photo Scan to 3D Mesh…"), this);
		photogrammetryAction_->setToolTip(tr("Reconstruct a 3D mesh from phone photos using local Structure-from-Motion (no cloud)"));
		photogrammetryAction_->setEnabled(true);
		connect(photogrammetryAction_, &QAction::triggered, this, &MainWindow::onPhotogrammetryRequested);

		ssleLaserAction_ = new QAction(QStringLiteral("UV &Subsurface Engraving (SSLE)..."), this);
		ssleLaserAction_->setToolTip(QStringLiteral("3D subsurface laser engraving in glass/crystal using UV laser"));
		ssleLaserAction_->setEnabled(true);
		connect(ssleLaserAction_, &QAction::triggered, this, [this] {
			REQUIRE_PRO_LICENSE();
			showSsleDialog();
		});



		generateQrCodeAction_ = new QAction("&QR Code…", this);

		generateQrCodeAction_->setEnabled(false);

		connect(generateQrCodeAction_, &QAction::triggered, this, [this] {

			showGeneratorOverlay(QStringLiteral("qr-code"));

		});



		generateBarcodeAction_ = new QAction("&Barcode…", this);

		generateBarcodeAction_->setEnabled(false);

		connect(generateBarcodeAction_, &QAction::triggered, this, [this] {

			showGeneratorOverlay(QStringLiteral("barcode"));

		});



		generateDataMatrixAction_ = new QAction("&Data Matrix…", this);

		generateDataMatrixAction_->setEnabled(false);

		connect(generateDataMatrixAction_, &QAction::triggered, this, [this] {

			showGeneratorOverlay(QStringLiteral("barcode"));

		});



		generateAztecAction_ = new QAction("&Aztec…", this);

		generateAztecAction_->setEnabled(false);

		connect(generateAztecAction_, &QAction::triggered, this, [this] {

			showGeneratorOverlay(QStringLiteral("barcode"));

		});



		generateMicroQrAction_ = new QAction("&Micro QR…", this);

		generateMicroQrAction_->setEnabled(false);

		connect(generateMicroQrAction_, &QAction::triggered, this, [this] {

			showGeneratorOverlay(QStringLiteral("barcode"));

		});



		generatePuzzleAction_ = new QAction("&Puzzle…", this);

		generatePuzzleAction_->setEnabled(false);

		connect(generatePuzzleAction_, &QAction::triggered, this, [this] {
			showGeneratorOverlay(QStringLiteral("puzzle"));
		});

		// --- New module actions (MeerK40t-inspired) ---
		generateMaterialTestAction_ = new QAction("Material &Test Grid…", this);
		generateMaterialTestAction_->setEnabled(false);
		connect(generateMaterialTestAction_, &QAction::triggered, this, [this] {
			showGeneratorOverlay(QStringLiteral("material-test"));
		});

		generateLivingHingeAction_ = new QAction("Li&ving Hinge…", this);
		generateLivingHingeAction_->setEnabled(false);
		connect(generateLivingHingeAction_, &QAction::triggered, this, [this] {
			showGeneratorOverlay(QStringLiteral("living-hinge"));
		});

		// --- New parametric generators ---
		generateSpirographAction_ = new QAction("S&pirograph…", this);
		generateSpirographAction_->setEnabled(false);
		connect(generateSpirographAction_, &QAction::triggered, this, [this] {
			showGeneratorOverlay(QStringLiteral("spirograph"));
		});

		generateHoneycombAction_ = new QAction("&Honeycomb…", this);
		generateHoneycombAction_->setEnabled(false);
		connect(generateHoneycombAction_, &QAction::triggered, this, [this] {
			showGeneratorOverlay(QStringLiteral("honeycomb"));
		});

		generateWaveLatticeAction_ = new QAction("&Wave/Lattice…", this);
		generateWaveLatticeAction_->setEnabled(false);
		connect(generateWaveLatticeAction_, &QAction::triggered, this, [this] {
			showGeneratorOverlay(QStringLiteral("wave-lattice"));
		});

		generateVoronoiAction_ = new QAction("&Voronoi…", this);
		generateVoronoiAction_->setEnabled(false);
		connect(generateVoronoiAction_, &QAction::triggered, this, [this] {
			showGeneratorOverlay(QStringLiteral("voronoi"));
		});

		generateCelticKnotAction_ = new QAction("C&eltic Knot…", this);
		generateCelticKnotAction_->setEnabled(false);
		connect(generateCelticKnotAction_, &QAction::triggered, this, [this] {
			showGeneratorOverlay(QStringLiteral("celtic-knot"));
		});

		generateCoasterAction_ = new QAction("C&oaster…", this);
		generateCoasterAction_->setEnabled(false);
		connect(generateCoasterAction_, &QAction::triggered, this, [this] {
			showGeneratorOverlay(QStringLiteral("coaster"));
		});

		generateRulerScaleAction_ = new QAction("&Ruler/Scale…", this);
		generateRulerScaleAction_->setEnabled(false);
		connect(generateRulerScaleAction_, &QAction::triggered, this, [this] {
			showGeneratorOverlay(QStringLiteral("ruler-scale"));
		});

		generateMazeAction_ = new QAction("Ma&ze…", this);
		generateMazeAction_->setEnabled(false);
		connect(generateMazeAction_, &QAction::triggered, this, [this] {
			showGeneratorOverlay(QStringLiteral("maze"));
		});

		generateFractalAction_ = new QAction("&Fractal…", this);
		generateFractalAction_->setEnabled(false);
		connect(generateFractalAction_, &QAction::triggered, this, [this] {
			showGeneratorOverlay(QStringLiteral("fractal"));
		});

		generateMandalaAction_ = new QAction("Ma&ndala…", this);
		generateMandalaAction_->setEnabled(false);
		connect(generateMandalaAction_, &QAction::triggered, this, [this] {
			showGeneratorOverlay(QStringLiteral("mandala"));
		});

		generateLayeredWallArtAction_ = new QAction("&Layered Wall Art…", this);
		generateLayeredWallArtAction_->setEnabled(false);
		connect(generateLayeredWallArtAction_, &QAction::triggered, this, [this] {
			showGeneratorOverlay(QStringLiteral("layered-wall-art"));
		});

		generateMandalaSilhouetteAction_ = new QAction("Mandala &Silhouette…", this);
		generateMandalaSilhouetteAction_->setEnabled(false);
		connect(generateMandalaSilhouetteAction_, &QAction::triggered, this, [this] {
			showGeneratorOverlay(QStringLiteral("mandala-silhouette"));
		});

		generateStencilTextAction_ = new QAction("S&tencil Text…", this);
		generateStencilTextAction_->setEnabled(false);
		connect(generateStencilTextAction_, &QAction::triggered, this, [this] {
			showGeneratorOverlay(QStringLiteral("stencil-text"));
		});

		generateDovetailJointAction_ = new QAction("&Dovetail Joint…", this);
		generateDovetailJointAction_->setEnabled(false);
		connect(generateDovetailJointAction_, &QAction::triggered, this, [this] {
			showGeneratorOverlay(QStringLiteral("dovetail-joint"));
		});

		generateSlotTabJointAction_ = new QAction("Slot/&Tab Joint…", this);
		generateSlotTabJointAction_->setEnabled(false);
		connect(generateSlotTabJointAction_, &QAction::triggered, this, [this] {
			showGeneratorOverlay(QStringLiteral("slot-tab-joint"));
		});

		generatePhoneStandAction_ = new QAction("Phone S&tand…", this);
		generatePhoneStandAction_->setEnabled(false);
		connect(generatePhoneStandAction_, &QAction::triggered, this, [this] {
			showGeneratorOverlay(QStringLiteral("phone-stand"));
		});

		// --- Batch 2 generators ---
		generateDividerTrayAction_ = new QAction("Di&vider Tray…", this);
		generateDividerTrayAction_->setEnabled(false);
		connect(generateDividerTrayAction_, &QAction::triggered, this, [this] {
			showGeneratorOverlay(QStringLiteral("divider-tray"));
		});

		generateHingedLidBoxAction_ = new QAction("&Hinged Lid Box…", this);
		generateHingedLidBoxAction_->setEnabled(false);
		connect(generateHingedLidBoxAction_, &QAction::triggered, this, [this] {
			showGeneratorOverlay(QStringLiteral("hinged-lid-box"));
		});

		generateSlidingLidBoxAction_ = new QAction("Sl&iding Lid Box…", this);
		generateSlidingLidBoxAction_->setEnabled(false);
		connect(generateSlidingLidBoxAction_, &QAction::triggered, this, [this] {
			showGeneratorOverlay(QStringLiteral("sliding-lid-box"));
		});

		generateElectronicsEnclosureAction_ = new QAction("&Electronics Enclosure…", this);
		generateElectronicsEnclosureAction_->setEnabled(false);
		connect(generateElectronicsEnclosureAction_, &QAction::triggered, this, [this] {
			showGeneratorOverlay(QStringLiteral("electronics-enclosure"));
		});

		generateShelfAction_ = new QAction("She&lf…", this);
		generateShelfAction_->setEnabled(false);
		connect(generateShelfAction_, &QAction::triggered, this, [this] {
			showGeneratorOverlay(QStringLiteral("shelf"));
		});

		generateNameplateAction_ = new QAction("&Nameplate…", this);
		generateNameplateAction_->setEnabled(false);
		connect(generateNameplateAction_, &QAction::triggered, this, [this] {
			showGeneratorOverlay(QStringLiteral("nameplate"));
		});

		generatePictureFrameAction_ = new QAction("&Picture Frame…", this);
		generatePictureFrameAction_->setEnabled(false);
		connect(generatePictureFrameAction_, &QAction::triggered, this, [this] {
			showGeneratorOverlay(QStringLiteral("picture-frame"));
		});

		generateEaselAction_ = new QAction("Ea&sel Stand…", this);
		generateEaselAction_->setEnabled(false);
		connect(generateEaselAction_, &QAction::triggered, this, [this] {
			showGeneratorOverlay(QStringLiteral("easel"));
		});

		generateLaptopStandAction_ = new QAction("Lap&top Stand…", this);
		generateLaptopStandAction_->setEnabled(false);
		connect(generateLaptopStandAction_, &QAction::triggered, this, [this] {
			showGeneratorOverlay(QStringLiteral("laptop-stand"));
		});

		generateClockFaceAction_ = new QAction("Cl&ock Face…", this);
		generateClockFaceAction_->setEnabled(false);
		connect(generateClockFaceAction_, &QAction::triggered, this, [this] {
			showGeneratorOverlay(QStringLiteral("clock-face"));
		});

		generateLampBoxAction_ = new QAction("La&mp Box…", this);
		generateLampBoxAction_->setEnabled(false);
		connect(generateLampBoxAction_, &QAction::triggered, this, [this] {
			showGeneratorOverlay(QStringLiteral("lamp-box"));
		});

		generatePegboardAction_ = new QAction("Pe&gboard…", this);
		generatePegboardAction_->setEnabled(false);
		connect(generatePegboardAction_, &QAction::triggered, this, [this] {
			showGeneratorOverlay(QStringLiteral("pegboard"));
		});

		generateStorageBinAction_ = new QAction("Stora&ge Bin…", this);
		generateStorageBinAction_->setEnabled(false);
		connect(generateStorageBinAction_, &QAction::triggered, this, [this] {
			showGeneratorOverlay(QStringLiteral("storage-bin"));
		});

		generateConsolePanelAction_ = new QAction("Console Pa&nel…", this);
		generateConsolePanelAction_->setEnabled(false);
		connect(generateConsolePanelAction_, &QAction::triggered, this, [this] {
			showGeneratorOverlay(QStringLiteral("console-panel"));
		});

		generateSpoolAction_ = new QAction("Sp&ool…", this);
		generateSpoolAction_->setEnabled(false);
		connect(generateSpoolAction_, &QAction::triggered, this, [this] {
			showGeneratorOverlay(QStringLiteral("spool"));
		});

		generateWallHookAction_ = new QAction("&Wall Hook Rack…", this);
		generateWallHookAction_->setEnabled(false);
		connect(generateWallHookAction_, &QAction::triggered, this, [this] {
			showGeneratorOverlay(QStringLiteral("wall-hook"));
		});

		generateCamProfileAction_ = new QAction("Ca&m Profile…", this);
		generateCamProfileAction_->setEnabled(false);
		connect(generateCamProfileAction_, &QAction::triggered, this, [this] {
			showGeneratorOverlay(QStringLiteral("cam-profile"));
		});

		generateFlexureSpringAction_ = new QAction("Fle&xure Spring…", this);
		generateFlexureSpringAction_->setEnabled(false);
		connect(generateFlexureSpringAction_, &QAction::triggered, this, [this] {
			showGeneratorOverlay(QStringLiteral("flexure-spring"));
		});

		generateCrossLapJointAction_ = new QAction("C&ross-Lap Joint…", this);
		generateCrossLapJointAction_->setEnabled(false);
		connect(generateCrossLapJointAction_, &QAction::triggered, this, [this] {
			showGeneratorOverlay(QStringLiteral("cross-lap-joint"));
		});

		generateGridfinityAction_ = new QAction("&Gridfinity Bin…", this);
		generateGridfinityAction_->setEnabled(false);
		connect(generateGridfinityAction_, &QAction::triggered, this, [this] {
			showGeneratorOverlay(QStringLiteral("gridfinity"));
		});

		generateDiceTowerAction_ = new QAction("Dice To&wer…", this);
		generateDiceTowerAction_->setEnabled(false);
		connect(generateDiceTowerAction_, &QAction::triggered, this, [this] {
			showGeneratorOverlay(QStringLiteral("dice-tower"));
		});

		generatePulleyAction_ = new QAction("P&ulley…", this);
		generatePulleyAction_->setEnabled(false);
		connect(generatePulleyAction_, &QAction::triggered, this, [this] {
			showGeneratorOverlay(QStringLiteral("pulley"));
		});

		generateSquiggleCamAction_ = new QAction("S&quiggleCam…", this);
		generateSquiggleCamAction_->setEnabled(false);
		connect(generateSquiggleCamAction_, &QAction::triggered, this, [this] {
			showGeneratorOverlay(QStringLiteral("squigglecam"));
		});

		generateSoundwaveAction_ = new QAction("Sound&wave Engraver…", this);
		generateSoundwaveAction_->setEnabled(false);
		connect(generateSoundwaveAction_, &QAction::triggered, this, [this] {
			showGeneratorOverlay(QStringLiteral("soundwave"));
		});

		// --- Christmas Ornament generators ---
		generateSnowflakeAction_ = new QAction("Sno&wflake…", this);
		generateSnowflakeAction_->setEnabled(false);
		connect(generateSnowflakeAction_, &QAction::triggered, this, [this] {
			showGeneratorOverlay(QStringLiteral("snowflake"));
		});

		generateInterlockingBaubleAction_ = new QAction("Interlocking &Bauble…", this);
		generateInterlockingBaubleAction_->setEnabled(false);
		connect(generateInterlockingBaubleAction_, &QAction::triggered, this, [this] {
			showGeneratorOverlay(QStringLiteral("interlocking-bauble"));
		});

		generateShadowBoxOrnamentAction_ = new QAction("Shadow Bo&x Ornament…", this);
		generateShadowBoxOrnamentAction_->setEnabled(false);
		connect(generateShadowBoxOrnamentAction_, &QAction::triggered, this, [this] {
			showGeneratorOverlay(QStringLiteral("shadow-box-ornament"));
		});

		generateNameOrnamentAction_ = new QAction("Name &Ornament…", this);
		generateNameOrnamentAction_->setEnabled(false);
		connect(generateNameOrnamentAction_, &QAction::triggered, this, [this] {
			showGeneratorOverlay(QStringLiteral("name-ornament"));
		});

		generateGeometricStarAction_ = new QAction("Geometric St&ar…", this);
		generateGeometricStarAction_->setEnabled(false);
		connect(generateGeometricStarAction_, &QAction::triggered, this, [this] {
			showGeneratorOverlay(QStringLiteral("geometric-star"));
		});

		generateChristmasTree3dAction_ = new QAction("3D Christmas &Tree…", this);
		generateChristmasTree3dAction_->setEnabled(false);
		connect(generateChristmasTree3dAction_, &QAction::triggered, this, [this] {
			showGeneratorOverlay(QStringLiteral("christmas-tree-3d"));
		});

		generateArticulatedFigureAction_ = new QAction("Articulated Fi&gure…", this);
		generateArticulatedFigureAction_->setEnabled(false);
		connect(generateArticulatedFigureAction_, &QAction::triggered, this, [this] {
			showGeneratorOverlay(QStringLiteral("articulated-figure"));
		});

		generateWreathAction_ = new QAction("Wr&eath…", this);
		generateWreathAction_->setEnabled(false);
		connect(generateWreathAction_, &QAction::triggered, this, [this] {
			showGeneratorOverlay(QStringLiteral("wreath"));
		});

		generateNestingOrnamentAction_ = new QAction("Nestin&g Ornament…", this);
		generateNestingOrnamentAction_->setEnabled(false);
		connect(generateNestingOrnamentAction_, &QAction::triggered, this, [this] {
			showGeneratorOverlay(QStringLiteral("nesting-ornament"));
		});

		generateGeodesicOrnamentAction_ = new QAction("Geo&desic Ornament…", this);
		generateGeodesicOrnamentAction_->setEnabled(false);
		connect(generateGeodesicOrnamentAction_, &QAction::triggered, this, [this] {
			showGeneratorOverlay(QStringLiteral("geodesic-ornament"));
		});

		// ── Jewelry & Wearables ──
		generateEarringAction_ = new QAction("&Earrings…", this);
		generateEarringAction_->setEnabled(false);
		connect(generateEarringAction_, &QAction::triggered, this, [this] {
			showGeneratorOverlay(QStringLiteral("earring"));
		});

		generatePendantAction_ = new QAction("&Pendant…", this);
		generatePendantAction_->setEnabled(false);
		connect(generatePendantAction_, &QAction::triggered, this, [this] {
			showGeneratorOverlay(QStringLiteral("pendant"));
		});

		generateRingAction_ = new QAction("&Ring…", this);
		generateRingAction_->setEnabled(false);
		connect(generateRingAction_, &QAction::triggered, this, [this] {
			showGeneratorOverlay(QStringLiteral("ring"));
		});

		generateBraceletAction_ = new QAction("&Bracelet…", this);
		generateBraceletAction_->setEnabled(false);
		connect(generateBraceletAction_, &QAction::triggered, this, [this] {
			showGeneratorOverlay(QStringLiteral("bracelet"));
		});

		generateBroochAction_ = new QAction("Br&ooch…", this);
		generateBroochAction_->setEnabled(false);
		connect(generateBroochAction_, &QAction::triggered, this, [this] {
			showGeneratorOverlay(QStringLiteral("brooch"));
		});

		generateHairCombAction_ = new QAction("&Hair Comb…", this);
		generateHairCombAction_->setEnabled(false);
		connect(generateHairCombAction_, &QAction::triggered, this, [this] {
			showGeneratorOverlay(QStringLiteral("hair-comb"));
		});

		generateCharmSetAction_ = new QAction("&Charm Set…", this);
		generateCharmSetAction_->setEnabled(false);
		connect(generateCharmSetAction_, &QAction::triggered, this, [this] {
			showGeneratorOverlay(QStringLiteral("charm-set"));
		});

		generateTiaraAction_ = new QAction("&Tiara…", this);
		generateTiaraAction_->setEnabled(false);
		connect(generateTiaraAction_, &QAction::triggered, this, [this] {
			showGeneratorOverlay(QStringLiteral("tiara"));
		});

		generateBoloTieAction_ = new QAction("Bolo T&ie…", this);
		generateBoloTieAction_->setEnabled(false);
		connect(generateBoloTieAction_, &QAction::triggered, this, [this] {
			showGeneratorOverlay(QStringLiteral("bolo-tie"));
		});

		generateCollarNecklaceAction_ = new QAction("Collar &Necklace…", this);
		generateCollarNecklaceAction_->setEnabled(false);
		connect(generateCollarNecklaceAction_, &QAction::triggered, this, [this] {
			showGeneratorOverlay(QStringLiteral("collar-necklace"));
		});

		// ── Lighting & Lamps ──
		generateLampshadeAction_ = new QAction("&Lampshade…", this);
		generateLampshadeAction_->setEnabled(false);
		connect(generateLampshadeAction_, &QAction::triggered, this, [this] {
			showGeneratorOverlay(QStringLiteral("lampshade"));
		});

		generateTeaLightAction_ = new QAction("&Tea Light Holder…", this);
		generateTeaLightAction_->setEnabled(false);
		connect(generateTeaLightAction_, &QAction::triggered, this, [this] {
			showGeneratorOverlay(QStringLiteral("tea-light"));
		});

		generateLanternAction_ = new QAction("La&ntern…", this);
		generateLanternAction_->setEnabled(false);
		connect(generateLanternAction_, &QAction::triggered, this, [this] {
			showGeneratorOverlay(QStringLiteral("lantern"));
		});

		generateLightBoxAction_ = new QAction("Light Bo&x…", this);
		generateLightBoxAction_->setEnabled(false);
		connect(generateLightBoxAction_, &QAction::triggered, this, [this] {
			showGeneratorOverlay(QStringLiteral("light-box"));
		});

		generateNightLightAction_ = new QAction("Ni&ght Light…", this);
		generateNightLightAction_->setEnabled(false);
		connect(generateNightLightAction_, &QAction::triggered, this, [this] {
			showGeneratorOverlay(QStringLiteral("night-light"));
		});

		generateChandelierAction_ = new QAction("Chan&delier…", this);
		generateChandelierAction_->setEnabled(false);
		connect(generateChandelierAction_, &QAction::triggered, this, [this] {
			showGeneratorOverlay(QStringLiteral("chandelier"));
		});

		generateCandleWrapAction_ = new QAction("Candle &Wrap…", this);
		generateCandleWrapAction_->setEnabled(false);
		connect(generateCandleWrapAction_, &QAction::triggered, this, [this] {
			showGeneratorOverlay(QStringLiteral("candle-wrap"));
		});

		// ── Games & Educational ──
		generateChessSetAction_ = new QAction("C&hess Set…", this);
		generateChessSetAction_->setEnabled(false);
		connect(generateChessSetAction_, &QAction::triggered, this, [this] {
			showGeneratorOverlay(QStringLiteral("chess-set"));
		});

		generateTangramAction_ = new QAction("Tang&ram…", this);
		generateTangramAction_->setEnabled(false);
		connect(generateTangramAction_, &QAction::triggered, this, [this] {
			showGeneratorOverlay(QStringLiteral("tangram"));
		});

		generateTicTacToeAction_ = new QAction("Tic-Tac-&Toe…", this);
		generateTicTacToeAction_->setEnabled(false);
		connect(generateTicTacToeAction_, &QAction::triggered, this, [this] {
			showGeneratorOverlay(QStringLiteral("tic-tac-toe"));
		});

		generateCardBoxAction_ = new QAction("Card &Box…", this);
		generateCardBoxAction_->setEnabled(false);
		connect(generateCardBoxAction_, &QAction::triggered, this, [this] {
			showGeneratorOverlay(QStringLiteral("card-box"));
		});

		generateFidgetSpinnerAction_ = new QAction("&Fidget Spinner…", this);
		generateFidgetSpinnerAction_->setEnabled(false);
		connect(generateFidgetSpinnerAction_, &QAction::triggered, this, [this] {
			showGeneratorOverlay(QStringLiteral("fidget-spinner"));
		});

		generateMathTilesAction_ = new QAction("&Math Tiles…", this);
		generateMathTilesAction_->setEnabled(false);
		connect(generateMathTilesAction_, &QAction::triggered, this, [this] {
			showGeneratorOverlay(QStringLiteral("math-tiles"));
		});

		generateBoardGameAction_ = new QAction("Board &Game Kit…", this);
		generateBoardGameAction_->setEnabled(false);
		connect(generateBoardGameAction_, &QAction::triggered, this, [this] {
			showGeneratorOverlay(QStringLiteral("board-game"));
		});

		generatePcbPrototypeAction_ = new QAction("Text to Full Working Circuit…", this);
		connect(generatePcbPrototypeAction_, &QAction::triggered, this, [this] {
			bool ok = false;
			const QString prompt = QInputDialog::getMultiLineText(
				this,
				QStringLiteral("Text to Full Working Circuit"),
				QStringLiteral("Describe function, board size, layers, voltage, connectors, and prototype goals:"),
				QStringLiteral("Motor controller dev board\nWidth: 80mm\nHeight: 60mm\n2 layer\nUSB-C\nFast prototype\nHigh current"),
				&ok);
			if (!ok || prompt.trimmed().isEmpty())
				return;

			// Ensure the canvas is ready before the modal dialog fires its signal
			createSchematicDock();

			laserapp::PcbVisualPlannerDialog planner(this, prompt);
			connect(&planner, &laserapp::PcbVisualPlannerDialog::plannerBoardExported,
			        this, [this](const laserapp::PcbDesignSpec &spec,
			                     const QHash<QString, QPointF> &positions) {
				if (!livePcbBoard_ || !pcbLayoutCanvas_)
					return;
				livePcbBoard_->components.clear();
				livePcbBoard_->nets.clear();
				livePcbBoard_->traces.clear();
				livePcbBoard_->vias.clear();
				livePcbBoard_->allPads.clear();
				livePcbBoard_->width = spec.boardWidthMm;
				livePcbBoard_->height = spec.boardHeightMm;
				livePcbBoard_->layerCount = spec.layerCount;
				livePcbBoard_->rules = spec.rules;

				// Build node → netName look-up (key = "REF.pin")
				QHash<QString, QString> nodeToNet;
				for (const auto &net : spec.nets)
					for (const auto &node : net.nodes)
						nodeToNet.insert(node.trimmed(), net.name);

				// Convert each spec component to a routable PcbPlacedComponent
				constexpr double kScale = 3.0; // scene units per board mm
				for (const auto &comp : spec.components) {
					laserapp::PcbPlacedComponent pcbComp;
					pcbComp.reference = comp.reference;
					pcbComp.value = comp.value;
					pcbComp.footprint = comp.footprint;
					const QPointF scenePos = positions.value(
						comp.reference,
						QPointF(10.0 + livePcbBoard_->components.size() * 15.0, 10.0) * kScale);
					pcbComp.position = scenePos / kScale;

					// Assign pads from node-to-net map
					for (auto it = nodeToNet.cbegin(); it != nodeToNet.cend(); ++it) {
						const int dot = it.key().indexOf(QLatin1Char('.'));
						if (dot <= 0 || it.key().left(dot) != comp.reference)
							continue;
						laserapp::PcbPad pad;
						pad.id = livePcbBoard_->allPads.size();
						pad.componentRef = comp.reference;
						pad.pinName = it.key().mid(dot + 1);
						pad.netName = it.value();
						pad.position = pcbComp.position
						    + QPointF(pcbComp.pads.size() * 2.54, 0.0);
						pcbComp.pads.append(pad);
						livePcbBoard_->allPads.append(pad);
					}
					livePcbBoard_->components.append(std::move(pcbComp));
				}

				// Transfer net metadata
				for (const auto &net : spec.nets) {
					laserapp::PcbNet pcbNet;
					pcbNet.name = net.name;
					pcbNet.nodes = net.nodes;
					livePcbBoard_->nets.append(std::move(pcbNet));
				}

				pcbLayoutCanvas_->setBoard(livePcbBoard_);
				pcbLayoutCanvas_->refreshAll();
				statusBar()->showMessage(
					tr("PCB board loaded from Visual Planner: %1 component(s), %2 net(s)")
					    .arg(spec.components.size()).arg(spec.nets.size()), 4000);
			});
			planner.exec();

			// Bring the engineering dock into view after planning
			if (schematicDock_) {
				schematicDock_->show();
				schematicDock_->raise();
				if (toggleSchematicDockAction_)
					toggleSchematicDockAction_->setChecked(true);
			}
		});

		createBlueprintAction_ = new QAction("&Create Blueprint…", this);
		connect(createBlueprintAction_, &QAction::triggered, this, [this] {
			showGeneratorOverlay(QStringLiteral("blueprint"));
		});

#ifdef LASERAPP_USE_QT_QML
		jsGeneratorAction_ = new QAction(tr("Script Generator…"), this);
		connect(jsGeneratorAction_, &QAction::triggered,
		        this, &MainWindow::onJsGenerator);
#endif

		toggleRuidaEmulatorAction_ = new QAction("Ruida &Emulator Server", this);
		toggleRuidaEmulatorAction_->setCheckable(true);
		toggleRuidaEmulatorAction_->setChecked(false);
		toggleRuidaEmulatorAction_->setToolTip("Start/stop the Ruida protocol emulation server (UDP 50200) to receive jobs from LightBurn/RDWorks");
		connect(toggleRuidaEmulatorAction_, &QAction::toggled, this, [this](bool on) {
			toggleRuidaEmulator(on);
		});

		rotarySetupWizardAction_ = new QAction("&Rotary Setup Wizard…", this);

		connect(rotarySetupWizardAction_, &QAction::triggered, this, [this] {

			showRotarySetupWizard();

		});



		grblSettingsViewerAction_ = new QAction("View GRBL &Settings ($$)…", this);

		connect(grblSettingsViewerAction_, &QAction::triggered, this, [this] {

			showGrblSettingsViewer();

		});



		unitsMmAction_ = new QAction("&Millimeters", this);

		unitsMmAction_->setCheckable(true);

		unitsInAction_ = new QAction("&Inches", this);

		unitsInAction_->setCheckable(true);

		auto *unitsGroup = new QActionGroup(this);

		unitsGroup->setExclusive(true);

		unitsGroup->addAction(unitsMmAction_);

		unitsGroup->addAction(unitsInAction_);

		connect(unitsMmAction_, &QAction::triggered, this, [this] {

			setDocumentUnits(DocumentUnits::Millimeters);

		});

		connect(unitsInAction_, &QAction::triggered, this, [this] {

			setDocumentUnits(DocumentUnits::Inches);

		});



		textOnPathAction_ = new QAction("Text on &Path", this);

		textOnPathAction_->setEnabled(false);

		connect(textOnPathAction_, &QAction::triggered, this, [this] {

			textOnPath();

		});



		textToOutlineAction_ = new QAction("Text to &Outline", this);

		textToOutlineAction_->setEnabled(false);

		connect(textToOutlineAction_, &QAction::triggered, this, [this] {

			textToOutline();

		});



		variableTextAction_ = new QAction("&Variable Text…", this);

		variableTextAction_->setEnabled(false);

		connect(variableTextAction_, &QAction::triggered, this, [this] {

			editVariableTextForSelection();

		});



		dataMergeCsvAction_ = new QAction("Data Merge (&CSV)…", this);

		dataMergeCsvAction_->setEnabled(false);

		connect(dataMergeCsvAction_, &QAction::triggered, this, [this] {

			dataMergeCsv();

		});



		weldJoinAction_ = new QAction("&Weld: Join Endpoints…", this);

		weldJoinAction_->setToolTip("Join open path endpoints to make continuous cuts");

		weldJoinAction_->setEnabled(false);

		connect(weldJoinAction_, &QAction::triggered, this, [this] {

			weldJoinSelection();

		});



		weldCloseOpenPathsAction_ = new QAction("Weld: &Close Open Paths…", this);

		weldCloseOpenPathsAction_->setToolTip("Close selected open paths into loops (when possible)");

		weldCloseOpenPathsAction_->setEnabled(false);

		connect(weldCloseOpenPathsAction_, &QAction::triggered, this, [this] {

			weldCloseOpenPathsSelection();

		});



		weldUnionCloseGapsAction_ = new QAction("Weld: &Union (Close Small Gaps)…", this);

		weldUnionCloseGapsAction_->setToolTip("Union paths and close tiny gaps before cutting");

		weldUnionCloseGapsAction_->setEnabled(false);

		connect(weldUnionCloseGapsAction_, &QAction::triggered, this, [this] {

			weldUnionCloseGaps();

		});



		weldMergeOverlapsAction_ = new QAction("Weld: Merge &Overlaps", this);

		weldMergeOverlapsAction_->setToolTip("Merge overlapping paths while preserving style/layers");

		weldMergeOverlapsAction_->setEnabled(false);

		connect(weldMergeOverlapsAction_, &QAction::triggered, this, [this] {

			weldMergeOverlapsSelection();

		});



		resizeSelectionAction_ = new QAction("Resize &Selection…", this);

		resizeSelectionAction_->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_R));

		connect(resizeSelectionAction_, &QAction::triggered, this, [this] {

			resizeSelection();

		});



		rotateSelectionAction_ = new QAction("&Rotate Selection…", this);

		rotateSelectionAction_->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_R));

		connect(rotateSelectionAction_, &QAction::triggered, this, [this] {

			rotateSelection();

		});



		rotate90CwAction_ = new QAction("Rotate 90° &CW", this);

		rotate90CwAction_->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_BracketRight));

		connect(rotate90CwAction_, &QAction::triggered, this, [this] {

			rotateSelectionByDegrees(90.0, "Rotate 90 CW");

		});



		rotate90CcwAction_ = new QAction("Rotate 90° C&CW", this);

		rotate90CcwAction_->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_BracketLeft));

		connect(rotate90CcwAction_, &QAction::triggered, this, [this] {

			rotateSelectionByDegrees(-90.0, "Rotate 90 CCW");

		});



		flipHorizontalAction_ = new QAction("Flip &Horizontal", this);

		flipHorizontalAction_->setIcon(makeFlipIcon(true, palette().color(QPalette::Highlight), palette().color(QPalette::Text)));

		flipHorizontalAction_->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_H));

		connect(flipHorizontalAction_, &QAction::triggered, this, [this] {

			flipSelection(true, "Flip Horizontal");

		});



		flipVerticalAction_ = new QAction("Flip &Vertical", this);

		flipVerticalAction_->setIcon(makeFlipIcon(false, palette().color(QPalette::Highlight), palette().color(QPalette::Text)));

		flipVerticalAction_->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_V));

		connect(flipVerticalAction_, &QAction::triggered, this, [this] {

			flipSelection(false, "Flip Vertical");

		});



		resizeDocumentAction_ = new QAction("Resize &Document…", this);

		connect(resizeDocumentAction_, &QAction::triggered, this, [this] {

			resizeDocument();

		});



		arrayCopyAction_ = new QAction("Array/Grid &Copy…", this);

		arrayCopyAction_->setEnabled(false);

		arrayCopyAction_->setToolTip("Duplicate selection in a grid or circular pattern");

		connect(arrayCopyAction_, &QAction::triggered, this, [this] {

			createTestGridSelection();

		});



		snapAction_ = new QAction("&Snap To Grid", this);

		snapAction_->setIcon(makeSnapGridIcon(palette().color(QPalette::Highlight), palette().color(QPalette::WindowText)));

		snapAction_->setCheckable(true);

		{
			QSettings snapSettings;
			snapAction_->setChecked(snapSettings.value("view/snapToGrid", true).toBool());
		}

		snapAction_->setToolTip("Snap to grid intersections (Alt: disable snapping; Shift: avoid point-to-point; Ctrl: grid-only)");

		connect(snapAction_, &QAction::toggled, this, [this](bool checked) {

			snapEnabled_ = checked;

			preview_->setSnapEnabled(snapEnabled_);

			{ QSettings s; s.setValue("view/snapToGrid", checked); }

#ifdef QT_DEBUG
			qDebug() << "[SnapChip] Grid snap toggled:" << checked

					 << "snapEnabled_=" << snapEnabled_

					 << "gridStep=" << preview_->gridStep();
#endif

			if (checked && snapToObjectsAction_) {

				QSignalBlocker b(snapToObjectsAction_);

				snapToObjectsAction_->setChecked(false);

				snapToObjectsEnabled_ = false;

				preview_->setSnapToObjectsEnabled(false);

			}

			updateSnapGridStatus();

		});



		snapToObjectsAction_ = new QAction("Snap To &Objects", this);

		snapToObjectsAction_->setIcon(makeSnapGridIcon(palette().color(QPalette::Highlight), palette().color(QPalette::WindowText)));

		snapToObjectsAction_->setCheckable(true);

		snapToObjectsAction_->setChecked(false);

		snapToObjectsAction_->setToolTip("Snap to other shapes (Alt: disable snapping; Shift: avoid point-to-point; Ctrl: grid-only)");

		connect(snapToObjectsAction_, &QAction::toggled, this, [this](bool checked) {

			snapToObjectsEnabled_ = checked;

			preview_->setSnapToObjectsEnabled(snapToObjectsEnabled_);

			if (checked && snapAction_) {

				QSignalBlocker b(snapAction_);

				snapAction_->setChecked(false);

				snapEnabled_ = false;

				preview_->setSnapEnabled(false);

			}

			updateSnapGridStatus();

		});



		snapDistanceAction_ = new QAction("Snap &Distance…", this);

		connect(snapDistanceAction_, &QAction::triggered, this, [this] {

			bool ok = false;

			const double v = QInputDialog::getDouble(

				this,

				"Snap Distance",

				"Max snap distance (mm):",

				snapDistanceMm_,

				0.0,

				50.0,

				2,

				&ok);

			if (!ok) {

				return;

			}

			snapDistanceMm_ = v;

			preview_->setSnapDistanceMm(snapDistanceMm_);

			statusBar()->showMessage(QString("Snap distance set to %1 mm").arg(snapDistanceMm_, 0, 'f', 2), 5000);

		});



		snapDiagnosticsAction_ = new QAction("Snap &Diagnostics", this);

		snapDiagnosticsAction_->setCheckable(true);

		snapDiagnosticsAction_->setToolTip("Show an on-canvas overlay describing what snapping did (useful for debugging)");

		snapDiagnosticsAction_->setChecked(snapDiagnosticsEnabled_);

		connect(snapDiagnosticsAction_, &QAction::toggled, this, [this](bool on) {

			snapDiagnosticsEnabled_ = on;

			if (preview_) preview_->setSnapDiagnosticsEnabled(on);

			QSettings s("AxisGlam", "AxisGlam");

			s.setValue("view/snapDiagnostics", on);

			if (on && statusBar()) {

				statusBar()->showMessage("Snap modifiers: Alt=no snap, Shift=no point-snap, Ctrl=grid-only", 6000);

			}

		});



		showGridAction_ = new QAction("Show &Grid", this);

		showGridAction_->setCheckable(true);

		showGridAction_->setChecked(initialGridVisible_);

		showGridAction_->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_G));

		connect(showGridAction_, &QAction::toggled, this, [this](bool checked) {

			if (preview_) {

				preview_->setGridEnabled(checked);

			}

			QSettings s("AxisGlam", "AxisGlam");

			s.setValue("view/gridVisible", checked);

		});



		showRulersAction_ = new QAction("Show &Rulers", this);

		showRulersAction_->setCheckable(true);

		showRulersAction_->setChecked(initialRulersVisible_);

		showRulersAction_->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_R));

		connect(showRulersAction_, &QAction::toggled, this, [this](bool checked) {

			if (hRuler_) hRuler_->setVisible(checked);

			if (vRuler_) vRuler_->setVisible(checked);

			QSettings s("AxisGlam", "AxisGlam");

			s.setValue("view/rulersVisible", checked);

		});



		showGuidesAction_ = new QAction("Show &Guides", this);

		showGuidesAction_->setCheckable(true);

		showGuidesAction_->setChecked(initialGuidesEnabled_);

		connect(showGuidesAction_, &QAction::toggled, this, [this](bool checked) {

			if (preview_) preview_->setGuidesEnabled(checked);

			QSettings s("AxisGlam", "AxisGlam");

			s.setValue("view/guidesEnabled", checked);

		});



		clearGuidesAction_ = new QAction("Clear &Guides", this);

		connect(clearGuidesAction_, &QAction::triggered, this, [this] {

			if (preview_) preview_->clearGuides();

		});



		gridSettingsAction_ = new QAction("Grid &Settings…", this);

		connect(gridSettingsAction_, &QAction::triggered, this, [this] {

			if (!preview_) return;

			QDialog dlg(this);
			dlg.setWindowTitle(QStringLiteral("Grid Settings"));
			dlg.setMinimumWidth(320);
			auto *lay = new QFormLayout(&dlg);

			// Grid spacing
			auto *stepSpin = new QDoubleSpinBox;
			stepSpin->setRange(0.1, 100.0);
			stepSpin->setSuffix(QStringLiteral(" mm"));
			stepSpin->setDecimals(1);
			stepSpin->setValue(preview_->gridStep());
			lay->addRow(QStringLiteral("Spacing:"), stepSpin);

			// Grid style
			auto *styleCb = new QComboBox;
			styleCb->addItem(QStringLiteral("Lines"));
			styleCb->addItem(QStringLiteral("Dots"));
			styleCb->addItem(QStringLiteral("Crosses"));
			styleCb->setCurrentIndex(preview_->gridStyle());
			lay->addRow(QStringLiteral("Style:"), styleCb);

			// Grid opacity
			auto *opacSpin = new QSpinBox;
			opacSpin->setRange(5, 100);
			opacSpin->setSuffix(QStringLiteral("%"));
			opacSpin->setValue(preview_->gridOpacity());
			lay->addRow(QStringLiteral("Opacity:"), opacSpin);

			// Glow intensity
			auto *glowSpin = new QSpinBox;
			glowSpin->setRange(0, 30);
			glowSpin->setValue(preview_->gridGlowIntensity());
			lay->addRow(QStringLiteral("Glow:"), glowSpin);

			// Color
			auto *colorBtn = new QPushButton;
			QColor currentColor = preview_->gridColor();
			colorBtn->setStyleSheet(QStringLiteral("background:%1; border:1px solid #555; min-height:24px;").arg(currentColor.name()));
			connect(colorBtn, &QPushButton::clicked, &dlg, [&currentColor, colorBtn]() {
				QColor c = QColorDialog::getColor(currentColor, colorBtn, QStringLiteral("Grid Color"));
				if (c.isValid()) {
					currentColor = c;
					colorBtn->setStyleSheet(QStringLiteral("background:%1; border:1px solid #555; min-height:24px;").arg(c.name()));
				}
			});
			lay->addRow(QStringLiteral("Color:"), colorBtn);

			auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
			connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
			connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
			lay->addRow(buttons);

			if (dlg.exec() == QDialog::Accepted) {
				preview_->setGridStep(stepSpin->value());
				preview_->setGridStyle(styleCb->currentIndex());
				preview_->setGridOpacity(opacSpin->value());
				preview_->setGridGlowIntensity(glowSpin->value());
				preview_->setGridColor(currentColor);
				preview_->viewport()->update();

				QSettings s;
				s.setValue(QStringLiteral("view/gridStepMm"), stepSpin->value());
				s.setValue(QStringLiteral("view/gridStyle"), styleCb->currentIndex());
				s.setValue(QStringLiteral("view/gridOpacity"), opacSpin->value());
				s.setValue(QStringLiteral("view/gridGlowIntensity"), glowSpin->value());
				s.setValue(QStringLiteral("view/gridColor"), currentColor.name(QColor::HexArgb));
			}

		});



		toggleCrossTabViewerPaneAction_ = new QAction("Cross-Tab Viewer &Pane", this);

		toggleCrossTabViewerPaneAction_->setCheckable(true);

		toggleCrossTabViewerPaneAction_->setChecked(false);

		toggleCrossTabViewerPaneAction_->setToolTip("Scaffold pane for linking and jumping between paired 2D and 3D tabs");

		connect(toggleCrossTabViewerPaneAction_, &QAction::toggled, this, [this](bool on) {

			toggleCrossTabViewerPane(on);

		});



		this->preferencesAction_ = new QAction("&Preferences…", this);

		this->preferencesAction_->setShortcut(QKeySequence("Ctrl+,"));

		connect(this->preferencesAction_, &QAction::triggered, this, [this]() {

			QSettings s("AxisGlam", "AxisGlam");

			const bool startupDefaultNew = s.value("Startup/defaultNewDocument", false).toBool();
			const bool showDiscoveredPanelOnStartup = !isDiscoveredMachinesCompartmentSuppressed();
			const bool autoAlignEnabled = automaticPartAlignmentEnabled();
			const QString preferredAlignCameraId = preferredAutomaticPartAlignmentCamera();

			const bool fullPixmapOnDemand = s.value("ui/fullPixmapOnDemand", true).toBool();



			QDialog dlg(this);

			dlg.setWindowTitle("Preferences");

			dlg.setMinimumWidth(460);

			auto *layout = new QVBoxLayout(&dlg);

			layout->setContentsMargins(12, 12, 12, 12);

			layout->setSpacing(12);



			auto *startupGroup = new QGroupBox("Startup", &dlg);

			auto *startupLayout = new QVBoxLayout(startupGroup);

			auto *startupNewDocCheck = new QCheckBox("Start with a new blank document (skip Start Screen)", startupGroup);

			startupNewDocCheck->setChecked(startupDefaultNew);

			startupLayout->addWidget(startupNewDocCheck);

			auto *showDiscoveredPanelCheck = new QCheckBox("Show discovered panel on startup", startupGroup);

			showDiscoveredPanelCheck->setChecked(showDiscoveredPanelOnStartup);

			startupLayout->addWidget(showDiscoveredPanelCheck);

			layout->addWidget(startupGroup);



			auto *alignmentGroup = new QGroupBox("Automatic Alignment", &dlg);

			auto *alignmentLayout = new QVBoxLayout(alignmentGroup);

			auto *autoAlignCheck = new QCheckBox("Auto-align jobs from a registered camera when framing or sending", alignmentGroup);

			autoAlignCheck->setChecked(autoAlignEnabled);

			alignmentLayout->addWidget(autoAlignCheck);

			auto *preferredCameraLabel = new QLabel("Preferred alignment camera", alignmentGroup);

			alignmentLayout->addWidget(preferredCameraLabel);

			auto *preferredCameraCombo = new QComboBox(alignmentGroup);

			preferredCameraCombo->addItem("Auto choose best registered camera", QString());

			if (cameraManager_) {
				for (auto *source : cameraManager_->allSources()) {
					if (!source) {
						continue;
					}
					const auto info = source->info();
					QString roleLabel;
					switch (info.role) {
					case laserapp::CameraRole::Alignment:
						roleLabel = QStringLiteral("Alignment");
						break;
					case laserapp::CameraRole::Overview:
						roleLabel = QStringLiteral("Overview");
						break;
					case laserapp::CameraRole::CloseUp:
						roleLabel = QStringLiteral("Close-up");
						break;
					case laserapp::CameraRole::Auxiliary:
						roleLabel = QStringLiteral("Auxiliary");
						break;
					}
					preferredCameraCombo->addItem(QStringLiteral("%1 (%2)").arg(info.displayName, roleLabel), info.id);
				}
			}
			if (!preferredAlignCameraId.isEmpty() && preferredCameraCombo->findData(preferredAlignCameraId) < 0) {
				preferredCameraCombo->addItem(QStringLiteral("%1 (saved)").arg(preferredAlignCameraId), preferredAlignCameraId);
			}
			preferredCameraCombo->setCurrentIndex(std::max(0, preferredCameraCombo->findData(preferredAlignCameraId)));
			preferredCameraCombo->setEnabled(autoAlignCheck->isChecked());
			preferredCameraLabel->setEnabled(autoAlignCheck->isChecked());
			QObject::connect(autoAlignCheck, &QCheckBox::toggled, preferredCameraCombo, &QWidget::setEnabled);
			QObject::connect(autoAlignCheck, &QCheckBox::toggled, preferredCameraLabel, &QWidget::setEnabled);

			alignmentLayout->addWidget(preferredCameraCombo);

			layout->addWidget(alignmentGroup);



			auto *imgGroup = new QGroupBox("Images", &dlg);

			auto *imgLayout = new QVBoxLayout(imgGroup);

			auto *fullPixmapCheck = new QCheckBox("Full-pixmap on-demand (create full image only on double-click)", imgGroup);

			fullPixmapCheck->setChecked(fullPixmapOnDemand);

			imgLayout->addWidget(fullPixmapCheck);

			layout->addWidget(imgGroup);



			layout->addStretch(1);

			auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);

			layout->addWidget(buttons);

			connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);

			connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);



			if (dlg.exec() != QDialog::Accepted) {

				return;

			}



			s.setValue("Startup/defaultNewDocument", startupNewDocCheck->isChecked());

			setDiscoveredMachinesCompartmentSuppressed(!showDiscoveredPanelCheck->isChecked());
			setAutomaticPartAlignmentEnabled(autoAlignCheck->isChecked());
			setPreferredAutomaticPartAlignmentCamera(preferredCameraCombo->currentData().toString());

			s.setValue("ui/fullPixmapOnDemand", fullPixmapCheck->isChecked());



			if (defaultNewDocOnStartupAction_) {

				QSignalBlocker b(defaultNewDocOnStartupAction_);

				defaultNewDocOnStartupAction_->setChecked(startupNewDocCheck->isChecked());

			}

			if (preview_) {

				preview_->setFullPixmapOnDemand(fullPixmapCheck->isChecked());

			}

			clearAutomaticPartAlignment();
			updateAutomaticPartAlignmentStatusChip();

			statusBar()->showMessage("Preferences updated", 2000);

		});



		showKerfPreviewAction_ = new QAction("Show &Kerf Preview", this);

		showKerfPreviewAction_->setCheckable(true);

		showKerfPreviewAction_->setChecked(initialKerfPreview_);

		connect(showKerfPreviewAction_, &QAction::toggled, this, [this](bool checked) {

			if (preview_) {

				preview_->setKerfPreviewEnabled(checked);

			}

			QSettings s("AxisGlam", "AxisGlam");

			s.setValue("view/kerfPreview", checked);

		});



		showPathOrderAction_ = new QAction("Show Path &Order", this);

		showPathOrderAction_->setCheckable(true);

		showPathOrderAction_->setChecked(initialPathOrderVisible_);

		connect(showPathOrderAction_, &QAction::toggled, this, [this](bool checked) {

			if (preview_) {

				preview_->setPathOrderVisible(checked);

			}

			QSettings s("AxisGlam", "AxisGlam");

			s.setValue("view/pathOrderVisible", checked);

		});

	lighterCanvasAction_ = new QAction("&Lighter Canvas Background", this);

	lighterCanvasAction_->setCheckable(true);

	QSettings s2("AxisGlam", "AxisGlam");

	bool initialLightCanvas = s2.value("view/canvasBackgroundLight", false).toBool();

	lighterCanvasAction_->setChecked(initialLightCanvas);

	if (preview_) {

		preview_->setCanvasBackgroundLight(initialLightCanvas);

	}

	connect(lighterCanvasAction_, &QAction::toggled, this, [this](bool checked) {

		if (preview_) {

			preview_->setCanvasBackgroundLight(checked);

		}

		QSettings s("AxisGlam", "AxisGlam");

		s.setValue("view/canvasBackgroundLight", checked);

	});
		// UI toggle actions (menus are wired in createMenus()).

		toggle3dViewAction_ = new QAction("&3D View", this);

		toggle3dViewAction_->setCheckable(true);

		toggle3dViewAction_->setChecked(false);

		connect(toggle3dViewAction_, &QAction::toggled, this, [this](bool on) {

			if (on) {
				auto &lm = LicenseManager::instance();
				if (lm.licenseType() != LicenseManager::LicenseType::Professional
					&& lm.licenseType() != LicenseManager::LicenseType::Enterprise) {
					QMessageBox::information(this, QStringLiteral("Pro License Required"),
						QStringLiteral("3D design features require a Pro ($150) or Enterprise ($299) license.\n\n"
						               "Visit https://axisglam.com/buy to upgrade."));
					toggle3dViewAction_->blockSignals(true);
					toggle3dViewAction_->setChecked(false);
					toggle3dViewAction_->blockSignals(false);
					return;
				}
			}

			if (!centralStack_ || !preview_ || !glMainContainer_ || !canvasContainer_) return;
			QWidget *targetHost = on ? glMainContainer_ : canvasContainer_;

			if (on) {

				updateMain3DViewFrom2D();

			}

			centralStack_->setCurrentWidget(targetHost);

			auto migrateOverlay = [targetHost](QWidget *overlay) {
				if (!overlay || !targetHost) return;
				const QPoint lastPos = overlay->pos();
				if (overlay->parentWidget() != targetHost) {
					overlay->setParent(targetHost);
					overlay->move(lastPos);
				}
				overlay->show();
				overlay->raise();
			};

			migrateOverlay(projectTabsOverlay_);
			migrateOverlay(layerPaletteOverlay_);

			if (main3dControlsDock_) {

				main3dControlsDock_->setVisible(false);

			}

			if (toggle3dControlsDockAction_) {

				QSignalBlocker b(toggle3dControlsDockAction_);

				toggle3dControlsDockAction_->setChecked(false);

			}

			ensurePanelsVisible();

			updateSelectionToolbarVisibility();

		});



		showExternalPreviewsAction_ = new QAction("Show External Previews", this);

		showExternalPreviewsAction_->setCheckable(true);

		showExternalPreviewsAction_->setChecked(initialExternalPreviewsVisible_);

		connect(showExternalPreviewsAction_, &QAction::toggled, this, [this](bool on) {

			if (preview_) preview_->setExternalPreviewsVisible(on);

			QSettings s("AxisGlam", "AxisGlam");

			s.setValue("view/externalPreviewsVisible", on);

		});



		clearExternalPreviewsAction_ = new QAction("Clear External Previews", this);

		clearExternalPreviewsAction_->setShortcut(QKeySequence("Ctrl+Shift+E"));

		clearExternalPreviewsAction_->setToolTip("Remove all external previews from the view");

		connect(clearExternalPreviewsAction_, &QAction::triggered, this, [this]() {

			if (preview_) {

				preview_->clearAllExternalPreviews();

				statusBar()->showMessage("Cleared external previews", 1500);

			}

		});



		toggleToolsBarAction_ = new QAction("Show &Tools", this);

		toggleToolsBarAction_->setCheckable(true);

		toggleToolsBarAction_->setChecked(true);



		toggleOperationsDockAction_ = new QAction("Show &Cuts && Layers", this);

		toggleOperationsDockAction_->setCheckable(true);

		toggleOperationsDockAction_->setChecked(true);



		toggleMaterialsDockAction_ = new QAction("Show &Materials", this);

		toggleMaterialsDockAction_->setCheckable(true);

		toggleMaterialsDockAction_->setChecked(false);  // Materials now in compartment, not dock



		togglePropertiesDockAction_ = new QAction("Show &Properties (when selected)", this);

		togglePropertiesDockAction_->setCheckable(true);

		togglePropertiesDockAction_->setChecked(false);

		togglePropertiesDockAction_->setEnabled(false);  // Disabled - properties now in toolbar

		togglePropertiesDockAction_->setVisible(false);

		connect(togglePropertiesDockAction_, &QAction::toggled, this, [this](bool enabled) {

			// Disabled - properties now in selection toolbar

		});



		toggleGrblConnectionDockAction_ = new QAction("Show Machine Control &Connection", this);

		toggleGrblConnectionDockAction_->setCheckable(true);

		toggleGrblConnectionDockAction_->setChecked(false);

		toggleGrblMovementDockAction_ = new QAction("Show Machine Control &Commands", this);

		toggleGrblMovementDockAction_->setCheckable(true);

		toggleGrblMovementDockAction_->setChecked(false);

		toggleGrblQueueDockAction_ = new QAction("Show Machine Control &Queue", this);

		toggleGrblQueueDockAction_->setCheckable(true);

		toggleGrblQueueDockAction_->setChecked(false);

		toggleGrblConsoleDockAction_ = new QAction("Show Machine Control C&onsole", this);

		toggleGrblConsoleDockAction_->setCheckable(true);

		toggleGrblConsoleDockAction_->setChecked(false);



		toggleCameraDockAction_ = new QAction("Show &Camera", this);

		toggleCameraDockAction_->setCheckable(true);

		toggleCameraDockAction_->setChecked(false);



		toggle3dControlsDockAction_ = new QAction("Show &3D Controls", this);

		toggle3dControlsDockAction_->setCheckable(true);

		toggle3dControlsDockAction_->setChecked(false);



		toggleShapeLibraryDockAction_ = new QAction("Show Shape &Library", this);

		toggleShapeLibraryDockAction_->setCheckable(true);

		toggleShapeLibraryDockAction_->setChecked(false);

		toggleSchematicDockAction_ = new QAction(tr("Show &Circuit Designer"), this);
		toggleSchematicDockAction_->setCheckable(true);
		toggleSchematicDockAction_->setChecked(false);
		toggleSchematicDockAction_->setToolTip(tr("Open the Schematic Capture & PCB Layout designer"));
		connect(toggleSchematicDockAction_, &QAction::toggled, this, [this](bool visible) {
			createSchematicDock();
			if (schematicDock_) {
				schematicDock_->setVisible(visible);
				if (visible) schematicDock_->raise();
			}
		});

		toggleAssetLibraryDockAction_ = new QAction("Show Asset Library", this);

		toggleAssetLibraryDockAction_->setCheckable(true);

		toggleAssetLibraryDockAction_->setChecked(false);

		toggleAuxiliaryDockAction_ = new QAction("Show Au&xiliary I/O", this);
		toggleAuxiliaryDockAction_->setCheckable(true);
		toggleAuxiliaryDockAction_->setChecked(false);
		connect(toggleAuxiliaryDockAction_, &QAction::toggled, this, [this](bool visible) {
			if (auxiliaryCompartment_) {
				auxiliaryCompartment_->setVisible(visible);
				if (visible) auxiliaryCompartment_->raise();
			}
			if (compartmentManager_ && visible) {
				compartmentManager_->raiseCompartment(QStringLiteral("AuxiliaryIO"));
			}
		});


		resetPanelsLayoutAction_ = new QAction("Reset Panel Layout", this);

		resetPanelsLayoutAction_->setToolTip("Restore default panel layout and sizes");

		connect(resetPanelsLayoutAction_, &QAction::triggered, this, [this]() {

			clearWindowStateInSettings(false, true);

			applyDefaultDockLayout();

			statusBar()->showMessage(QStringLiteral("Panel layout reset"), 1500);

		});

	}


void MainWindow::createMenus() {

		if (!menuBar()) {

			return;

		}

		menuBar()->clear();

		recentFilesMenu_ = nullptr;

	// ----------------------------------------------------------------
	// The visible application menu is the burger MenuCompartment,
	// populated in mainwindow_compartments.cpp.
	// The QMenuBar below is hidden; it exists only so that:
	//   (a) recentFilesMenu_ has a parent QMenu object
	//   (b) keyboard shortcuts on QActions remain active
	// ----------------------------------------------------------------

	// Recent-files sub-menu (used by the compartment menu and updateRecentFilesMenu())
	auto *fileMenu = menuBar()->addMenu(QStringLiteral("&File"));
	recentFilesMenu_ = fileMenu->addMenu(QStringLiteral("Open &Recent"));
	connect(recentFilesMenu_, &QMenu::aboutToShow, this, [this]() {
		updateRecentFilesMenu();
	});

	// License Activation action (discovered via findChild in compartment code)
	auto *licenseAction = new QAction(QStringLiteral("&License Activation..."), this);
	licenseAction->setObjectName(QStringLiteral("licenseAction"));
	connect(licenseAction, &QAction::triggered, this, [this]() {
		auto *dlg = new LicenseDialog(this);
		dlg->setAttribute(Qt::WA_DeleteOnClose);
		dlg->show();
	});

	// Hide menu bar -- the burger MenuCompartment is the sole visible menu
	menuBar()->setVisible(false);
	menuBar()->setMaximumHeight(0);

	// Ensure all shortcut-bearing actions remain active
	// (QActions need to be added to a visible widget for shortcuts to fire)
	const QList<QAction*> shortcutActions = {
		newAction_, newFromTemplateAction_, openAction_, saveAction_, saveAsAction_,
		undoAction_, redoAction_, copyAction_, pasteAction_,
		deleteSelectionAction_, groupAction_, ungroupAction_,
		preferencesAction_,
		resizeSelectionAction_, rotateSelectionAction_,
		rotate90CwAction_, rotate90CcwAction_,
		flipHorizontalAction_, flipVerticalAction_,
		bringForwardAction_, sendBackwardAction_,
		bringToFrontAction_, sendToBackAction_,
		zoomInAction_, zoomOutAction_,
		frameSelectionAction_, frameAllAction_, frameOutlineAction_,
		printDesignAction_,
		exitAction_, keyboardShortcutsAction_
	};
	for (auto *act : shortcutActions) {
		if (act && !actions().contains(act)) {
			addAction(act);
		}
	}

	loadSavedShortcuts();

	}

void MainWindow::loadSavedShortcuts()
{
	// Curated shortcut entries — id → QAction*
	const QList<QPair<QString, QAction *>> managed = {
		{"file/new",             newAction_},
		{"file/newFromTemplate", newFromTemplateAction_},
		{"file/open",            openAction_},
		{"file/save",            saveAction_},
		{"file/saveAs",          saveAsAction_},
		{"file/exportSvg",       exportSvgAction_},
		{"file/exportGcode",     exportGcodeAction_},
		{"edit/undo",            undoAction_},
		{"edit/redo",            redoAction_},
		{"edit/copy",            copyAction_},
		{"edit/paste",           pasteAction_},
		{"edit/delete",          deleteSelectionAction_},
		{"edit/group",           groupAction_},
		{"edit/ungroup",         ungroupAction_},
		{"align/left",           alignLeftAction_},
		{"align/hcenter",        alignHCenterAction_},
		{"align/right",          alignRightAction_},
		{"align/top",            alignTopAction_},
		{"align/vcenter",        alignVCenterAction_},
		{"align/bottom",         alignBottomAction_},
		{"view/grid",            showGridAction_},
		{"view/rulers",          showRulersAction_},
		{"view/zoomIn",          zoomInAction_},
		{"view/zoomOut",         zoomOutAction_},
		{"help/keyboardShortcuts", keyboardShortcutsAction_},
	};

	QSettings s("AxisGlam", "AxisGlam");
	s.beginGroup("shortcuts");
	for (const auto &[id, action] : managed) {
		if (!action) continue;
		if (s.contains(id)) {
			const QString saved = s.value(id).toString();
			action->setShortcut(QKeySequence(saved));
		}
	}
	s.endGroup();
}

void MainWindow::showKeyboardShortcutsEditor()
{
	struct Entry {
		QString category;
		QString label;
		QString id;
		QAction *action = nullptr;
	};

	const QList<Entry> entries = {
		{"File",    "New",                      "file/new",             newAction_},
		{"File",    "New from Template",        "file/newFromTemplate", newFromTemplateAction_},
		{"File",    "Open",                     "file/open",            openAction_},
		{"File",    "Save",                     "file/save",            saveAction_},
		{"File",    "Save As",                  "file/saveAs",          saveAsAction_},
		{"File",    "Export SVG",               "file/exportSvg",       exportSvgAction_},
		{"File",    "Export G-code",            "file/exportGcode",     exportGcodeAction_},
		{"Edit",    "Undo",                     "edit/undo",            undoAction_},
		{"Edit",    "Redo",                     "edit/redo",            redoAction_},
		{"Edit",    "Copy",                     "edit/copy",            copyAction_},
		{"Edit",    "Paste",                    "edit/paste",           pasteAction_},
		{"Edit",    "Delete",                   "edit/delete",          deleteSelectionAction_},
		{"Edit",    "Group",                    "edit/group",           groupAction_},
		{"Edit",    "Ungroup",                  "edit/ungroup",         ungroupAction_},
		{"Align",   "Align Left",               "align/left",           alignLeftAction_},
		{"Align",   "Align Horizontal Center",  "align/hcenter",        alignHCenterAction_},
		{"Align",   "Align Right",              "align/right",          alignRightAction_},
		{"Align",   "Align Top",                "align/top",            alignTopAction_},
		{"Align",   "Align Vertical Center",    "align/vcenter",        alignVCenterAction_},
		{"Align",   "Align Bottom",             "align/bottom",         alignBottomAction_},
		{"View",    "Show Grid",                "view/grid",            showGridAction_},
		{"View",    "Show Rulers",              "view/rulers",          showRulersAction_},
		{"View",    "Zoom In",                  "view/zoomIn",          zoomInAction_},
		{"View",    "Zoom Out",                 "view/zoomOut",         zoomOutAction_},
		{"Help",    "Keyboard Shortcuts",       "help/keyboardShortcuts", keyboardShortcutsAction_},
	};

	QDialog dlg(this);
	dlg.setWindowTitle("Keyboard Shortcuts");
	dlg.resize(600, 480);

	auto *root = new QVBoxLayout(&dlg);

	// Two-column tree: Action | Shortcut
	auto *tree = new QTreeWidget;
	tree->setColumnCount(2);
	tree->setHeaderLabels({"Action", "Shortcut"});
	tree->header()->setSectionResizeMode(0, QHeaderView::Stretch);
	tree->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
	tree->setRootIsDecorated(true);
	tree->setAlternatingRowColors(true);

	// Build category parents
	QMap<QString, QTreeWidgetItem *> catItems;
	for (const auto &e : entries) {
		if (!catItems.contains(e.category)) {
			auto *cat = new QTreeWidgetItem(tree, QStringList{e.category});
			QFont f = cat->font(0);
			f.setBold(true);
			cat->setFont(0, f);
			catItems[e.category] = cat;
		}
		auto *item = new QTreeWidgetItem(catItems[e.category]);
		item->setText(0, e.label);
		item->setText(1, e.action ? e.action->shortcut().toString(QKeySequence::NativeText) : QString());
		item->setData(0, Qt::UserRole, e.id);
		item->setFlags(item->flags() | Qt::ItemIsEditable);
	}
	tree->expandAll();
	root->addWidget(tree, 1);

	// Shortcut editor row (shown when an action row is selected)
	auto *editRow = new QHBoxLayout;
	auto *seqEdit = new QKeySequenceEdit;
	auto *hintLabel = new QLabel("Press shortcut keys\u2026");
	hintLabel->setEnabled(false);
	auto *applyBtn = new QPushButton("Apply");
	auto *clearBtn = new QPushButton("Clear");
	editRow->addWidget(new QLabel("Shortcut:"));
	editRow->addWidget(seqEdit, 1);
	editRow->addWidget(hintLabel);
	editRow->addWidget(applyBtn);
	editRow->addWidget(clearBtn);
	root->addLayout(editRow);

	// Reset defaults + OK/Cancel
	auto *btnRow = new QHBoxLayout;
	auto *resetBtn = new QPushButton("Reset All to Defaults");
	auto *okBtn = new QPushButton("OK");
	auto *cancelBtn = new QPushButton("Cancel");
	okBtn->setDefault(true);
	btnRow->addWidget(resetBtn);
	btnRow->addStretch();
	btnRow->addWidget(cancelBtn);
	btnRow->addWidget(okBtn);
	root->addLayout(btnRow);

	// Update seqEdit when selection changes
	connect(tree, &QTreeWidget::currentItemChanged, [seqEdit, hintLabel](QTreeWidgetItem *current, QTreeWidgetItem *) {
		if (!current || current->data(0, Qt::UserRole).isNull()) {
			seqEdit->clear();
			hintLabel->setVisible(true);
			return;
		}
		seqEdit->setKeySequence(QKeySequence(current->text(1)));
		hintLabel->setVisible(seqEdit->keySequence().isEmpty());
	});
	connect(seqEdit, &QKeySequenceEdit::keySequenceChanged, [hintLabel](const QKeySequence &ks) {
		hintLabel->setVisible(ks.isEmpty());
	});

	connect(applyBtn, &QPushButton::clicked, [tree, seqEdit]() {
		auto *item = tree->currentItem();
		if (!item || item->data(0, Qt::UserRole).isNull()) return;
		item->setText(1, seqEdit->keySequence().toString(QKeySequence::NativeText));
	});

	connect(clearBtn, &QPushButton::clicked, [tree, seqEdit]() {
		auto *item = tree->currentItem();
		if (!item || item->data(0, Qt::UserRole).isNull()) return;
		seqEdit->clear();
		item->setText(1, QString());
	});

	connect(resetBtn, &QPushButton::clicked, &dlg, [&entries, tree]() {
		// Collect QTreeWidgetItem leaves
		QList<QTreeWidgetItem *> leaves;
		std::function<void(QTreeWidgetItem *)> collect = [&](QTreeWidgetItem *it) {
			if (!it->data(0, Qt::UserRole).isNull()) { leaves << it; return; }
			for (int i = 0; i < it->childCount(); ++i) collect(it->child(i));
		};
		for (int i = 0; i < tree->topLevelItemCount(); ++i) collect(tree->topLevelItem(i));

		for (auto *item : leaves) {
			const QString id = item->data(0, Qt::UserRole).toString();
			const auto it = std::find_if(entries.begin(), entries.end(),
				[&id](const auto &e) { return e.id == id; });
			if (it == entries.end() || !it->action) continue;
			item->setText(1, it->action->shortcut().toString(QKeySequence::NativeText));
		}
	});

	connect(cancelBtn, &QPushButton::clicked, &dlg, &QDialog::reject);
	connect(okBtn, &QPushButton::clicked, &dlg, &QDialog::accept);

	if (dlg.exec() != QDialog::Accepted) return;

	// Apply and persist
	QSettings s("AxisGlam", "AxisGlam");
	s.beginGroup("shortcuts");

	std::function<void(QTreeWidgetItem *)> applyItem = [&](QTreeWidgetItem *item) {
		const QString id = item->data(0, Qt::UserRole).toString();
		if (!id.isEmpty()) {
			const auto it = std::find_if(entries.begin(), entries.end(),
				[&id](const auto &e) { return e.id == id; });
			if (it != entries.end() && it->action) {
				const QKeySequence ks(item->text(1));
				it->action->setShortcut(ks);
				s.setValue(id, ks.toString());
			}
		}
		for (int i = 0; i < item->childCount(); ++i)
			applyItem(item->child(i));
	};

	for (int i = 0; i < tree->topLevelItemCount(); ++i)
		applyItem(tree->topLevelItem(i));

	s.endGroup();
}

void MainWindow::showDspUploadDialog() {

	if (!structuredDoc_.has_value()) {

		statusBar()->showMessage("DSP upload requires structured edit (simple SVG).", 5000);

		return;

	}



	QSettings s;

	const QString lastHost = s.value(QStringLiteral("dsp/host"), QString()).toString();

	const int lastPort = s.value(QStringLiteral("dsp/port"), 50200).toInt();

	const QString lastCmd = s.value(QStringLiteral("dsp/uploadCommand"), QString()).toString();

	const bool lastOpenAfter = s.value(QStringLiteral("dsp/openAfterExport"), false).toBool();



	QDialog dlg(this);

	dlg.setWindowTitle(QStringLiteral("Upload to DSP"));

	auto *form = new QFormLayout(&dlg);

	form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);



	auto *controllerCombo = new QComboBox(&dlg);

	controllerCombo->addItem(QStringLiteral("Ruida"), QStringLiteral("ruida"));

	controllerCombo->addItem(QStringLiteral("Trocen"), QStringLiteral("trocen"));

	form->addRow(QStringLiteral("Controller"), controllerCombo);



	auto *presetCombo = new QComboBox(&dlg);

	presetCombo->addItem(QStringLiteral("Custom"), QStringLiteral("custom"));

	presetCombo->addItem(QStringLiteral("External uploader (example)"), QStringLiteral("example"));

	presetCombo->setToolTip(QStringLiteral("Select a preset to prefill the upload command."));

	form->addRow(QStringLiteral("Uploader preset"), presetCombo);



	auto *hostEdit = new QLineEdit(&dlg);

	hostEdit->setPlaceholderText(QStringLiteral("192.168.0.100"));

	hostEdit->setText(lastHost);

	form->addRow(QStringLiteral("Host/IP"), hostEdit);



	auto *portSpin = new QSpinBox(&dlg);

	portSpin->setRange(1, 65535);

	portSpin->setValue(std::clamp(lastPort, 1, 65535));

	form->addRow(QStringLiteral("Port"), portSpin);



	auto *cmdEdit = new QLineEdit(&dlg);

	cmdEdit->setPlaceholderText(QStringLiteral("uploader --host {host} --port {port} {file}"));

	cmdEdit->setToolTip(QStringLiteral("External command to upload. Placeholders: {file}, {host}, {port}"));

	cmdEdit->setText(lastCmd);

	form->addRow(QStringLiteral("Upload command"), cmdEdit);



	auto *openAfterCheck = new QCheckBox(QStringLiteral("Open exported SVG after export"), &dlg);

	openAfterCheck->setChecked(lastOpenAfter);

	form->addRow(QString(), openAfterCheck);



	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);

	buttons->button(QDialogButtonBox::Ok)->setText(QStringLiteral("Export + Upload"));

	form->addRow(buttons);

	QObject::connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);

	QObject::connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);

	QObject::connect(presetCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), &dlg, [=](int) {

		const QString preset = presetCombo->currentData().toString();

		if (preset == QStringLiteral("example")) {

			cmdEdit->setText(QStringLiteral("dsp_uploader --host {host} --port {port} --file {file}"));

			if (portSpin->value() == 23 || portSpin->value() == lastPort) {

				portSpin->setValue(50200);

			}

		} else if (preset == QStringLiteral("custom")) {

			cmdEdit->setText(lastCmd);

		}

	});



	if (dlg.exec() != QDialog::Accepted) {

		return;

	}



	const QString host = hostEdit->text().trimmed();

	const int port = portSpin->value();

	const QString cmdTemplate = cmdEdit->text().trimmed();

	s.setValue(QStringLiteral("dsp/host"), host);

	s.setValue(QStringLiteral("dsp/port"), port);

	s.setValue(QStringLiteral("dsp/uploadCommand"), cmdTemplate);

	s.setValue(QStringLiteral("dsp/openAfterExport"), openAfterCheck->isChecked());



	const QDir baseDir(QStandardPaths::writableLocation(QStandardPaths::TempLocation));

	const QString outDirPath = baseDir.filePath(QStringLiteral("AxisGlam/DSP"));

	QDir outDir(outDirPath);

	if (!outDir.exists()) {

		outDir.mkpath(QStringLiteral("."));

	}

	const QString fileName = QStringLiteral("axisglam_dsp_%1.svg").arg(QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd_HHmmss")));

	const QString outPath = outDir.filePath(fileName);



	int converted = 0;

	int skipped = 0;

	const laserapp::SvgDocument baked = bakeAllTextToOutlines(*structuredDoc_, &converted, &skipped);

	const QByteArray bytes = laserapp::documentToSvg(baked).toUtf8();

	QSaveFile file(outPath);

	if (!file.open(QIODevice::WriteOnly)) {

		QMessageBox::critical(this, QStringLiteral("DSP Upload"), QStringLiteral("Failed to write export file."));

		return;

	}

	if (file.write(bytes) != bytes.size() || !file.commit()) {

		QMessageBox::critical(this, QStringLiteral("DSP Upload"), QStringLiteral("Failed while writing the export file."));

		return;

	}



	if (openAfterCheck->isChecked()) {

		QDesktopServices::openUrl(QUrl::fromLocalFile(outPath));

	}



	if (cmdTemplate.isEmpty()) {

		QMessageBox::information(this, QStringLiteral("DSP Upload"),

			QStringLiteral("Exported outline SVG to:\n%1\n\nSet an upload command to send it to the controller.").arg(outPath));

		return;

	}



	QString cmd = cmdTemplate;

	cmd.replace(QStringLiteral("{file}"), QDir::toNativeSeparators(outPath));

	cmd.replace(QStringLiteral("{host}"), host);

	cmd.replace(QStringLiteral("{port}"), QString::number(port));

#if defined(Q_OS_IOS) || !defined(QT_FEATURE_process) || QT_FEATURE_process != 1
	QMessageBox::information(this, QStringLiteral("DSP Upload"),
		QStringLiteral("Export completed to:\n%1\n\nCommand execution is not supported on this platform.").arg(outPath));
	return;
#else

	const QStringList parts = QProcess::splitCommand(cmd);

	if (parts.isEmpty()) {

		QMessageBox::warning(this, QStringLiteral("DSP Upload"), QStringLiteral("Upload command is invalid."));

		return;

	}



	QProcess proc;

	proc.start(parts.first(), parts.mid(1));

	if (!proc.waitForStarted(5000)) {

		QMessageBox::warning(this, QStringLiteral("DSP Upload"), QStringLiteral("Failed to start upload command."));

		return;

	}

	proc.waitForFinished(60000);

	if (proc.exitStatus() != QProcess::NormalExit || proc.exitCode() != 0) {

		const QString err = QString::fromUtf8(proc.readAllStandardError()).trimmed();

		QMessageBox::warning(this, QStringLiteral("DSP Upload"),

			QStringLiteral("Upload command failed.\n%1").arg(err.isEmpty() ? QStringLiteral("Check the uploader output.") : err));

		return;

	}



	statusBar()->showMessage(QStringLiteral("DSP upload complete."), 5000);

#endif

}

void MainWindow::ensureQfdReportsDock() {
	if (qfdReportsDock_ && qfdReportsView_) {
		return;
	}

	qfdReportsDock_ = new QDockWidget(QStringLiteral("CFD/QFD Reports"), this);
	qfdReportsDock_->setObjectName(QStringLiteral("QfdReportsDock"));
	qfdReportsDock_->setFeatures(QDockWidget::DockWidgetClosable | QDockWidget::DockWidgetMovable | QDockWidget::DockWidgetFloatable);

	qfdReportsView_ = new QTextBrowser(qfdReportsDock_);
	qfdReportsView_->setOpenLinks(false);
	qfdReportsView_->setOpenExternalLinks(false);
	qfdReportsView_->setContextMenuPolicy(Qt::DefaultContextMenu);

	connect(qfdReportsView_, &QTextBrowser::anchorClicked, this, [this](const QUrl &url) {
		if (!url.isValid()) {
			return;
		}
		if (url.isLocalFile()) {
			const QString local = url.toLocalFile();
			const QString suffix = QFileInfo(local).suffix().toLower();
			if ((suffix == QStringLiteral("html") || suffix == QStringLiteral("htm")) && QFileInfo::exists(local)) {
				qfdReportsView_->setSource(QUrl::fromLocalFile(local));
				return;
			}
		}
		QDesktopServices::openUrl(url);
	});

	qfdReportsDock_->setWidget(qfdReportsView_);
	qfdReportsDock_->hide();
	addDockWidget(Qt::RightDockWidgetArea, qfdReportsDock_);
	registerDockForLayoutSafety(qfdReportsDock_);
}

void MainWindow::showQfdReportInApp(const QString &qfdDirPath, const QString &selectedAnimationPath) {
	ensureQfdReportsDock();
	if (!qfdReportsDock_ || !qfdReportsView_) {
		return;
	}

	const QString flowReport = QDir(qfdDirPath).filePath(QStringLiteral("cfd_flow_report.html"));
	const QString releaseDashboard = QDir(qfdDirPath).filePath(QStringLiteral("release_dashboard.html"));
	const QString runSummary = QDir(qfdDirPath).filePath(QStringLiteral("full_qfd_pipeline_summary.csv"));
	const QString metricsCsv = QDir(qfdDirPath).filePath(QStringLiteral("cfd_metrics_input_template.csv"));

	if (QFileInfo::exists(flowReport)) {
		qfdReportsView_->setSource(QUrl::fromLocalFile(flowReport));
	} else if (QFileInfo::exists(releaseDashboard)) {
		qfdReportsView_->setSource(QUrl::fromLocalFile(releaseDashboard));
	} else {
		QString html;
		html += QStringLiteral("<html><head><meta charset='utf-8'/><title>CFD/QFD Reports</title></head><body>");
		html += QStringLiteral("<h3>CFD/QFD Reports</h3>");
		html += QStringLiteral("<p>Primary report files were not found. Available quick links:</p><ul>");
		if (QFileInfo::exists(runSummary)) {
			html += QStringLiteral("<li><a href='%1'>full_qfd_pipeline_summary.csv</a></li>").arg(QUrl::fromLocalFile(runSummary).toString());
		}
		if (QFileInfo::exists(metricsCsv)) {
			html += QStringLiteral("<li><a href='%1'>cfd_metrics_input_template.csv</a></li>").arg(QUrl::fromLocalFile(metricsCsv).toString());
		}
		if (!selectedAnimationPath.isEmpty() && QFileInfo::exists(selectedAnimationPath)) {
			html += QStringLiteral("<li><a href='%1'>Animation</a></li>").arg(QUrl::fromLocalFile(selectedAnimationPath).toString());
		}
		html += QStringLiteral("</ul></body></html>");
		qfdReportsView_->setHtml(html);
	}

	qfdReportsDock_->show();
	qfdReportsDock_->raise();
}

void MainWindow::runMeshQfdAnalysis() {
#if defined(Q_OS_IOS) || !defined(QT_FEATURE_process) || QT_FEATURE_process != 1
	QMessageBox::information(this, QStringLiteral("Mesh QFD Analysis"),
		QStringLiteral("Script execution is not supported on this platform."));
	return;
#else
	const QString appDir = QCoreApplication::applicationDirPath();
	const QStringList candidates = {
		QDir(appDir).filePath(QStringLiteral("docs/qfd_mesh_system")),
		QDir(appDir).filePath(QStringLiteral("../docs/qfd_mesh_system")),
		QDir(appDir).filePath(QStringLiteral("../../docs/qfd_mesh_system")),
		QDir::current().filePath(QStringLiteral("docs/qfd_mesh_system")),
		QDir::current().filePath(QStringLiteral("qfd_mesh_system"))
	};

	QString qfdDirPath;
	for (const QString &candidate : candidates) {
		if (QFileInfo::exists(QDir(candidate).filePath(QStringLiteral("qfd_calculator.py"))) ||
			QFileInfo::exists(QDir(candidate).filePath(QStringLiteral("run_full_qfd_pipeline.py")))) {
			qfdDirPath = QDir(candidate).absolutePath();
			break;
		}
	}

	if (qfdDirPath.isEmpty()) {
		const QString selected = QFileDialog::getExistingDirectory(
			this,
			QStringLiteral("Select QFD Mesh System Folder"),
			QDir::currentPath());
		if (selected.isEmpty()) {
			return;
		}
		if (!QFileInfo::exists(QDir(selected).filePath(QStringLiteral("qfd_calculator.py"))) &&
			!QFileInfo::exists(QDir(selected).filePath(QStringLiteral("run_full_qfd_pipeline.py")))) {
			QMessageBox::warning(this, QStringLiteral("Mesh QFD Analysis"),
				QStringLiteral("Selected folder does not contain QFD pipeline scripts."));
			return;
		}
		qfdDirPath = selected;
	}

	QString scriptName = QStringLiteral("run_full_qfd_pipeline.py");
	QStringList scriptArgs = {
		QStringLiteral("--base"), qfdDirPath,
		QStringLiteral("--apply-cfd"),
		QStringLiteral("--run-solver"), QStringLiteral("none"),
		QStringLiteral("--license-policy"), QStringLiteral("strict-commercial")
	};
	const QString solverCaseDir = QDir(qfdDirPath).filePath(QStringLiteral("results"));
	if (QFileInfo::exists(solverCaseDir) && QFileInfo(solverCaseDir).isDir()) {
		scriptArgs << QStringLiteral("--solver-case-dir") << solverCaseDir;
	}
	QString selectedAnimationPath;
	if (!QFileInfo::exists(QDir(qfdDirPath).filePath(scriptName))) {
		scriptName = QStringLiteral("qfd_calculator.py");
		scriptArgs.clear();
	} else {
		const QStringList animationCandidates = {
			QDir(qfdDirPath).filePath(QStringLiteral("flow_animation.mp4")),
			QDir(qfdDirPath).filePath(QStringLiteral("animation.mp4")),
			QDir(qfdDirPath).filePath(QStringLiteral("results/flow_animation.mp4")),
			QDir(qfdDirPath).filePath(QStringLiteral("results/animation.mp4")),
			QDir(qfdDirPath).filePath(QStringLiteral("evidence/flow_animation.mp4")),
			QDir(qfdDirPath).filePath(QStringLiteral("evidence/animation.mp4"))
		};
		for (const QString &candidate : animationCandidates) {
			if (QFileInfo::exists(candidate)) {
				scriptArgs << QStringLiteral("--animation-path") << candidate;
				selectedAnimationPath = candidate;
				break;
			}
		}
	}

	auto *proc = new QProcess(this);
	proc->setWorkingDirectory(qfdDirPath);
	QStringList procArgs;
	procArgs << scriptName;
	procArgs.append(scriptArgs);

	auto *progress = new QProgressDialog(
		QStringLiteral("Running Mesh QFD pipeline..."),
		QStringLiteral("Cancel"),
		0,
		0,
		this);
	progress->setWindowTitle(QStringLiteral("Mesh QFD Analysis"));
	progress->setWindowModality(Qt::WindowModal);
	progress->setMinimumDuration(0);
	progress->setAutoClose(false);
	progress->setAutoReset(false);
	progress->show();

	QPointer<QProcess> safeProc(proc);
	QPointer<QProgressDialog> safeProgress(progress);

	connect(progress, &QProgressDialog::canceled, this, [safeProc, safeProgress]() {
		if (safeProc) {
			safeProc->kill();
		}
		if (safeProgress) {
			safeProgress->setLabelText(QStringLiteral("Cancelling Mesh QFD pipeline..."));
		}
	});

	connect(proc, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this,
		[this, safeProc, safeProgress, qfdDirPath, selectedAnimationPath](int exitCode, QProcess::ExitStatus exitStatus) {
			if (safeProgress) {
				safeProgress->hide();
				safeProgress->deleteLater();
			}

			if (!safeProc) {
				QMessageBox::warning(this, QStringLiteral("Mesh QFD Analysis"),
					QStringLiteral("QFD process ended unexpectedly."));
				return;
			}

			const QString stdErr = QString::fromUtf8(safeProc->readAllStandardError()).trimmed();
			const QString stdOut = QString::fromUtf8(safeProc->readAllStandardOutput()).trimmed();
			safeProc->deleteLater();

			if (exitStatus != QProcess::NormalExit || exitCode != 0) {
				QMessageBox::warning(this, QStringLiteral("Mesh QFD Analysis"),
					QStringLiteral("QFD calculator failed.\n%1")
						.arg(!stdErr.isEmpty() ? stdErr : (!stdOut.isEmpty() ? stdOut : QStringLiteral("No diagnostic output."))));
				return;
			}

			const QStringList reportFiles = {
				QStringLiteral("qfd_policy_guard_report.csv"),
				QStringLiteral("qfd_priority_output.csv"),
				QStringLiteral("mri_decision_output.csv"),
				QStringLiteral("release_decision_output.csv"),
				QStringLiteral("full_qfd_pipeline_summary.csv"),
				QStringLiteral("cfd_connector_summary.csv"),
				QStringLiteral("run_manifest.csv"),
				QStringLiteral("run_manifest.sig"),
				QStringLiteral("runs_index.csv"),
				QStringLiteral("runs_history.html")
			};

			int availableCount = 0;
			for (const QString &fileName : reportFiles) {
				const QString path = QDir(qfdDirPath).filePath(fileName);
				if (QFileInfo::exists(path)) {
					++availableCount;
				}
			}

			showQfdReportInApp(qfdDirPath, selectedAnimationPath);

			if (availableCount > 0) {
				const QString msg = selectedAnimationPath.isEmpty()
					? QStringLiteral("Mesh QFD analysis complete. %1 report file(s) available in CFD/QFD Reports dock.")
						.arg(availableCount)
					: QStringLiteral("Mesh QFD analysis complete. %1 report file(s) available in dock. Animation source: %2")
						.arg(availableCount)
						.arg(QFileInfo(selectedAnimationPath).fileName());
				statusBar()->showMessage(msg, 7000);
			} else {
				QMessageBox::warning(this, QStringLiteral("Mesh QFD Analysis"),
					QStringLiteral("Calculator completed but no report files were found."));
			}
		});

	connect(proc, &QProcess::errorOccurred, this,
		[this, safeProc, safeProgress](QProcess::ProcessError) {
			if (safeProgress) {
				safeProgress->hide();
				safeProgress->deleteLater();
			}
			if (safeProc) {
				safeProc->deleteLater();
			}
			QMessageBox::warning(this, QStringLiteral("Mesh QFD Analysis"),
				QStringLiteral("Failed to run QFD pipeline process."));
		});

	proc->start(QStringLiteral("python"), procArgs);
	if (!proc->waitForStarted(4000)) {
		proc->start(QStringLiteral("python3"), procArgs);
		if (!proc->waitForStarted(4000)) {
			proc->start(QStringLiteral("py"), QStringList{QStringLiteral("-3")} + procArgs);
			if (!proc->waitForStarted(4000)) {
				if (safeProgress) {
					safeProgress->hide();
					safeProgress->deleteLater();
				}
				proc->deleteLater();
				QMessageBox::warning(this, QStringLiteral("Mesh QFD Analysis"),
					QStringLiteral("Failed to start Python. Ensure python, python3, or py -3 is available in PATH."));
				return;
			}
		}
	}
#endif
}

void MainWindow::toggleRuidaEmulator(bool on) {
		if (on) {
			if (!ruidaEmulator_) {
				laserapp::RuidaEmulatorConfig cfg;
				laserapp::RuidaEmulatorCallbacks cbs;
				cbs.onHome = [this]() {
					qInfo() << "RuidaEmulator: Home command received";
				};
				cbs.onPause = [this]() {
					qInfo() << "RuidaEmulator: Pause command received";
				};
				cbs.onStop = [this]() {
					qInfo() << "RuidaEmulator: Stop command received";
				};
				cbs.onFileReceived = [this](const QByteArray &data) {
					qInfo() << "RuidaEmulator: File received," << data.size() << "bytes";
					statusBar()->showMessage(QString("Ruida: received %1 bytes from LightBurn/RDWorks").arg(data.size()), 5000);
				};
				ruidaEmulator_ = new laserapp::RuidaEmulator(this);
				ruidaEmulator_->setCallbacks(cbs);
			}
			laserapp::RuidaEmulatorConfig ruidaCfg;
			if (!ruidaEmulator_->start(ruidaCfg)) {
				statusBar()->showMessage("Failed to start Ruida emulator server.", 4000);
				if (toggleRuidaEmulatorAction_) toggleRuidaEmulatorAction_->setChecked(false);
				return;
			}
			statusBar()->showMessage("Ruida emulator server started (UDP 50200/50207, TCP 5005).", 4000);
		} else {
			if (ruidaEmulator_) {
				ruidaEmulator_->stop();
			}
			statusBar()->showMessage("Ruida emulator server stopped.", 3000);
		}
	}

void MainWindow::editVariableTextForSelection() {

		if (!structuredDoc_.has_value() || !preview_ || !preview_->isStructuredMode()) {

			statusBar()->showMessage("Variable Text requires structured edit (simple SVG).", 5000);

			return;

		}

		const QVector<int> sel = preview_->selectedShapeIndices();

		if (sel.size() != 1) {

			statusBar()->showMessage("Select a single text object first.", 5000);

			return;

		}

		const int idx = sel.first();

		if (idx < 0 || idx >= structuredDoc_->shapes.size() || structuredDoc_->shapes[idx].type != laserapp::SvgShapeType::Text) {

			statusBar()->showMessage("Select a single text object first.", 5000);

			return;

		}

		const auto shape = structuredDoc_->shapes[idx];
		const laserapp::SvgDocument originalDoc = *structuredDoc_;

		QSettings settings;
		QString csvPath = settings.value(QStringLiteral("VariableText/lastCsvPath"), QString()).toString();
		QStringList csvHeaders;
		QVector<QHash<QString, QString>> allCsvRows;
		QVector<QStringList> allCsvRowValues;
		QVector<QHash<QString, QString>> csvRows;
		QVector<QStringList> csvRowValues;
		bool canvasPreviewShowing = false;
		QString lastCanvasPreviewKey;

		QDialog dlg(this);
		dlg.setWindowTitle(QStringLiteral("Variable Text"));
		dlg.resize(640, 520);

		auto *outer = new QVBoxLayout(&dlg);
		auto *form = new QFormLayout();
		outer->addLayout(form);

		auto *enabled = new QCheckBox(QStringLiteral("Enable variable text"), &dlg);
		enabled->setChecked(shape.varTextEnabled);
		form->addRow(enabled);

		auto *templEdit = new QLineEdit(&dlg);
		const QString templInit = shape.varTextEnabled
			? (shape.varTextTemplate.trimmed().isEmpty() ? shape.text : shape.varTextTemplate)
			: shape.text;
		templEdit->setText(templInit);
		templEdit->setEnabled(enabled->isChecked());
		form->addRow(QStringLiteral("Template"), templEdit);

		auto *help = new QLabel(QStringLiteral("Placeholders: any CSV header like {Name}, plus {serial} (or {n}), {date}, {time}, {datetime}, {filename}, {layer}, {id}"), &dlg);
		help->setWordWrap(true);
		outer->addWidget(help);

		auto *serialEnabled = new QCheckBox(QStringLiteral("Enable {serial}"), &dlg);
		serialEnabled->setChecked(shape.varTextSerialEnabled);
		serialEnabled->setEnabled(enabled->isChecked());
		form->addRow(serialEnabled);

		auto *useGlobalSerial = new QCheckBox(QStringLiteral("Use global serial next"), &dlg);
		useGlobalSerial->setChecked(true);
		useGlobalSerial->setEnabled(enabled->isChecked() && serialEnabled->isChecked());
		form->addRow(useGlobalSerial);

		auto *startSpin = new QSpinBox(&dlg);
		startSpin->setRange(0, 1000000000);
		startSpin->setValue(std::max(0, shape.varTextSerialStart));
		startSpin->setEnabled(enabled->isChecked() && serialEnabled->isChecked() && !useGlobalSerial->isChecked());
		form->addRow(QStringLiteral("Serial start"), startSpin);

		auto *stepSpin = new QSpinBox(&dlg);
		stepSpin->setRange(1, 1000000000);
		stepSpin->setValue(std::max(1, shape.varTextSerialStep));
		stepSpin->setEnabled(enabled->isChecked() && serialEnabled->isChecked());
		form->addRow(QStringLiteral("Serial step"), stepSpin);

		auto *digitsSpin = new QSpinBox(&dlg);
		digitsSpin->setRange(1, 12);
		digitsSpin->setValue(std::clamp(shape.varTextSerialDigits, 1, 12));
		digitsSpin->setEnabled(enabled->isChecked() && serialEnabled->isChecked());
		form->addRow(QStringLiteral("Serial digits"), digitsSpin);

		auto *csvRow = new QWidget(&dlg);
		auto *csvLayout = new QHBoxLayout(csvRow);
		csvLayout->setContentsMargins(0, 0, 0, 0);
		auto *loadCsvBtn = new QPushButton(QStringLiteral("Load CSV..."), csvRow);
		auto *csvPathLabel = new QLabel(csvRow);
		csvPathLabel->setWordWrap(true);
		csvLayout->addWidget(loadCsvBtn);
		csvLayout->addWidget(csvPathLabel, 1);
		outer->addWidget(csvRow);

		auto *previewControls = new QWidget(&dlg);
		auto *previewControlsLayout = new QHBoxLayout(previewControls);
		previewControlsLayout->setContentsMargins(0, 0, 0, 0);
		auto *previewRowLabel = new QLabel(QStringLiteral("Preview row"), previewControls);
		auto *previewRowSpin = new QSpinBox(previewControls);
		previewRowSpin->setRange(1, 1);
		previewRowSpin->setEnabled(false);
		auto *canvasPreviewCheck = new QCheckBox(QStringLiteral("Show on canvas"), previewControls);
		canvasPreviewCheck->setChecked(true);
		previewControlsLayout->addWidget(previewRowLabel);
		previewControlsLayout->addWidget(previewRowSpin);
		previewControlsLayout->addSpacing(12);
		previewControlsLayout->addWidget(canvasPreviewCheck);
		previewControlsLayout->addStretch(1);
		outer->addWidget(previewControls);

		auto *csvSummaryLabel = new QLabel(&dlg);
		csvSummaryLabel->setWordWrap(true);
		outer->addWidget(csvSummaryLabel);

		auto *filterHeader = new QLabel(QStringLiteral("Filters"), &dlg);
		outer->addWidget(filterHeader);

		auto *filterControls = new QWidget(&dlg);
		auto *filterControlsLayout = new QHBoxLayout(filterControls);
		filterControlsLayout->setContentsMargins(0, 0, 0, 0);
		auto *addFilterBtn = new QPushButton(QStringLiteral("Add condition"), filterControls);
		auto *matchModeCombo = new QComboBox(filterControls);
		matchModeCombo->addItem(QStringLiteral("Match all conditions"), false);
		matchModeCombo->addItem(QStringLiteral("Match any condition"), true);
		auto *clearFiltersBtn = new QPushButton(QStringLiteral("Clear"), filterControls);
		filterControlsLayout->addWidget(addFilterBtn);
		filterControlsLayout->addWidget(matchModeCombo);
		filterControlsLayout->addWidget(clearFiltersBtn);
		filterControlsLayout->addStretch(1);
		outer->addWidget(filterControls);

		auto *filterTable = new QTableWidget(&dlg);
		filterTable->setColumnCount(4);
		filterTable->setHorizontalHeaderLabels(QStringList{QStringLiteral("Field"), QStringLiteral("Operator"), QStringLiteral("Value"), QStringLiteral("")});
		filterTable->verticalHeader()->setVisible(false);
		filterTable->horizontalHeader()->setStretchLastSection(false);
		filterTable->setSelectionMode(QAbstractItemView::NoSelection);
		filterTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
		filterTable->setMinimumHeight(120);
		outer->addWidget(filterTable);

		auto *csvTable = new QTableWidget(&dlg);
		csvTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
		csvTable->setSelectionBehavior(QAbstractItemView::SelectRows);
		csvTable->setSelectionMode(QAbstractItemView::SingleSelection);
		csvTable->verticalHeader()->setVisible(false);
		csvTable->setAlternatingRowColors(true);
		csvTable->setMinimumHeight(180);
		outer->addWidget(csvTable, 1);

		auto *previewLabel = new QLabel(&dlg);
		previewLabel->setWordWrap(true);
		outer->addWidget(previewLabel);

		std::function<void()> rebuildFilterFieldChoices;
		std::function<void()> applyFiltersToRows;

		auto restoreCanvasPreview = [&]() {
			if (!canvasPreviewShowing) {
				return;
			}

			pendingReselectIndices_.clear();
			pendingReselectIndices_.push_back(idx);
			showStructuredDoc(originalDoc);
			canvasPreviewShowing = false;
			lastCanvasPreviewKey.clear();
		};

		auto updateCsvWidgets = [&]() {
			const bool hasRows = !csvRows.isEmpty();
			const int filteredRowCount = static_cast<int>(csvRows.size());
			const int totalRowCount = static_cast<int>(allCsvRows.size());
			previewRowSpin->setEnabled(hasRows);
			csvTable->setEnabled(hasRows);
			if (!hasRows) {
				csvPathLabel->setText(csvPath.trimmed().isEmpty() ? QStringLiteral("No CSV loaded.") : QFileInfo(csvPath).fileName());
				if (allCsvRows.isEmpty()) {
					csvSummaryLabel->setText(QStringLiteral("Load a CSV to preview real names in the canvas before exporting."));
				} else {
					csvSummaryLabel->setText(QStringLiteral("Filters matched 0 of %1 rows.").arg(totalRowCount));
				}
				csvTable->clear();
				csvTable->setRowCount(0);
				csvTable->setColumnCount(0);
				return;
			}

			csvPathLabel->setText(QStringLiteral("%1 (%2 filtered of %3 rows)").arg(QFileInfo(csvPath).fileName()).arg(filteredRowCount).arg(totalRowCount));
			csvSummaryLabel->setText(QStringLiteral("Showing %1 of %2 rows after filters. Pick a preview row to see the resolved text on canvas.").arg(filteredRowCount).arg(totalRowCount));

			csvTable->clear();
			csvTable->setColumnCount(csvHeaders.size());
			csvTable->setHorizontalHeaderLabels(csvHeaders);
			const int previewRows = std::min(10, static_cast<int>(csvRowValues.size()));
			csvTable->setRowCount(previewRows);
			for (int row = 0; row < previewRows; ++row) {
				for (int col = 0; col < csvHeaders.size(); ++col) {
					const QString value = (col < csvRowValues[row].size()) ? csvRowValues[row][col] : QString();
					csvTable->setItem(row, col, new QTableWidgetItem(value));
				}
			}
			csvTable->resizeColumnsToContents();
		};

		auto loadCsvFile = [&](const QString &path) -> bool {
			QFile f(path);
			if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) {
				QMessageBox::warning(&dlg, QStringLiteral("Variable Text"), QStringLiteral("Could not open CSV file."));
				return false;
			}

			QTextStream ts(&f);
			QStringList lines;
			while (!ts.atEnd()) {
				const QString line = ts.readLine();
				if (!line.trimmed().isEmpty()) {
					lines.push_back(line);
				}
			}

			if (lines.size() < 2) {
				QMessageBox::warning(&dlg, QStringLiteral("Variable Text"), QStringLiteral("CSV must contain a header row and at least one data row."));
				return false;
			}

			const QStringList headersRaw = parseCsvLine(lines[0]);
			QStringList parsedHeaders;
			parsedHeaders.reserve(headersRaw.size());
			for (int i = 0; i < headersRaw.size(); ++i) {
				QString header = headersRaw[i].trimmed();
				if (header.isEmpty()) {
					header = QStringLiteral("col%1").arg(i + 1);
				}
				parsedHeaders.push_back(header);
			}

			QVector<QHash<QString, QString>> parsedRows;
			QVector<QStringList> parsedValues;
			for (int lineIndex = 1; lineIndex < lines.size(); ++lineIndex) {
				const QStringList cols = parseCsvLine(lines[lineIndex]);
				QHash<QString, QString> rowMap;
				for (int col = 0; col < parsedHeaders.size(); ++col) {
					rowMap.insert(parsedHeaders[col], (col < cols.size()) ? cols[col] : QString());
				}
				parsedRows.push_back(std::move(rowMap));
				parsedValues.push_back(cols);
			}

			if (parsedRows.isEmpty()) {
				QMessageBox::warning(&dlg, QStringLiteral("Variable Text"), QStringLiteral("No data rows found in CSV."));
				return false;
			}

			csvPath = path;
			csvHeaders = parsedHeaders;
			allCsvRows = parsedRows;
			allCsvRowValues = parsedValues;
			settings.setValue(QStringLiteral("VariableText/lastCsvPath"), csvPath);
			rebuildFilterFieldChoices();
			applyFiltersToRows();

			previewRowSpin->blockSignals(true);
			const int filteredRowCount = static_cast<int>(csvRows.size());
			previewRowSpin->setRange(1, std::max(1, filteredRowCount));
			const int savedPreviewRow = std::clamp(settings.value(QStringLiteral("VariableText/previewRow"), 1).toInt(), 1, std::max(1, filteredRowCount));
			previewRowSpin->setValue(savedPreviewRow);
			previewRowSpin->blockSignals(false);

			updateCsvWidgets();
			return true;
		};

		auto updatePreview = [&]() {
			const int filteredRowCount = static_cast<int>(csvRows.size());
			const int previewRowIndex = (filteredRowCount > 0 && previewRowSpin->isEnabled())
				? std::clamp(previewRowSpin->value() - 1, 0, filteredRowCount - 1)
				: -1;
			const QHash<QString, QString> *rowMap = (previewRowIndex >= 0) ? &csvRows[previewRowIndex] : nullptr;

			laserapp::SvgShape previewShape = shape;
			previewShape.varTextEnabled = enabled->isChecked();
			previewShape.varTextTemplate = templEdit->text();
			previewShape.text = templEdit->text();
			previewShape.varTextSerialEnabled = serialEnabled->isChecked();
			previewShape.varTextSerialStart = useGlobalSerial->isChecked() ? std::max(0, varTextGlobalSerialNext_) : startSpin->value();
			previewShape.varTextSerialStep = stepSpin->value();
			previewShape.varTextSerialDigits = digitsSpin->value();

			QString out = applyCommonPlaceholders(templEdit->text(), previewShape, originalDoc, rowMap);
			if (serialEnabled->isChecked()) {
				const int sampleSerial = useGlobalSerial->isChecked() ? std::max(0, varTextGlobalSerialNext_) : startSpin->value();
				const QString padded = padSerialValue(sampleSerial, digitsSpin->value());
				out.replace(QStringLiteral("{serial}"), padded);
				out.replace(QStringLiteral("{n}"), padded);
			}

			previewLabel->setText(QStringLiteral("Preview: %1").arg(out));

			if (previewRowIndex >= 0) {
				QString summaryValue;
				if (csvRows[previewRowIndex].contains(QStringLiteral("Name"))) {
					summaryValue = csvRows[previewRowIndex].value(QStringLiteral("Name"));
				} else if (!csvHeaders.isEmpty()) {
					summaryValue = csvRows[previewRowIndex].value(csvHeaders.front());
				}
				csvSummaryLabel->setText(QStringLiteral("Row %1 of %2: %3").arg(previewRowIndex + 1).arg(csvRows.size()).arg(summaryValue));
				if (previewRowIndex < csvTable->rowCount()) {
					csvTable->selectRow(previewRowIndex);
				}
			} else if (allCsvRows.isEmpty()) {
				csvSummaryLabel->setText(QStringLiteral("Load a CSV to preview real names in the canvas before exporting."));
			}

			const bool showCanvas = canvasPreviewCheck->isChecked();
			const QString previewKey = QStringLiteral("%1|%2|%3|%4")
				.arg(showCanvas ? 1 : 0)
				.arg(previewRowIndex)
				.arg(enabled->isChecked() ? 1 : 0)
				.arg(out);

			if (!showCanvas) {
				restoreCanvasPreview();
				return;
			}

			if (canvasPreviewShowing && previewKey == lastCanvasPreviewKey) {
				return;
			}

			laserapp::SvgDocument tempDoc = originalDoc;
			auto &tempShape = tempDoc.shapes[idx];
			tempShape.text = out;
			tempShape.varTextEnabled = false;
			tempShape.varTextTemplate.clear();
			tempShape.varTextSerialEnabled = false;

			pendingReselectIndices_.clear();
			pendingReselectIndices_.push_back(idx);
			showStructuredDoc(tempDoc);
			canvasPreviewShowing = true;
			lastCanvasPreviewKey = previewKey;
		};

		auto collectFilters = [&]() {
			QVector<CsvFilterCondition> filters;
			filters.reserve(filterTable->rowCount());
			for (int row = 0; row < filterTable->rowCount(); ++row) {
				auto *fieldCombo = qobject_cast<QComboBox *>(filterTable->cellWidget(row, 0));
				auto *opCombo = qobject_cast<QComboBox *>(filterTable->cellWidget(row, 1));
				auto *valueEdit = qobject_cast<QLineEdit *>(filterTable->cellWidget(row, 2));
				if (!fieldCombo || !opCombo || !valueEdit) {
					continue;
				}

				CsvFilterCondition condition;
				condition.field = fieldCombo->currentText().trimmed();
				condition.op = opCombo->currentData().toString();
				condition.value = valueEdit->text();
				if (condition.field.isEmpty() || condition.op.isEmpty()) {
					continue;
				}
				filters.push_back(condition);
			}
			return filters;
		};

		auto saveFilters = [&]() {
			saveVariableTextFilters(collectFilters(), matchModeCombo->currentData().toBool());
		};

		std::function<void()> updatePreviewAndPersistFilters;

		rebuildFilterFieldChoices = [&]() {
			for (int row = 0; row < filterTable->rowCount(); ++row) {
				auto *fieldCombo = qobject_cast<QComboBox *>(filterTable->cellWidget(row, 0));
				if (!fieldCombo) {
					continue;
				}
				const QString previous = fieldCombo->currentText();
				fieldCombo->blockSignals(true);
				fieldCombo->clear();
				fieldCombo->addItems(csvHeaders);
				const int idxField = fieldCombo->findText(previous);
				if (idxField >= 0) {
					fieldCombo->setCurrentIndex(idxField);
				}
				fieldCombo->blockSignals(false);
			}
		};

		std::function<void(const CsvFilterCondition &)> addFilterRow;
		addFilterRow = [&](const CsvFilterCondition &initial) {
			const int row = filterTable->rowCount();
			filterTable->insertRow(row);

			auto *fieldCombo = new QComboBox(filterTable);
			fieldCombo->addItems(csvHeaders);
			const int fieldIdx = fieldCombo->findText(initial.field);
			if (fieldIdx >= 0) {
				fieldCombo->setCurrentIndex(fieldIdx);
			}
			filterTable->setCellWidget(row, 0, fieldCombo);

			auto *opCombo = new QComboBox(filterTable);
			opCombo->addItem(QStringLiteral("equals"), QStringLiteral("eq"));
			opCombo->addItem(QStringLiteral("not equals"), QStringLiteral("neq"));
			opCombo->addItem(QStringLiteral("contains"), QStringLiteral("contains"));
			opCombo->addItem(QStringLiteral("not contains"), QStringLiteral("not_contains"));
			opCombo->addItem(QStringLiteral("starts with"), QStringLiteral("starts_with"));
			opCombo->addItem(QStringLiteral("ends with"), QStringLiteral("ends_with"));
			opCombo->addItem(QStringLiteral("<"), QStringLiteral("lt"));
			opCombo->addItem(QStringLiteral("<="), QStringLiteral("lte"));
			opCombo->addItem(QStringLiteral(">"), QStringLiteral("gt"));
			opCombo->addItem(QStringLiteral(">="), QStringLiteral("gte"));
			opCombo->addItem(QStringLiteral("is empty"), QStringLiteral("is_empty"));
			opCombo->addItem(QStringLiteral("is not empty"), QStringLiteral("is_not_empty"));
			const int opIdx = opCombo->findData(initial.op);
			if (opIdx >= 0) {
				opCombo->setCurrentIndex(opIdx);
			}
			filterTable->setCellWidget(row, 1, opCombo);

			auto *valueEdit = new QLineEdit(filterTable);
			valueEdit->setText(initial.value);
			filterTable->setCellWidget(row, 2, valueEdit);

			auto *removeBtn = new QPushButton(QStringLiteral("Remove"), filterTable);
			filterTable->setCellWidget(row, 3, removeBtn);

			auto syncValueEnabled = [opCombo, valueEdit]() {
				const QString op = opCombo->currentData().toString();
				const bool needsValue = (op != QStringLiteral("is_empty") && op != QStringLiteral("is_not_empty"));
				valueEdit->setEnabled(needsValue);
			};
			syncValueEnabled();

			QObject::connect(fieldCombo, &QComboBox::currentTextChanged, &dlg, [&](const QString &) { if (updatePreviewAndPersistFilters) updatePreviewAndPersistFilters(); });
			QObject::connect(opCombo, &QComboBox::currentIndexChanged, &dlg, [&, syncValueEnabled](int) {
				syncValueEnabled();
				if (updatePreviewAndPersistFilters) updatePreviewAndPersistFilters();
			});
			QObject::connect(valueEdit, &QLineEdit::textChanged, &dlg, [&](const QString &) { if (updatePreviewAndPersistFilters) updatePreviewAndPersistFilters(); });
			QObject::connect(removeBtn, &QPushButton::clicked, &dlg, [&, removeBtn]() {
				for (int removeRow = 0; removeRow < filterTable->rowCount(); ++removeRow) {
					if (filterTable->cellWidget(removeRow, 3) == removeBtn) {
						filterTable->removeRow(removeRow);
						break;
					}
				}
				if (updatePreviewAndPersistFilters) updatePreviewAndPersistFilters();
			});

			filterTable->resizeColumnsToContents();
		};

		applyFiltersToRows = [&]() {
			csvRows.clear();
			csvRowValues.clear();
			const QVector<CsvFilterCondition> filters = collectFilters();
			const bool matchAny = matchModeCombo->currentData().toBool();
			const QVector<int> indices = filterCsvRowIndices(allCsvRows, filters, matchAny);
			for (int index : indices) {
				if (index < 0 || index >= allCsvRows.size()) {
					continue;
				}
				csvRows.push_back(allCsvRows[index]);
				if (index < allCsvRowValues.size()) {
					csvRowValues.push_back(allCsvRowValues[index]);
				}
			}
		};

		QObject::connect(enabled, &QCheckBox::toggled, &dlg, [&](bool on) {
			templEdit->setEnabled(on);
			serialEnabled->setEnabled(on);
			useGlobalSerial->setEnabled(on && serialEnabled->isChecked());
			startSpin->setEnabled(on && serialEnabled->isChecked() && !useGlobalSerial->isChecked());
			stepSpin->setEnabled(on && serialEnabled->isChecked());
			digitsSpin->setEnabled(on && serialEnabled->isChecked());
			updatePreview();
		});

		QObject::connect(serialEnabled, &QCheckBox::toggled, &dlg, [&](bool on) {
			useGlobalSerial->setEnabled(enabled->isChecked() && on);
			startSpin->setEnabled(enabled->isChecked() && on && !useGlobalSerial->isChecked());
			stepSpin->setEnabled(enabled->isChecked() && on);
			digitsSpin->setEnabled(enabled->isChecked() && on);
			updatePreview();
		});

		QObject::connect(useGlobalSerial, &QCheckBox::toggled, &dlg, [&](bool) {
			startSpin->setEnabled(enabled->isChecked() && serialEnabled->isChecked() && !useGlobalSerial->isChecked());
			updatePreview();
		});

		QObject::connect(templEdit, &QLineEdit::textChanged, &dlg, [&](const QString &) { updatePreview(); });
		QObject::connect(startSpin, &QSpinBox::valueChanged, &dlg, [&](int) { updatePreview(); });
		QObject::connect(stepSpin, &QSpinBox::valueChanged, &dlg, [&](int) { updatePreview(); });
		QObject::connect(digitsSpin, &QSpinBox::valueChanged, &dlg, [&](int) { updatePreview(); });
		QObject::connect(previewRowSpin, &QSpinBox::valueChanged, &dlg, [&](int value) {
			settings.setValue(QStringLiteral("VariableText/previewRow"), value);
			updatePreview();
		});
		QObject::connect(canvasPreviewCheck, &QCheckBox::toggled, &dlg, [&](bool) { updatePreview(); });
		QObject::connect(loadCsvBtn, &QPushButton::clicked, &dlg, [&]() {
			const QString picked = QFileDialog::getOpenFileName(&dlg, QStringLiteral("Open CSV"), csvPath, QStringLiteral("CSV Files (*.csv *.txt);;All Files (*.*)"));
			if (picked.trimmed().isEmpty()) {
				return;
			}
			if (loadCsvFile(picked)) {
				updatePreview();
			}
		});
		QObject::connect(addFilterBtn, &QPushButton::clicked, &dlg, [&]() {
			addFilterRow(CsvFilterCondition{});
			if (updatePreviewAndPersistFilters) updatePreviewAndPersistFilters();
		});
		QObject::connect(clearFiltersBtn, &QPushButton::clicked, &dlg, [&]() {
			filterTable->setRowCount(0);
			if (updatePreviewAndPersistFilters) updatePreviewAndPersistFilters();
		});
		QObject::connect(matchModeCombo, &QComboBox::currentIndexChanged, &dlg, [&](int) {
			if (updatePreviewAndPersistFilters) updatePreviewAndPersistFilters();
		});

		updatePreviewAndPersistFilters = [&]() {
			saveFilters();
			applyFiltersToRows();
			updateCsvWidgets();
			updatePreview();
		};

		bool savedMatchAny = false;
		const QVector<CsvFilterCondition> savedFilters = loadVariableTextFilters(&savedMatchAny);
		matchModeCombo->setCurrentIndex(savedMatchAny ? 1 : 0);
		for (const CsvFilterCondition &condition : savedFilters) {
			addFilterRow(condition);
		}

		updateCsvWidgets();
		if (!csvPath.trimmed().isEmpty() && QFileInfo::exists(csvPath)) {
			loadCsvFile(csvPath);
		}
		updatePreviewAndPersistFilters();

		auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
		outer->addWidget(buttons);
		QObject::connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
		QObject::connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);

		const int result = dlg.exec();
		restoreCanvasPreview();
		if (result != QDialog::Accepted) {
			return;
		}

		laserapp::SvgDocument before = originalDoc;
		laserapp::SvgDocument after = originalDoc;
		auto &dst = after.shapes[idx];
		dst.varTextEnabled = enabled->isChecked();
		if (dst.varTextEnabled) {
			dst.varTextTemplate = templEdit->text();
			dst.text = dst.varTextTemplate;
			dst.varTextSerialEnabled = serialEnabled->isChecked();
			dst.varTextSerialStart = useGlobalSerial->isChecked() ? std::max(0, varTextGlobalSerialNext_) : startSpin->value();
			dst.varTextSerialStep = stepSpin->value();
			dst.varTextSerialDigits = digitsSpin->value();
		} else {
			dst.varTextTemplate.clear();
			dst.varTextSerialEnabled = false;
		}

		pendingReselectIndices_.clear();
		pendingReselectIndices_.push_back(idx);
		undoStack_.push(new ReplaceDocumentCommand(this, QStringLiteral("Variable Text"), before, after));

	}

// ---------- Printing support ----------

#if !defined(__ANDROID__) && !defined(Q_OS_IOS) && !defined(LASERAPP_WASM_BUILD)

// Returns: 0 = actual size, 1 = scale to fit, -1 = cancelled
static int askScaleToFit(QWidget *parent) {
	QMessageBox mb(parent);
	mb.setWindowTitle(QStringLiteral("Print Scaling"));
	mb.setText(QStringLiteral("How should the design be scaled for printing?"));
	auto *actualBtn = mb.addButton(QStringLiteral("Actual Size"), QMessageBox::NoRole);
	auto *fitBtn    = mb.addButton(QStringLiteral("Scale to Fit Page"), QMessageBox::YesRole);
	mb.addButton(QMessageBox::Cancel);
	mb.setDefaultButton(fitBtn);
	mb.exec();
	if (mb.clickedButton() == actualBtn)
		return 0;
	if (mb.clickedButton() == fitBtn)
		return 1;
	return -1;
}

void MainWindow::renderSceneToPrinter(QGraphicsScene *scene, const QRectF &contentRect,
									  QPrinter *printer, bool scaleToFit) {
	if (!scene || !printer || contentRect.isEmpty())
		return;

	QPainter painter(printer);
	if (!painter.isActive())
		return;

	painter.setRenderHint(QPainter::Antialiasing, true);
	painter.setRenderHint(QPainter::SmoothPixmapTransform, true);

	const QRectF pageRect = printer->pageLayout().paintRectPixels(printer->resolution());

	if (scaleToFit) {
		// Uniform scale to fit, centred on page
		const double scaleX = pageRect.width()  / contentRect.width();
		const double scaleY = pageRect.height() / contentRect.height();
		const double scale  = std::min(scaleX, scaleY);

		const double targetW = contentRect.width()  * scale;
		const double targetH = contentRect.height() * scale;
		const double offX = (pageRect.width()  - targetW) / 2.0;
		const double offY = (pageRect.height() - targetH) / 2.0;

		const QRectF targetRect(pageRect.x() + offX, pageRect.y() + offY, targetW, targetH);
		scene->render(&painter, targetRect, contentRect);
	} else {
		// Actual size: map scene units to physical mm
		const double mmPerUnit = mmPerDocumentUnit();
		const double dpi       = printer->resolution();
		const double pxPerMm   = dpi / 25.4;
		const double pxPerUnit = mmPerUnit * pxPerMm;

		const double targetW = contentRect.width()  * pxPerUnit;
		const double targetH = contentRect.height() * pxPerUnit;

		// Centre on page (may clip if larger than page)
		const double offX = (pageRect.width()  - targetW) / 2.0;
		const double offY = (pageRect.height() - targetH) / 2.0;

		const QRectF targetRect(pageRect.x() + offX, pageRect.y() + offY, targetW, targetH);
		scene->render(&painter, targetRect, contentRect);
	}

	// Light border around page area
	painter.setPen(QPen(Qt::lightGray, 0));
	painter.setBrush(Qt::NoBrush);
	painter.drawRect(pageRect.adjusted(1, 1, -1, -1));

	// Title text
	QString title = currentPath_.isEmpty() ? QStringLiteral("Untitled") : QFileInfo(currentPath_).fileName();
	painter.setPen(Qt::darkGray);
	QFont f = painter.font();
	f.setPointSize(8);
	painter.setFont(f);
	painter.drawText(QPointF(pageRect.x() + 4, pageRect.y() + 12), title);

	painter.end();
}

void MainWindow::printDesign() {
	if (!preview_ || !preview_->scene()) {
		statusBar()->showMessage(QStringLiteral("No design to print."), 5000);
		return;
	}

	const int scaleChoice = askScaleToFit(this);
	if (scaleChoice < 0) return;
	const bool scaleToFit = (scaleChoice == 1);

	QPrinter printer(QPrinter::HighResolution);
	printer.setPageOrientation(QPageLayout::Landscape);

	QPrintDialog dlg(&printer, this);
	dlg.setWindowTitle(QStringLiteral("Print Design"));
	if (dlg.exec() != QDialog::Accepted)
		return;

	const QRectF content = workAreaRect();
	renderSceneToPrinter(preview_->scene(), content, &printer, scaleToFit);
	statusBar()->showMessage(QStringLiteral("Design sent to printer."), 3000);
}

void MainWindow::printPreviewDesign() {
	if (!preview_ || !preview_->scene()) {
		statusBar()->showMessage(QStringLiteral("No design to preview."), 5000);
		return;
	}

	const int scaleChoice = askScaleToFit(this);
	if (scaleChoice < 0) return;
	const bool scaleToFit = (scaleChoice == 1);
	const QRectF content  = workAreaRect();

	QPrinter printer(QPrinter::HighResolution);
	printer.setPageOrientation(QPageLayout::Landscape);

	QPrintPreviewDialog dlg(&printer, this);
	dlg.setWindowTitle(QStringLiteral("Print Preview - Design"));
	dlg.resize(900, 650);

	connect(&dlg, &QPrintPreviewDialog::paintRequested, this,
			[this, content, scaleToFit](QPrinter *p) {
		renderSceneToPrinter(preview_->scene(), content, p, scaleToFit);
	});

	dlg.exec();
}

void MainWindow::printToolpath() {
	if (!currentGcodePreviewView_ || !currentGcodePreviewView_->scene()) {
		statusBar()->showMessage(QStringLiteral("No toolpath preview available. Open Process Job first."), 3000);
		return;
	}

	const int scaleChoice = askScaleToFit(this);
	if (scaleChoice < 0) return;
	const bool scaleToFit = (scaleChoice == 1);

	QPrinter printer(QPrinter::HighResolution);
	printer.setPageOrientation(QPageLayout::Landscape);

	QPrintDialog dlg(&printer, this);
	dlg.setWindowTitle(QStringLiteral("Print Toolpath"));
	if (dlg.exec() != QDialog::Accepted)
		return;

	const QRectF content = currentGcodePreviewView_->scene()->sceneRect();
	renderSceneToPrinter(currentGcodePreviewView_->scene(), content, &printer, scaleToFit);
	statusBar()->showMessage(QStringLiteral("Toolpath sent to printer."), 3000);
}

void MainWindow::printPreviewToolpath() {
	if (!currentGcodePreviewView_ || !currentGcodePreviewView_->scene()) {
		statusBar()->showMessage(QStringLiteral("No toolpath preview available. Open Process Job first."), 3000);
		return;
	}

	const int scaleChoice = askScaleToFit(this);
	if (scaleChoice < 0) return;
	const bool scaleToFit = (scaleChoice == 1);
	const QRectF content  = currentGcodePreviewView_->scene()->sceneRect();

	QPrinter printer(QPrinter::HighResolution);
	printer.setPageOrientation(QPageLayout::Landscape);

	QPrintPreviewDialog dlg(&printer, this);
	dlg.setWindowTitle(QStringLiteral("Print Preview - Toolpath"));
	dlg.resize(900, 650);

	connect(&dlg, &QPrintPreviewDialog::paintRequested, this,
			[this, content, scaleToFit](QPrinter *p) {
		renderSceneToPrinter(currentGcodePreviewView_->scene(), content, p, scaleToFit);
	});

	dlg.exec();
}

void MainWindow::printGcodeText(const QString &gcode) {
	if (gcode.trimmed().isEmpty()) {
		statusBar()->showMessage(QStringLiteral("No G-code to print."), 5000);
		return;
	}

	QPrinter printer(QPrinter::HighResolution);
	printer.setPageOrientation(QPageLayout::Portrait);

	QPrintPreviewDialog dlg(&printer, this);
	dlg.setWindowTitle(QStringLiteral("Print Preview - G-code"));
	dlg.resize(900, 650);

	connect(&dlg, &QPrintPreviewDialog::paintRequested, this,
			[this, &gcode](QPrinter *p) {
		QTextDocument doc;
		QFont mono(QStringLiteral("Courier New"), 8);
		mono.setStyleHint(QFont::Monospace);
		doc.setDefaultFont(mono);

		const int lineCount = gcode.count('\n') + 1;
		QString title = currentPath_.isEmpty()
			? QStringLiteral("Untitled")
			: QFileInfo(currentPath_).fileName();
		QString header = QStringLiteral("File: %1  |  Lines: %2  |  %3\n\n")
			.arg(title)
			.arg(lineCount)
			.arg(QDateTime::currentDateTime().toString(Qt::ISODate));

		doc.setPlainText(header + gcode);
		doc.setPageSize(QSizeF(p->pageLayout().paintRect(QPageLayout::Point).size()));
		doc.print(p);
	});

	dlg.exec();
}

#else

void MainWindow::renderSceneToPrinter(QGraphicsScene *, const QRectF &, QPrinter *, bool) {
}

void MainWindow::printDesign() {
	statusBar()->showMessage(QStringLiteral("Printing is not supported on Android."), 3000);
}

void MainWindow::printPreviewDesign() {
	statusBar()->showMessage(QStringLiteral("Print preview is not supported on Android."), 3000);
}

void MainWindow::printToolpath() {
	statusBar()->showMessage(QStringLiteral("Toolpath printing is not supported on Android."), 3000);
}

void MainWindow::printPreviewToolpath() {
	statusBar()->showMessage(QStringLiteral("Toolpath print preview is not supported on Android."), 3000);
}

void MainWindow::printGcodeText(const QString &) {
	statusBar()->showMessage(QStringLiteral("G-code printing is not supported on Android."), 3000);
}

#endif
