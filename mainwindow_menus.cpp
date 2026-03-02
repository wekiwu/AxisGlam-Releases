// Menu and action creation for MainWindow
// Extracted from main.cpp to improve compilation performance

#include "mainwindow.h"
#include "auxiliary_dock_widget.h"
#include "height_map_compartment.h"
#include "license_manager.h"
#include "license_dialog.h"

// Icon helpers
#include "icons_helpers.h"
#include "shortcut_overlay.h"
#include "ruida_emulator.h"

// Qt includes for actions and menus
#include <QAction>
#include <QActionGroup>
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
#include <QGroupBox>
#include <QCheckBox>
#include <QDialogButtonBox>
#include <QColorDialog>
#include <QStyle>
#include <QProcess>
#include <QDir>
#include <QDesktopServices>
#include <QUrl>
#include <QFormLayout>
#include <QStandardPaths>
#include <QSaveFile>
#include <QPrinter>
#include <QPrintDialog>
#include <QPrintPreviewDialog>
#include <QTextDocument>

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



		importIntoLayerAction_ = new QAction("Import &SVG Into New Layer…", this);

		importIntoLayerAction_->setIcon(makeImportIcon(palette().color(QPalette::Highlight), palette().color(QPalette::WindowText)));

		importIntoLayerAction_->setToolTip("Import an SVG into a new layer");

		connect(importIntoLayerAction_, &QAction::triggered, this, [this]() { importSvgIntoNewLayer(); });



		importImageIntoLayerAction_ = new QAction("Import &Image Into New Layer…", this);

		importImageIntoLayerAction_->setIcon(makeImageIcon(palette().color(QPalette::Highlight), palette().color(QPalette::WindowText)));

		importImageIntoLayerAction_->setToolTip("Import an image into a new layer (for engraving or tracing)");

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

		connect(exportGcodeAction_, &QAction::triggered, this, &MainWindow::exportGcode);



		exportBatchGcodeCsvAction_ = new QAction("Export Batch G-code (&CSV)…", this);

		exportBatchGcodeCsvAction_->setIcon(makeExportIcon(palette().color(QPalette::Highlight), palette().color(QPalette::WindowText)));

		connect(exportBatchGcodeCsvAction_, &QAction::triggered, this, &MainWindow::exportBatchGcodeCsv);



		processJobAction_ = new QAction("&Process Job…", this);

		processJobAction_->setIcon(makePlayIcon(palette().color(QPalette::Highlight), palette().color(QPalette::WindowText)));

		processJobAction_->setToolTip("Preview and send the current job");

		connect(processJobAction_, &QAction::triggered, this, &MainWindow::processJob);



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
		undoHistoryAction_ = new QAction("Undo &History...", this);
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

		alignLeftAction_->setEnabled(false);

		connect(alignLeftAction_, &QAction::triggered, this, [this] { alignSelection(AlignOp::Left); });



		alignHCenterAction_ = new QAction("Align &Horizontal Center", this);

		alignHCenterAction_->setIcon(makeAlignIcon(AlignOp::HCenter, alignAccent, alignStroke));

		alignHCenterAction_->setEnabled(false);

		connect(alignHCenterAction_, &QAction::triggered, this, [this] { alignSelection(AlignOp::HCenter); });



		alignRightAction_ = new QAction("Align &Right", this);

		alignRightAction_->setIcon(makeAlignIcon(AlignOp::Right, alignAccent, alignStroke));

		alignRightAction_->setEnabled(false);

		connect(alignRightAction_, &QAction::triggered, this, [this] { alignSelection(AlignOp::Right); });



		alignTopAction_ = new QAction("Align &Top", this);

		alignTopAction_->setIcon(makeAlignIcon(AlignOp::Top, alignAccent, alignStroke));

		alignTopAction_->setEnabled(false);

		connect(alignTopAction_, &QAction::triggered, this, [this] { alignSelection(AlignOp::Top); });



		alignVCenterAction_ = new QAction("Align &Vertical Center", this);

		alignVCenterAction_->setIcon(makeAlignIcon(AlignOp::VCenter, alignAccent, alignStroke));

		alignVCenterAction_->setEnabled(false);

		connect(alignVCenterAction_, &QAction::triggered, this, [this] { alignSelection(AlignOp::VCenter); });



		alignBottomAction_ = new QAction("Align &Bottom", this);

		alignBottomAction_->setIcon(makeAlignIcon(AlignOp::Bottom, alignAccent, alignStroke));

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
			// Filled intersection area
			QPainterPath rp, cp;
			rp.addRect(QRectF(1, 3, 11, 12));
			cp.addEllipse(QRectF(5, 1, 12, 12));
			ip.setPen(Qt::NoPen);
			ip.setBrush(QColor(toolbarAccent.red(), toolbarAccent.green(), toolbarAccent.blue(), 120));
			ip.drawPath(rp.intersected(cp));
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



		generateOrnamentAction_ = new QAction("&Ornament…", this);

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

			layout->addWidget(startupGroup);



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

			s.setValue("ui/fullPixmapOnDemand", fullPixmapCheck->isChecked());



			if (defaultNewDocOnStartupAction_) {

				QSignalBlocker b(defaultNewDocOnStartupAction_);

				defaultNewDocOnStartupAction_->setChecked(startupNewDocCheck->isChecked());

			}

			if (preview_) {

				preview_->setFullPixmapOnDemand(fullPixmapCheck->isChecked());

			}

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



		toggleAiToolsDockAction_ = new QAction("Show &AI Tools", this);

		toggleAiToolsDockAction_->setCheckable(true);

		toggleAiToolsDockAction_->setChecked(false);

		toggleShapeLibraryDockAction_ = new QAction("Show Shape &Library", this);

		toggleShapeLibraryDockAction_->setCheckable(true);

		toggleShapeLibraryDockAction_->setChecked(false);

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



		// ============================================================

		// FILE MENU - Core document operations

		// ============================================================

		auto *fileMenu = menuBar()->addMenu("&File");

		if (showStartScreenAction_) fileMenu->addAction(showStartScreenAction_);
		if (newAction_) fileMenu->addAction(newAction_);

		if (openAction_) fileMenu->addAction(openAction_);

		if (openGcodeProcessAction_) fileMenu->addAction(openGcodeProcessAction_);

		recentFilesMenu_ = fileMenu->addMenu("Open &Recent");

		connect(recentFilesMenu_, &QMenu::aboutToShow, this, [this]() {

			updateRecentFilesMenu();

		});

		fileMenu->addSeparator();

		if (saveAction_) fileMenu->addAction(saveAction_);

		if (saveAsAction_) fileMenu->addAction(saveAsAction_);

		fileMenu->addSeparator();

		{

			auto *importMenu = fileMenu->addMenu("&Import");

			if (importIntoLayerAction_) importMenu->addAction(importIntoLayerAction_);

			if (importImageIntoLayerAction_) importMenu->addAction(importImageIntoLayerAction_);

		}

		{

			auto *exportMenu = fileMenu->addMenu("&Export");

			if (exportGcodeAction_) exportMenu->addAction(exportGcodeAction_);

			if (exportBatchGcodeCsvAction_) exportMenu->addAction(exportBatchGcodeCsvAction_);

			exportMenu->addSeparator();

			if (exportSvgTextOutlinedAction_) exportMenu->addAction(exportSvgTextOutlinedAction_);

			if (exportDspInterchangeAction_) exportMenu->addAction(exportDspInterchangeAction_);

			if (uploadDspAction_) exportMenu->addAction(uploadDspAction_);

		}

		fileMenu->addSeparator();

		if (printDesignAction_) fileMenu->addAction(printDesignAction_);
		if (printPreviewDesignAction_) fileMenu->addAction(printPreviewDesignAction_);

		fileMenu->addSeparator();

		auto *exitAction = exitAction_ = new QAction("E&xit", this);

		exitAction->setShortcut(QKeySequence::Quit);

		connect(exitAction, &QAction::triggered, this, &QWidget::close);

		fileMenu->addAction(exitAction);



		// ============================================================

		// EDIT MENU - Standard editing operations

		// ============================================================

		auto *editMenu = menuBar()->addMenu("&Edit");

		if (undoAction_) editMenu->addAction(undoAction_);

		if (redoAction_) editMenu->addAction(redoAction_);

		if (undoHistoryAction_) {
			editMenu->addSeparator();
			editMenu->addAction(undoHistoryAction_);
		}

		editMenu->addSeparator();

		if (copyAction_) editMenu->addAction(copyAction_);

		if (pasteAction_) editMenu->addAction(pasteAction_);

		if (pasteInPlaceAction_) editMenu->addAction(pasteInPlaceAction_);

		if (deleteSelectionAction_) editMenu->addAction(deleteSelectionAction_);

		if (selectAllAction_) editMenu->addAction(selectAllAction_);

		editMenu->addSeparator();

		if (groupAction_) editMenu->addAction(groupAction_);

		if (ungroupAction_) editMenu->addAction(ungroupAction_);

		if (this->preferencesAction_) {

			editMenu->addSeparator();

			editMenu->addAction(this->preferencesAction_);

		}



		// ============================================================

		// DESIGN MENU - Shape creation, modification, arrangement

		// ============================================================

		auto *designMenu = menuBar()->addMenu("&Design");



		// Draw submenu

		{

			auto *shapesMenu = designMenu->addMenu("&Draw");

			if (toolRectAction_) shapesMenu->addAction(toolRectAction_);

			if (toolCircleAction_) shapesMenu->addAction(toolCircleAction_);

			if (toolLineAction_) shapesMenu->addAction(toolLineAction_);

			if (addPolygonAction_) shapesMenu->addAction(addPolygonAction_);

			shapesMenu->addSeparator();

			if (toolTextAction_) shapesMenu->addAction(toolTextAction_);

			if (toolPencilAction_) shapesMenu->addAction(toolPencilAction_);

		}



		designMenu->addSeparator();



		// Transform submenu

		{

			auto *transformMenu = designMenu->addMenu("&Transform");

			if (resizeSelectionAction_) transformMenu->addAction(resizeSelectionAction_);

			if (rotateSelectionAction_) transformMenu->addAction(rotateSelectionAction_);

			transformMenu->addSeparator();

			if (rotate90CwAction_) transformMenu->addAction(rotate90CwAction_);

			if (rotate90CcwAction_) transformMenu->addAction(rotate90CcwAction_);

			transformMenu->addSeparator();

			if (flipHorizontalAction_) transformMenu->addAction(flipHorizontalAction_);

			if (flipVerticalAction_) transformMenu->addAction(flipVerticalAction_);

			transformMenu->addSeparator();

			if (arrayCopyAction_) transformMenu->addAction(arrayCopyAction_);

			if (autoArrangeAction_) transformMenu->addAction(autoArrangeAction_);

		}



		// Align submenu

		{

			auto *alignMenu = designMenu->addMenu("&Align");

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

		}



		// Arrange (Z-order)

		{

			auto *arrangeMenu = designMenu->addMenu("&Arrange");

			if (bringForwardAction_) arrangeMenu->addAction(bringForwardAction_);

			if (sendBackwardAction_) arrangeMenu->addAction(sendBackwardAction_);

			if (bringToFrontAction_) arrangeMenu->addAction(bringToFrontAction_);

			if (sendToBackAction_) arrangeMenu->addAction(sendToBackAction_);

		}



		designMenu->addSeparator();



		// Path operations

		{

			auto *pathMenu = designMenu->addMenu("&Path");

			if (offsetSelectionAction_) pathMenu->addAction(offsetSelectionAction_);

			if (addTabsAction_) pathMenu->addAction(addTabsAction_);

			pathMenu->addSeparator();

			if (boolUnionAction_) pathMenu->addAction(boolUnionAction_);

			if (boolSubtractAction_) pathMenu->addAction(boolSubtractAction_);

			if (boolIntersectAction_) pathMenu->addAction(boolIntersectAction_);

			if (cropToShapeAction_) pathMenu->addAction(cropToShapeAction_);

			pathMenu->addSeparator();

			if (releasePathAction_) pathMenu->addAction(releasePathAction_);

			if (breakApartPathAction_) pathMenu->addAction(breakApartPathAction_);

			if (reversePathAction_) pathMenu->addAction(reversePathAction_);

			pathMenu->addSeparator();

			if (weldJoinAction_) pathMenu->addAction(weldJoinAction_);

			if (joinPathsAction_) pathMenu->addAction(joinPathsAction_);

			if (weldCloseOpenPathsAction_) pathMenu->addAction(weldCloseOpenPathsAction_);

		}



		// Image operations

		{

			auto *imageMenu = designMenu->addMenu("&Image");

			if (traceImageAction_) imageMenu->addAction(traceImageAction_);

			if (alphaOutlineAction_) imageMenu->addAction(alphaOutlineAction_);

			imageMenu->addSeparator();

			if (aiRemoveBackgroundAction_) imageMenu->addAction(aiRemoveBackgroundAction_);

			if (aiUpscaleImage2xAction_) imageMenu->addAction(aiUpscaleImage2xAction_);

			imageMenu->addSeparator();

			if (generateSquiggleCamAction_) imageMenu->addAction(generateSquiggleCamAction_);

			imageMenu->addSeparator();

			if (maskImageWithSelectionAction_) imageMenu->addAction(maskImageWithSelectionAction_);

			if (clearImageMaskAction_) imageMenu->addAction(clearImageMaskAction_);

		}



		// Text operations

		{

			auto *textMenu = designMenu->addMenu("Te&xt");

			if (textOnPathAction_) textMenu->addAction(textOnPathAction_);

			if (variableTextAction_) textMenu->addAction(variableTextAction_);

			textMenu->addSeparator();

			if (textToOutlineAction_) textMenu->addAction(textToOutlineAction_);

		}



		designMenu->addSeparator();

		if (resizeDocumentAction_) designMenu->addAction(resizeDocumentAction_);



		// ============================================================

		// GENERATE MENU - Parametric shape generators

		// ============================================================

		auto *generateMenu = menuBar()->addMenu("&Generate");



		// ---- Boxes & Enclosures ----

		{

			auto *boxesMenu = generateMenu->addMenu("&Boxes && Enclosures");

			if (generateBoxAction_) boxesMenu->addAction(generateBoxAction_);

			if (generateCardboardBoxAction_) boxesMenu->addAction(generateCardboardBoxAction_);

			if (generateHingedLidBoxAction_) boxesMenu->addAction(generateHingedLidBoxAction_);

			if (generateSlidingLidBoxAction_) boxesMenu->addAction(generateSlidingLidBoxAction_);

			if (generateElectronicsEnclosureAction_) boxesMenu->addAction(generateElectronicsEnclosureAction_);

			if (generateLampBoxAction_) boxesMenu->addAction(generateLampBoxAction_);

			if (generateStorageBinAction_) boxesMenu->addAction(generateStorageBinAction_);

			if (generateDividerTrayAction_) boxesMenu->addAction(generateDividerTrayAction_);

			if (generateGridfinityAction_) boxesMenu->addAction(generateGridfinityAction_);

		}



		// ---- Gears & Mechanical ----

		{

			auto *mechMenu = generateMenu->addMenu("&Gears && Mechanical");

			if (showGearAnimatorAction_) mechMenu->addAction(showGearAnimatorAction_);

			if (generatePlanetaryGearAction_) mechMenu->addAction(generatePlanetaryGearAction_);

			if (generateGearTrainSolverAction_) mechMenu->addAction(generateGearTrainSolverAction_);

			mechMenu->addSeparator();

			if (generateBearingAction_) mechMenu->addAction(generateBearingAction_);

			if (generateShaftAction_) mechMenu->addAction(generateShaftAction_);

			if (generateCamProfileAction_) mechMenu->addAction(generateCamProfileAction_);

			if (generatePulleyAction_) mechMenu->addAction(generatePulleyAction_);

			if (generateSpoolAction_) mechMenu->addAction(generateSpoolAction_);

			if (generateFlexureSpringAction_) mechMenu->addAction(generateFlexureSpringAction_);

		}



		// ---- Joinery ----

		{

			auto *joineryMenu = generateMenu->addMenu("&Joinery");

			if (generateDovetailJointAction_) joineryMenu->addAction(generateDovetailJointAction_);

			if (generateSlotTabJointAction_) joineryMenu->addAction(generateSlotTabJointAction_);

			if (generateCrossLapJointAction_) joineryMenu->addAction(generateCrossLapJointAction_);

			if (generateLivingHingeAction_) joineryMenu->addAction(generateLivingHingeAction_);

			if (generateMountingPlateAction_) joineryMenu->addAction(generateMountingPlateAction_);

		}



		generateMenu->addSeparator();



		// ---- Displays & Fixtures ----

		{

			auto *displaysMenu = generateMenu->addMenu("&Displays && Fixtures");

			if (generateShelfAction_) displaysMenu->addAction(generateShelfAction_);

			if (generatePictureFrameAction_) displaysMenu->addAction(generatePictureFrameAction_);

			if (generateEaselAction_) displaysMenu->addAction(generateEaselAction_);

			if (generateLaptopStandAction_) displaysMenu->addAction(generateLaptopStandAction_);

			if (generatePhoneStandAction_) displaysMenu->addAction(generatePhoneStandAction_);

			if (generateWallHookAction_) displaysMenu->addAction(generateWallHookAction_);

			if (generatePegboardAction_) displaysMenu->addAction(generatePegboardAction_);

			if (generateConsolePanelAction_) displaysMenu->addAction(generateConsolePanelAction_);

			if (generateNameplateAction_) displaysMenu->addAction(generateNameplateAction_);

			if (generateClockFaceAction_) displaysMenu->addAction(generateClockFaceAction_);

		}



		// ---- Patterns & Decorative ----

		{

			auto *patternsMenu = generateMenu->addMenu("&Patterns && Decorative");

			if (generateSpirographAction_) patternsMenu->addAction(generateSpirographAction_);

			if (generateHoneycombAction_) patternsMenu->addAction(generateHoneycombAction_);

			if (generateWaveLatticeAction_) patternsMenu->addAction(generateWaveLatticeAction_);

			if (generateVoronoiAction_) patternsMenu->addAction(generateVoronoiAction_);

			if (generateCelticKnotAction_) patternsMenu->addAction(generateCelticKnotAction_);

			if (generateMandalaAction_) patternsMenu->addAction(generateMandalaAction_);

			if (generateFractalAction_) patternsMenu->addAction(generateFractalAction_);

			if (generateMazeAction_) patternsMenu->addAction(generateMazeAction_);

			if (generateCoasterAction_) patternsMenu->addAction(generateCoasterAction_);

		}



		// ---- Ornaments ----

		{

			auto *ornamentsMenu = generateMenu->addMenu("&Ornaments");

			if (generateOrnamentAction_) ornamentsMenu->addAction(generateOrnamentAction_);

			if (generateSnowflakeAction_) ornamentsMenu->addAction(generateSnowflakeAction_);

			if (generateInterlockingBaubleAction_) ornamentsMenu->addAction(generateInterlockingBaubleAction_);

			if (generateShadowBoxOrnamentAction_) ornamentsMenu->addAction(generateShadowBoxOrnamentAction_);

			if (generateNameOrnamentAction_) ornamentsMenu->addAction(generateNameOrnamentAction_);

			if (generateGeometricStarAction_) ornamentsMenu->addAction(generateGeometricStarAction_);

			if (generateChristmasTree3dAction_) ornamentsMenu->addAction(generateChristmasTree3dAction_);

			if (generateArticulatedFigureAction_) ornamentsMenu->addAction(generateArticulatedFigureAction_);

			if (generateWreathAction_) ornamentsMenu->addAction(generateWreathAction_);

			if (generateNestingOrnamentAction_) ornamentsMenu->addAction(generateNestingOrnamentAction_);

			if (generateGeodesicOrnamentAction_) ornamentsMenu->addAction(generateGeodesicOrnamentAction_);

		}



		generateMenu->addSeparator();



		// ---- Codes & Labels ----

		{

			auto *codesMenu = generateMenu->addMenu("&Codes && Labels");

			if (generateQrCodeAction_) codesMenu->addAction(generateQrCodeAction_);

			if (generateBarcodeAction_) codesMenu->addAction(generateBarcodeAction_);

			if (generateDataMatrixAction_) codesMenu->addAction(generateDataMatrixAction_);

			if (generateAztecAction_) codesMenu->addAction(generateAztecAction_);

			if (generateMicroQrAction_) codesMenu->addAction(generateMicroQrAction_);

			codesMenu->addSeparator();

			if (generateMapSignAction_) codesMenu->addAction(generateMapSignAction_);

			if (generateStencilTextAction_) codesMenu->addAction(generateStencilTextAction_);

		}



		// ---- Fun & Games ----

		{

			auto *funMenu = generateMenu->addMenu("&Fun && Games");

			if (generatePuzzleAction_) funMenu->addAction(generatePuzzleAction_);

			if (generateDiceTowerAction_) funMenu->addAction(generateDiceTowerAction_);

		}



		generateMenu->addSeparator();



		// ---- Testing & Calibration ----

		{

			auto *testMenu = generateMenu->addMenu("&Testing && Calibration");

			if (generateKerfTestAction_) testMenu->addAction(generateKerfTestAction_);

			if (generateMaterialTestAction_) testMenu->addAction(generateMaterialTestAction_);

			if (generateRulerScaleAction_) testMenu->addAction(generateRulerScaleAction_);

			if (generate3dSlicesAction_) testMenu->addAction(generate3dSlicesAction_);

		}



		// ============================================================

		// VIEW MENU - Display and panel control

		// ============================================================

		auto *viewMenu = menuBar()->addMenu("&View");

		if (zoomInAction_) viewMenu->addAction(zoomInAction_);

		if (zoomOutAction_) viewMenu->addAction(zoomOutAction_);

		if (zoomResetAction_) viewMenu->addAction(zoomResetAction_);

		if (zoomFitAction_) viewMenu->addAction(zoomFitAction_);

		viewMenu->addSeparator();

		if (toggle3dViewAction_) viewMenu->addAction(toggle3dViewAction_);

		viewMenu->addSeparator();

		{

			auto *gridSnapMenu = viewMenu->addMenu("&Grid && Snap");

			if (showGridAction_) gridSnapMenu->addAction(showGridAction_);

			if (gridSettingsAction_) gridSnapMenu->addAction(gridSettingsAction_);

			gridSnapMenu->addSeparator();

			if (snapAction_) gridSnapMenu->addAction(snapAction_);

			if (snapToObjectsAction_) gridSnapMenu->addAction(snapToObjectsAction_);

		}

		{

			auto *guidesMenu = viewMenu->addMenu("&Rulers && Guides");

			if (showRulersAction_) guidesMenu->addAction(showRulersAction_);

			if (showGuidesAction_) guidesMenu->addAction(showGuidesAction_);

			if (clearGuidesAction_) guidesMenu->addAction(clearGuidesAction_);

		}

		if (showKerfPreviewAction_) viewMenu->addAction(showKerfPreviewAction_);

		if (showPathOrderAction_) viewMenu->addAction(showPathOrderAction_);

		if (lighterCanvasAction_) viewMenu->addAction(lighterCanvasAction_);

		viewMenu->addSeparator();

		{

			auto *unitsMenu = viewMenu->addMenu("&Units");

			if (unitsMmAction_) unitsMenu->addAction(unitsMmAction_);

			if (unitsInAction_) unitsMenu->addAction(unitsInAction_);

		}

		viewMenu->addSeparator();

		{

			auto *panelsMenu = viewMenu->addMenu("&Panels");

			// Design panels (always useful)

			if (toggleToolsBarAction_) panelsMenu->addAction(toggleToolsBarAction_);

			if (toggleOperationsDockAction_) panelsMenu->addAction(toggleOperationsDockAction_);

			if (toggleMaterialsDockAction_) panelsMenu->addAction(toggleMaterialsDockAction_);

			if (togglePropertiesDockAction_) panelsMenu->addAction(togglePropertiesDockAction_);

			panelsMenu->addSeparator();

			// Machine/Job panels

			if (toggleCameraDockAction_) panelsMenu->addAction(toggleCameraDockAction_);

			{

				auto *machineControlMenu = panelsMenu->addMenu("Machine Control");

				if (toggleGrblConnectionDockAction_) machineControlMenu->addAction(toggleGrblConnectionDockAction_);

				if (toggleGrblMovementDockAction_) machineControlMenu->addAction(toggleGrblMovementDockAction_);

				if (toggleGrblQueueDockAction_) machineControlMenu->addAction(toggleGrblQueueDockAction_);

				if (toggleGrblConsoleDockAction_) machineControlMenu->addAction(toggleGrblConsoleDockAction_);

			}

			panelsMenu->addSeparator();

			// Special panels

			if (toggleAiToolsDockAction_) panelsMenu->addAction(toggleAiToolsDockAction_);

			if (toggle3dControlsDockAction_) panelsMenu->addAction(toggle3dControlsDockAction_);

			if (toggleShapeLibraryDockAction_) panelsMenu->addAction(toggleShapeLibraryDockAction_);

			if (toggleAuxiliaryDockAction_) panelsMenu->addAction(toggleAuxiliaryDockAction_);

			if (resetPanelsLayoutAction_) {

				panelsMenu->addSeparator();

				panelsMenu->addAction(resetPanelsLayoutAction_);

			}

		}

		if (!resetCanvasCompartmentsAction_) {
			resetCanvasCompartmentsAction_ = new QAction("Reset Canvas Compartments", this);
			connect(resetCanvasCompartmentsAction_, &QAction::triggered, this, [this]() {
				if (compartmentManager_) {
					compartmentManager_->resetAllCompartments();
				}
			});
		}
		viewMenu->addSeparator();

		// Height Map compartment toggle
		if (!toggleHeightMapAction_) {
			toggleHeightMapAction_ = new QAction("&Height Map", this);
			toggleHeightMapAction_->setCheckable(true);
			toggleHeightMapAction_->setChecked(false);
			connect(toggleHeightMapAction_, &QAction::toggled, this, [this](bool on) {
				if (heightMapCompartment_) {
					heightMapCompartment_->setVisible(on);
					if (on) heightMapCompartment_->raise();
				}
			});
		}
		viewMenu->addAction(toggleHeightMapAction_);

		if (toggleCrossTabViewerPaneAction_) {
			viewMenu->addAction(toggleCrossTabViewerPaneAction_);
		}

		viewMenu->addAction(resetCanvasCompartmentsAction_);



		// ============================================================

		// LASER MENU - Machine control and job execution

		// ============================================================

		auto *laserMenu = menuBar()->addMenu("&Laser");

		if (selectMachineAction_) laserMenu->addAction(selectMachineAction_);

		if (manageMachinesAction_) laserMenu->addAction(manageMachinesAction_);

		if (rotarySetupWizardAction_) laserMenu->addAction(rotarySetupWizardAction_);

		if (firmwareUpdateAction_) laserMenu->addAction(firmwareUpdateAction_);

		laserMenu->addSeparator();

		if (processJobAction_) laserMenu->addAction(processJobAction_);

		if (exportGcodeAction_) laserMenu->addAction(exportGcodeAction_);

		laserMenu->addSeparator();

		if (frameXtoolWifiAction_) laserMenu->addAction(frameXtoolWifiAction_);
	if (frameSelectionAction_) laserMenu->addAction(frameSelectionAction_);
	if (frameAllAction_) laserMenu->addAction(frameAllAction_);
	if (frameOutlineAction_) laserMenu->addAction(frameOutlineAction_);

		laserMenu->addSeparator();
		if (emergencyStopAction_) laserMenu->addAction(emergencyStopAction_);

		if (grblSettingsViewerAction_) laserMenu->addAction(grblSettingsViewerAction_);

		laserMenu->addSeparator();
		if (toggleRuidaEmulatorAction_) laserMenu->addAction(toggleRuidaEmulatorAction_);

		laserMenu->addSeparator();
		if (print3dAction_) laserMenu->addAction(print3dAction_);
		if (auto *d3d = findChild<QAction*>(QStringLiteral("design3dAction")))
			laserMenu->addAction(d3d);
		if (auto *ext3d = findChild<QAction*>(QStringLiteral("extrudeTo3dAction")))
			laserMenu->addAction(ext3d);

		// ============================================================

		// HELP MENU

		// ============================================================

		auto *helpMenu = menuBar()->addMenu("&Help");

	// Keyboard Shortcuts action
	auto *keyboardShortcutsAction = keyboardShortcutsAction_ = new QAction("Keyboard &Shortcuts...", this);
	keyboardShortcutsAction->setShortcut(QKeySequence("?"));
	connect(keyboardShortcutsAction, &QAction::triggered, this, [this]() {
		ShortcutOverlay overlay(this);
		overlay.exec();
	});
	helpMenu->addAction(keyboardShortcutsAction);
	if (quickStartAction_) helpMenu->addAction(quickStartAction_);
	auto *restartTourAction = new QAction(QStringLiteral("Restart &Onboarding Tour"), this);
	connect(restartTourAction, &QAction::triggered, this, [this] {
		QSettings s;
		s.remove(QStringLiteral("Onboarding/tourCompleted"));
		showStartupWorkflow(true);
	});
	helpMenu->addAction(restartTourAction);
	helpMenu->addSeparator();

	// Documentation & support links
	auto *docsAction = new QAction(QStringLiteral("&Documentation"), this);
	connect(docsAction, &QAction::triggered, this, []() {
		QDesktopServices::openUrl(QUrl(QStringLiteral("https://docs.axisglam.com")));
	});
	helpMenu->addAction(docsAction);

	auto *supportAction = new QAction(QStringLiteral("Contact &Support"), this);
	connect(supportAction, &QAction::triggered, this, []() {
		QDesktopServices::openUrl(QUrl(QStringLiteral("https://support.axisglam.com")));
	});
	helpMenu->addAction(supportAction);

	auto *reportAction = new QAction(QStringLiteral("&Report Issue"), this);
	connect(reportAction, &QAction::triggered, this, []() {
		QDesktopServices::openUrl(QUrl(QStringLiteral("https://github.com/wekiwu/Axis/issues")));
	});
	helpMenu->addAction(reportAction);

	helpMenu->addSeparator();

	// About dialog
	auto *aboutAction = new QAction(QStringLiteral("&About AxisGlam"), this);
	connect(aboutAction, &QAction::triggered, this, [this]() {
		const QString version = QCoreApplication::applicationVersion();
		const QString buildDate = QStringLiteral(__DATE__);
		const QString qtVer = QString::fromLatin1(qVersion());
		const QString arch = QSysInfo::currentCpuArchitecture();

		QMessageBox about(this);
		about.setWindowTitle(QStringLiteral("About AxisGlam"));
		about.setIconPixmap(windowIcon().pixmap(64, 64));
		about.setTextFormat(Qt::RichText);
		about.setText(QStringLiteral(
			"<h2>AxisGlam</h2>"
			"<p>Version %1<br>"
			"Built %2 &middot; Qt %3 &middot; %4</p>"
			"<p>Laser cutter & engraver design studio.<br>"
			"SVG-based 2D vector editing, raster processing,<br>"
			"G-code generation, and direct machine control.</p>"
			"<p>&copy; 2024\u20132026 AxisGlam. All rights reserved.</p>"
			"<p><a href=\"https://axisglam.com\">axisglam.com</a></p>"
		).arg(version, buildDate, qtVer, arch));
		about.exec();
	});
	helpMenu->addAction(aboutAction);

	// License Activation
	auto *licenseAction = new QAction(QStringLiteral("&License Activation..."), this);
	licenseAction->setObjectName(QStringLiteral("licenseAction"));
	connect(licenseAction, &QAction::triggered, this, [this]() {
		auto *dlg = new LicenseDialog(this);
		dlg->setAttribute(Qt::WA_DeleteOnClose);
		dlg->show();
	});
	helpMenu->addAction(licenseAction);
	helpMenu->addSeparator();

	// Hide menu bar (replaced by MenuCompartment overlay)
	menuBar()->setVisible(false);
	menuBar()->setMaximumHeight(0);

	// Ensure all shortcut-bearing actions remain active
	// (QActions need to be added to a visible widget for shortcuts to fire)
	const QList<QAction*> shortcutActions = {
		newAction_, openAction_, saveAction_, saveAsAction_,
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

		const auto &shape = structuredDoc_->shapes[idx];



		QDialog dlg(this);

		dlg.setWindowTitle(QStringLiteral("Variable Text"));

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



		auto *help = new QLabel(QStringLiteral("Placeholders: {serial} (or {n}), {date}, {time}, {datetime}, {filename}, {layer}, {id}"), &dlg);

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



		auto *previewLabel = new QLabel(&dlg);

		previewLabel->setWordWrap(true);

		outer->addWidget(previewLabel);



		auto updatePreview = [&]() {

			QString templ = templEdit->text();

			QString out = templ;

			const QDateTime now = QDateTime::currentDateTime();

			out.replace(QStringLiteral("{date}"), now.date().toString(Qt::ISODate));

			out.replace(QStringLiteral("{time}"), now.time().toString(QStringLiteral("HH:mm")));

			out.replace(QStringLiteral("{datetime}"), now.toString(Qt::ISODate));

			out.replace(QStringLiteral("{id}"), shape.id);

			QString layerName;

			if (shape.layerIndex >= 0 && shape.layerIndex < structuredDoc_->layers.size()) {

				layerName = structuredDoc_->layers[shape.layerIndex].name.trimmed();

				if (layerName.isEmpty()) layerName = QString("Layer %1").arg(shape.layerIndex + 1);

			}

			out.replace(QStringLiteral("{layer}"), layerName);

			if (!currentPath_.trimmed().isEmpty()) {

				QFileInfo fi(currentPath_);

				out.replace(QStringLiteral("{filename}"), fi.completeBaseName());

			}

			if (enabled->isChecked() && serialEnabled->isChecked()) {

				const int digits = digitsSpin->value();

				const int sampleSerial = useGlobalSerial->isChecked() ? std::max(0, varTextGlobalSerialNext_) : startSpin->value();

				const QString ns = padSerialValue(sampleSerial, digits);

				out.replace(QStringLiteral("{serial}"), ns);

				out.replace(QStringLiteral("{n}"), ns);

			}

			previewLabel->setText(QStringLiteral("Preview: %1").arg(out));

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

		QObject::connect(useGlobalSerial, &QCheckBox::toggled, &dlg, [&](bool on) {

			(void)on;

			startSpin->setEnabled(enabled->isChecked() && serialEnabled->isChecked() && !useGlobalSerial->isChecked());

			updatePreview();

		});

		QObject::connect(templEdit, &QLineEdit::textChanged, &dlg, [&](const QString &) { updatePreview(); });

		QObject::connect(startSpin, &QSpinBox::valueChanged, &dlg, [&](int) { updatePreview(); });

		QObject::connect(stepSpin, &QSpinBox::valueChanged, &dlg, [&](int) { updatePreview(); });

		QObject::connect(digitsSpin, &QSpinBox::valueChanged, &dlg, [&](int) { updatePreview(); });

		updatePreview();



		auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);

		outer->addWidget(buttons);

		QObject::connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);

		QObject::connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);

		if (dlg.exec() != QDialog::Accepted) {

			return;

		}



		laserapp::SvgDocument before = *structuredDoc_;

		laserapp::SvgDocument after = *structuredDoc_;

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
