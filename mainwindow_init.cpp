// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

// MainWindow constructor and initialization implementation
// Extracted from main.cpp

#include "pch.h"
#include "mainwindow.h"
#include "laser_controller.h"
#include "controller_registry.h"
#include "penbox.h"
#include "machine_database.h"
#include "height_map_compartment.h"
#include "license_manager.h"
#include "menu_compartment.h"
#include "height_map_overlay.h"
#include "height_map.h"
#include "height_map_scanner.h"
#include "sensor_manager.h"
#include "auxiliary_manager.h"
#include "auxiliary_dock_widget.h"

// Standard library
#include <utility>
#include <cmath>
#include <atomic>

// Qt Core
#include <QTemporaryDir>
#include <QMessageBox>
#include <QColorDialog>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QFileInfo>
#include <QBuffer>
#include <QDir>
#include <QFile>
#include <QDateTime>
#include <QMainWindow>
#include <QPlainTextEdit>
#include <QTextEdit>
#include <QAbstractItemView>
#include <QShortcut>
#include <QToolTip>
#include <QFutureWatcher>
#include <QProgressDialog>
#include <QPointer>
#include <QSharedPointer>
#include <QGraphicsDropShadowEffect>
#include <QSizePolicy>
#include <QStackedLayout>
#include <QTabWidget>
#include <QWidgetAction>
#include <QCryptographicHash>
#include <QElapsedTimer>
#include <QStandardPaths>
#include <QThread>
#include <QtConcurrent/QtConcurrentRun>
#include <QSettings>
#include <QGridLayout>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QGroupBox>
#include <QFormLayout>
#include <QCheckBox>
#include <QDoubleSpinBox>
#include <QPushButton>
#include <QSlider>
#include <QComboBox>
#include <QLineEdit>
#include <QFontComboBox>
#include <QFileDialog>
#include <QDockWidget>
#include <QTextStream>
#include <QTimer>
#include <QImage>
#include <QScrollBar>
#include <QSplitter>

// Qt Gui
#include <QtGui/QPainter>
#include <QtGui/QWheelEvent>
#include <QtGui/QMouseEvent>
#include <QtGui/QDesktopServices>
#include <QPainterPath>
#include <memory>

// Qt Network
#include <QtNetwork/QNetworkAccessManager>
#include <QtNetwork/QNetworkReply>

#if defined(LASERAPP_USE_QT_SERIALPORT) && LASERAPP_USE_QT_SERIALPORT
#include <QtSerialPort/QSerialPortInfo>
#endif

#if defined(LASERAPP_USE_ANDROID_SERIAL)
#include "android_usb_bridge.h"
#endif

// Qt Core utilities
#include <QtCore/QSet>

// Image processing
#include <QImageReader>
#include <QImageWriter>
#include <QPixmap>

// External libraries
#include <clipper2/clipper.h>

// PCH (precompiled header)
#include "pch.h"

// Project headers - core components
#include "gcode_export.h"
#include "gcode_parser.h"
#include "gcode_preview_view.h"
#include "network_helpers.h"
#include "grbl_controller.h"

// Temporarily undefine grbl_ macro to avoid conflict with GrblAutoDetector's member variable
#pragma push_macro("grbl_")
#pragma push_macro("grblQueue_")
#pragma push_macro("grblActiveJobIndex_")
#undef grbl_
#undef grblQueue_
#undef grblActiveJobIndex_
#include "grbl_auto_detector.h"
#pragma pop_macro("grblActiveJobIndex_")
#pragma pop_macro("grblQueue_")
#pragma pop_macro("grbl_")

#include "dxf_import.h"
#include "hpgl_import.h"
#include "lightburn_import.h"
#include "xcs_import.h"
#include "pdf_import.h"
#include "ai_import.h"
#include "mesh_import.h"
#include "mesh_slicer.h"

// Project headers - UI/preview
#include "gl_3d_preview_window.h"
#include "gl_3d_preview.h"
#include "material_preview_3d.h"
#include "canvas_3d_widget.h"
#include "svg_structured.h"
#include "project_serializer.h"
#include "svg_view.h"
#include "cairo_renderer.h"
#include "image_split_preview.h"
#include "data_uri_utils.h"

// Project headers - widgets and UI elements
#include "ruler_widget.h"
#include "reorderable_operations_table.h"
#include "layer_item_delegate.h"
#include "tool_palette_widget.h"
#include "welcome_dialog.h"
#include "shortcut_overlay.h"

// Project headers - utilities
#include "fiducial_detector.h"
#include "easyset_crypto.h"
#include "signed_area.h"
#include "cross2.h"
#include "app_utils.h"
#include "extract_double_param.h"
#include "tool_icon_for.h"
#include "image_to_png_data_url.h"
#include "easyset_parse.h"
#include "main_helpers.h"
#include "crash_handler.h"
#include "profiles_manager.h"
#include "pbr_material_manager.h"
#include "pbr_material_profile.h"
#include "canvas_compartment_manager.h"
#include "canvas_compartment.h"
#include "advanced_layer_properties_compartment.h"
#include "materials_library_compartment.h"
#include "machine_manager_compartment.h"
#include "machine_library_compartment.h"
#include "discovered_machines_compartment.h"
#include "machine_editor_compartment.h"
#include "ai_tools_compartment.h"
#include "machine_control_compartment.h"
#include "cam_compartment.h"
#include "monitoring_dashboard.h"
#include "remote_monitor_compartment.h"
#include "remote_monitor_server.h"
#include "fleet_manager.h"
#include "fleet_dashboard_compartment.h"
#include "production_batch.h"
#include "production_compartment.h"
#include "barcode_scanner.h"
#include "fleet_job_router.h"
#include "fleet_job_router_compartment.h"
#include "automation_pipeline.h"
#include "automation_compartment.h"
#include "probe_compartment.h"
#include "tool_library_compartment.h"
#include "work_offset_compartment.h"
#include "conveyor_controller.h"
#include "job_history.h"
#include "machine_category.h"
#include "camera_manager.h"
#include "sensor_manager.h"
#include "shape_library_panel.h"
#include "raster_toolchain.h"
#include "apply_futuristic_theme.h"
#include "clipboard_helpers.h"
#include "generator_ui_helpers.h"
#include "machine_helpers.h"
#include "slider_helpers.h"
#include "map_helpers.h"
#include "csv_helpers.h"
#include "svg_style_helpers.h"
#include "misc_helpers.h"
#include "icons_helpers.h"
#include "start_screen_helpers.h"
#include "tool_button_helpers.h"
#include "preview_helpers.h"
#include "main_parts/dialogs_chunk1.h"
#include "main_parts/offset_helpers.h"
#include "main_parts/offset_selection_helpers.h"

// Constants
static constexpr const char *kMaterialSetExtrasKey = "laserappMaterialSet";

// MainWindow constructor implementation
MainWindow::MainWindow() {

#if !defined(__ANDROID__) && !defined(Q_OS_IOS)
	// Ensure desktop builds always use the native OS title bar and controls.
	const Qt::WindowFlags desktopFlags =
		Qt::Window
		| Qt::WindowTitleHint
		| Qt::WindowSystemMenuHint
		| Qt::WindowMinimizeButtonHint
		| Qt::WindowMaximizeButtonHint
		| Qt::WindowCloseButtonHint;
	setWindowFlags(desktopFlags);
#endif

	setWindowTitle("AxisGlam - SVG Editor");

	setDockOptions(QMainWindow::AllowTabbedDocks | QMainWindow::AllowNestedDocks);



	loadMachineType();

	// Kick off async fetch of the hosted machine database (non-blocking).
	// Data will be available by the time the user opens the discovery dialog.
	MachineDatabase::instance().fetchAsync();

	// Initialize first controller session (allows multiple simultaneous connections).

	if (grblSessions_.isEmpty()) {

		createGrblSession(QStringLiteral("Controller 1"));

		grblActiveIndex_ = 0;

	}

	QWidget *floatingJogWidget = nullptr;

	// Load view settings

	{

		QSettings s("AxisGlam", "AxisGlam");

		const bool gridVisible = s.value("view/gridVisible", true).toBool();

		const double gridStep = s.value("view/gridStep", 1.0).toDouble();

		const int gridStyle = s.value("view/gridStyle", 0).toInt();

		const int gridOpacity = s.value("view/gridOpacity", 40).toInt();

		const int gridGlow = s.value("view/gridGlow", 0).toInt();

		const QColor gridColor = s.value("view/gridColor", QColor(0, 200, 220)).value<QColor>();

		// These will be applied to preview_ once it's created

		initialGridVisible_ = gridVisible;

		initialGridStep_ = (gridStep > 0.0) ? gridStep : 1.0;

		initialGridStyle_ = std::clamp(gridStyle, 0, 2);

		initialGridOpacity_ = std::clamp(gridOpacity, 0, 100);

		initialGridGlow_ = std::clamp(gridGlow, 0, 100);

		initialGridColor_ = gridColor;

		initialKerfPreview_ = s.value("view/kerfPreview", false).toBool();

		initialPathOrderVisible_ = s.value("view/pathOrderVisible", false).toBool();

		initialGuidesEnabled_ = s.value("view/guidesEnabled", true).toBool();

		initialRulersVisible_ = s.value("view/rulersVisible", true).toBool();

		initialFullPixmapOnDemand_ = s.value("ui/fullPixmapOnDemand", true).toBool();

		initialExternalPreviewsVisible_ = s.value("view/externalPreviewsVisible", true).toBool();
		initialLockAspectEnabled_ = s.value("view/lockAspectEnabled", true).toBool();
		centralWorkspaceCompanionRatio_ = qBound(0.20, s.value("ui/centralWorkspaceCompanionRatio", 0.32).toDouble(), 0.60);

		// snapDiagnostics is a developer debug feature — always off on startup.
		snapDiagnosticsEnabled_ = false;

	}



	// Keep SVG source text for load/save/serialization, but don't show it.

	editor_ = new QTextEdit(this);

	editor_->setAcceptRichText(false);

	editor_->setLineWrapMode(QTextEdit::NoWrap);

	editor_->hide();




	// --- Ruler integration ---

	canvasContainer_ = new QWidget(this);
	// Ignored size policy: canvasContainer_ fills whatever space the stack gives
	// it and never imposes a minimum on the window geometry.
	canvasContainer_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);
	canvasContainer_->setMinimumSize(1, 1);

	canvasContainer_->setAcceptDrops(true);  // Enable drag-drop for images

	QGridLayout* canvasLayout = new QGridLayout(canvasContainer_);

	canvasLayout->setSpacing(0);

	canvasLayout->setContentsMargins(0,0,0,0);

	// Row 0 (rulers) should not stretch, row 1 (canvas) takes all remaining space
	canvasLayout->setRowStretch(0, 0);
	canvasLayout->setRowStretch(1, 1);

	// Initialize compartment manager for z-order control
	compartmentManager_ = new CanvasCompartmentManager(canvasContainer_);

	// Initialize camera & sensor managers
	cameraManager_ = new laserapp::CameraManager(this);
	sensorManager_ = new laserapp::SensorManager(this);
	{
		QSettings s(QStringLiteral("AxisGlam"), QStringLiteral("AxisGlam"));
		cameraManager_->loadConfiguration(s);
		sensorManager_->loadConfiguration(s);
	}

	// Initialize height-map subsystem
	activeHeightMap_ = new laserapp::HeightMap();
	heightMapScanner_ = new laserapp::HeightMapScanner(this);

	hRuler_ = new RulerWidget(RulerWidget::Horizontal, canvasContainer_);

	vRuler_ = new RulerWidget(RulerWidget::Vertical, canvasContainer_);

	hRuler_->setObjectName(QStringLiteral("hRuler"));

	vRuler_->setObjectName(QStringLiteral("vRuler"));

	preview_ = new SvgView(canvasContainer_);

	preview_->setWorkAreaRect(QRectF(0, 0, lastGcodeSettings_.canvasWidthMm, lastGcodeSettings_.canvasHeightMm));

#ifdef Q_OS_ANDROID
	// On Android, defer fitToView until the widget has its real size (resizeEvent)
	preview_->pendingInitialFit_ = true;
#else
	preview_->fitToView();
	{
		// Guard against huge machine beds yielding a tiny startup zoom (e.g. 3%).
		const double startupZoom = preview_->transform().m11();
		if (startupZoom > 0.0 && startupZoom < 0.10) {
			preview_->resetZoom();
			const QRectF wa = preview_->workAreaRect();
			if (wa.isValid() && !wa.isEmpty()) {
				preview_->centerOn(wa.center());
			}
		}
	}
#endif

	// Load canvas background setting from preferences
	QSettings s("AxisGlam", "AxisGlam");
	bool canvasLight = s.value("view/canvasBackgroundLight", false).toBool();

	// Use lambdas here so the implementation TU doesn't require MainWindow's full definition.

	dialogs_chunk1::traceSelectedImageImpl = [this](MainWindow *mw) { if (mw) mw->traceSelectedImage(); };

	dialogs_chunk1::offsetSelectionImpl = [this](MainWindow *mw) { if (mw) mw->offsetSelection(); };

	// Apply persisted external preview visibility preference

	preview_->setExternalPreviewsVisible(initialExternalPreviewsVisible_);

	preview_->setSnapDiagnosticsEnabled(snapDiagnosticsEnabled_);

	// Set initial ruler parameters

	hRuler_->setLength(800); // will be updated on resize

	vRuler_->setLength(600);

	hRuler_->setScale(10.0); // px per mm, will be updated

	vRuler_->setScale(10.0);

	hRuler_->setVisible(initialRulersVisible_);

	vRuler_->setVisible(initialRulersVisible_);

	preview_->setGuidesEnabled(initialGuidesEnabled_);



	// --- Ruler scaling/position update ---

	auto updateRulers = [this]() {

		const QTransform t = preview_->viewportTransform();

		double pxPerMmX = std::abs(t.m11());

		double pxPerMmY = std::abs(t.m22());

		QPointF sceneAtTopLeft = preview_->mapToScene(QPoint(0,0));

		double gridStep = preview_->gridStep();

		// Get document units

		double unitToMm = 1.0;

		QString unitName = "mm";

		if (documentUnits_ == DocumentUnits::Inches) {

			unitToMm = 25.4;

			unitName = "in";

		}

		double pxPerUnitX = pxPerMmX * unitToMm;

		double pxPerUnitY = pxPerMmY * unitToMm;

		if (hRuler_) {

			hRuler_->setProperty("sceneAtTopLeft", sceneAtTopLeft.x() / unitToMm);

			hRuler_->setProperty("gridStep", gridStep / unitToMm);

			hRuler_->setProperty("unitName", unitName);

			hRuler_->setTransform(t);

			hRuler_->setScale(pxPerUnitX);

			hRuler_->setOrigin(0);

			hRuler_->setLength(preview_->viewport()->width());

		}

		if (vRuler_) {

			vRuler_->setProperty("sceneAtTopLeft", sceneAtTopLeft.y() / unitToMm);

			vRuler_->setProperty("gridStep", gridStep / unitToMm);

			vRuler_->setProperty("unitName", unitName);

			vRuler_->setTransform(t);

			vRuler_->setScale(pxPerUnitY);

			vRuler_->setOrigin(0);

			vRuler_->setLength(preview_->viewport()->height());

		}

		updateZoomStatus();

	};

	auto syncCompanion2dFromActiveView = [this]() {
		if (!toggleCrossTabViewerPaneAction_ || !toggleCrossTabViewerPaneAction_->isChecked()) return;
		if (!centralWorkspaceCompanionPane_ || !centralWorkspaceCompanionPane_->isVisible()) return;
		if (!preview_ || !centralWorkspaceCompanion2dView_ || !centralWorkspaceCompanion2dView_->isVisible()) return;

		const QPoint centerPx = preview_->viewport()->rect().center();
		const QPointF centerScene = preview_->mapToScene(centerPx);
		centralWorkspaceCompanion2dView_->setTransform(preview_->transform());
		centralWorkspaceCompanion2dView_->centerOn(centerScene);
	};

	// Phase 2: direct transform-change callback (wheel/zoom buttons/fit/reset)

	preview_->onViewTransformChanged = [updateRulers, syncCompanion2dFromActiveView]() {
		updateRulers();
		syncCompanion2dFromActiveView();
	};

	// Connect to zoom/pan/resize events

	connect(preview_->horizontalScrollBar(), &QScrollBar::valueChanged, this, [updateRulers, syncCompanion2dFromActiveView]{
		updateRulers();
		syncCompanion2dFromActiveView();
	});

	connect(preview_->verticalScrollBar(), &QScrollBar::valueChanged, this, [updateRulers, syncCompanion2dFromActiveView]{
		updateRulers();
		syncCompanion2dFromActiveView();
	});

	// Use event filter for viewport resize

	preview_->viewport()->installEventFilter(this);

	// Also filter the view itself so we see wheel-zoom events

	preview_->installEventFilter(this);

	// (No viewportChanged signal; rely on scrollbars and event filter)

	// Initial update

	QTimer::singleShot(0, updateRulers);



	// Layout: (0,0) empty, (0,1) hRuler, (1,0) vRuler, (1,1) preview_

	auto *emptyCorner = new QWidget(canvasContainer_);
	emptyCorner->setVisible(false);  // Hide - tool compartment overlay will use this space
	canvasLayout->addWidget(emptyCorner, 0, 0);

	canvasLayout->addWidget(hRuler_, 0, 1);

	canvasLayout->addWidget(vRuler_, 1, 0);

	canvasLayout->addWidget(preview_, 1, 1);

	// Connect ruler drag to guide creation

	connect(hRuler_, &RulerWidget::guideDragStarted, this, [this](double posPx, Qt::MouseButton button){

		if (button == Qt::LeftButton && preview_->isGuidesEnabled())

			preview_->addHorizontalGuide(preview_->mapToScene(QPoint(0, int(posPx))).y());

	});

	connect(vRuler_, &RulerWidget::guideDragStarted, this, [this](double posPx, Qt::MouseButton button){

		if (button == Qt::LeftButton && preview_->isGuidesEnabled())

			preview_->addVerticalGuide(preview_->mapToScene(QPoint(int(posPx), 0)).x());

	});



	centralStack_ = new QStackedWidget(this);
	// Ignore size-hint changes from the active page so that switching between
	// 2D and 3D canvases never re-negotiates the QMainWindow geometry. Without
	// this, QOpenGLWidget's minimum size hint can cause the window to grow
	// beyond the screen bottom, hiding the status bar behind the taskbar.
	centralStack_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);
	centralStack_->setMinimumSize(1, 1);

	centralStack_->addWidget(canvasContainer_);



	glMainWindow_ = new laserapp::Gl3DPreviewWindow();

	glMainWindow_->setShowGrid(true);

	{

		auto *glPanel = new QWidget(this);

		glMainContainer_ = glPanel;

		auto *glLayout = new QVBoxLayout(glPanel);

		glLayout->setContentsMargins(6, 6, 6, 6);

		glLayout->setSpacing(6);

		auto *glWindowContainer = QWidget::createWindowContainer(glMainWindow_, glPanel);

		installAdvanceOnEnter(glPanel);
		glLayout->addWidget(glWindowContainer, 1);



		centralStack_->addWidget(glPanel);

	}



	// 3D controls dock (clean, non-scrollable)

	{

		main3dControlsDock_ = new QDockWidget(QStringLiteral("3D Controls"), this);

		main3dControlsDock_->setObjectName(QStringLiteral("Main3DControlsDock"));

		main3dControlsDock_->setAllowedAreas(Qt::LeftDockWidgetArea | Qt::RightDockWidgetArea);

		main3dControlsDock_->setFeatures(QDockWidget::DockWidgetMovable | QDockWidget::DockWidgetFloatable);



		auto *dockContainer = new QWidget(main3dControlsDock_);

		auto *dockLayout = new QVBoxLayout(dockContainer);

		dockLayout->setContentsMargins(8, 8, 8, 8);

		dockLayout->setSpacing(8);



		auto *materialGroup = new QGroupBox(QStringLiteral("Material"), dockContainer);

		auto *materialForm = new QFormLayout(materialGroup);

		materialForm->setLabelAlignment(Qt::AlignLeft);

		materialForm->setFormAlignment(Qt::AlignTop);

		materialForm->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);



		main3dShowMaterialCheck_ = new QCheckBox(QStringLiteral("Show material"), materialGroup);

		main3dShowMaterialCheck_->setChecked(true);

		materialForm->addRow(QString(), main3dShowMaterialCheck_);



		main3dUseProfileCheck_ = new QCheckBox(QStringLiteral("Use active material"), materialGroup);

		main3dUseProfileCheck_->setChecked(true);

		materialForm->addRow(QString(), main3dUseProfileCheck_);



		main3dMaterialTypeCombo_ = new QComboBox(materialGroup);

		main3dMaterialTypeCombo_->addItem(QStringLiteral("Procedural: Wood"), QStringLiteral("proc:wood"));

		main3dMaterialTypeCombo_->addItem(QStringLiteral("Procedural: Plywood"), QStringLiteral("proc:plywood"));

		main3dMaterialTypeCombo_->addItem(QStringLiteral("Procedural: MDF"), QStringLiteral("proc:mdf"));

		main3dMaterialTypeCombo_->addItem(QStringLiteral("Procedural: Acrylic"), QStringLiteral("proc:acrylic"));

		main3dMaterialTypeCombo_->addItem(QStringLiteral("Procedural: Leather"), QStringLiteral("proc:leather"));

		main3dMaterialTypeCombo_->addItem(QStringLiteral("Procedural: Cardboard"), QStringLiteral("proc:cardboard"));

		main3dMaterialTypeCombo_->addItem(QStringLiteral("Procedural: Paper"), QStringLiteral("proc:paper"));

		main3dMaterialTypeCombo_->insertSeparator(main3dMaterialTypeCombo_->count());

		main3dMaterialTypeCombo_->addItem(QStringLiteral("Preset: Wood – Oak"), QStringLiteral("preset:wood_oak"));

		main3dMaterialTypeCombo_->addItem(QStringLiteral("Preset: Wood – Walnut"), QStringLiteral("preset:wood_walnut"));

		main3dMaterialTypeCombo_->addItem(QStringLiteral("Preset: Wood – Maple"), QStringLiteral("preset:wood_maple"));

		main3dMaterialTypeCombo_->addItem(QStringLiteral("Preset: Acrylic – Clear"), QStringLiteral("preset:acrylic_clear"));

		main3dMaterialTypeCombo_->addItem(QStringLiteral("Preset: Acrylic – Black"), QStringLiteral("preset:acrylic_black"));

		main3dMaterialTypeCombo_->addItem(QStringLiteral("Preset: Slate"), QStringLiteral("preset:slate"));

		main3dMaterialTypeCombo_->addItem(QStringLiteral("Preset: Cardboard"), QStringLiteral("preset:cardboard"));

		main3dMaterialTypeCombo_->insertSeparator(main3dMaterialTypeCombo_->count());

		main3dMaterialTypeCombo_->addItem(QStringLiteral("Custom (imported)"), QStringLiteral("custom"));

		main3dMaterialTypeCombo_->setCurrentIndex(1);

		materialForm->addRow(QStringLiteral("Type"), main3dMaterialTypeCombo_);

		rebuildCustomMaterialsFromProfiles();

		rebuildMain3dMaterialLibraryEntries();



		auto *thicknessRow = new QWidget(materialGroup);

		auto *thicknessLayout = new QHBoxLayout(thicknessRow);

		thicknessLayout->setContentsMargins(0, 0, 0, 0);

		main3dThicknessSpin_ = new QDoubleSpinBox(materialGroup);

		main3dThicknessSpin_->setRange(0.0, 100.0);

		main3dThicknessSpin_->setDecimals(2);

		main3dThicknessSpin_->setSuffix(QStringLiteral(" mm"));

		main3dThicknessSpin_->setValue(3.0);

		main3dShowThicknessCheck_ = new QCheckBox(QStringLiteral("Show"), materialGroup);

		main3dShowThicknessCheck_->setChecked(true);

		thicknessLayout->addWidget(main3dThicknessSpin_, 1);

		thicknessLayout->addWidget(main3dShowThicknessCheck_);

		materialForm->addRow(QStringLiteral("Thickness"), thicknessRow);



		main3dBurnSlider_ = new QSlider(Qt::Horizontal, materialGroup);

		main3dBurnSlider_->setRange(0, 100);

		main3dBurnSlider_->setValue(70);

		materialForm->addRow(QStringLiteral("Burn"), main3dBurnSlider_);



		auto *baseRow = new QWidget(materialGroup);

		auto *baseLayout = new QHBoxLayout(baseRow);

		baseLayout->setContentsMargins(0, 0, 0, 0);

		main3dBaseImageButton_ = new QPushButton(QStringLiteral("Base Image..."), materialGroup);

		main3dImportPbrButton_ = new QPushButton(QStringLiteral("Import PBR..."), materialGroup);

		main3dImportPbrButton_->setToolTip(QStringLiteral("Import an ambientCG PBR material (zip or folder)"));

		main3dClearBaseImageButton_ = new QPushButton(QStringLiteral("Clear"), materialGroup);

		baseLayout->addWidget(main3dBaseImageButton_);

		baseLayout->addWidget(main3dImportPbrButton_);

		baseLayout->addWidget(main3dClearBaseImageButton_);

		materialForm->addRow(QStringLiteral("Base"), baseRow);



		materialGroup->setLayout(materialForm);

		dockLayout->addWidget(materialGroup);



		auto *workpieceGroup = new QGroupBox(QStringLiteral("Workpiece"), dockContainer);

		auto *workpieceForm = new QFormLayout(workpieceGroup);

		workpieceForm->setLabelAlignment(Qt::AlignLeft);

		workpieceForm->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);



		main3dUseDocumentSizeCheck_ = new QCheckBox(QStringLiteral("Use document size"), workpieceGroup);

		main3dUseDocumentSizeCheck_->setChecked(false);

		workpieceForm->addRow(QString(), main3dUseDocumentSizeCheck_);



		auto *sizeRow = new QWidget(workpieceGroup);

		auto *sizeLayout = new QHBoxLayout(sizeRow);

		sizeLayout->setContentsMargins(0, 0, 0, 0);

		main3dWorkpieceWidthSpin_ = new QDoubleSpinBox(workpieceGroup);

		main3dWorkpieceWidthSpin_->setRange(10.0, 2000.0);

		main3dWorkpieceWidthSpin_->setDecimals(1);

		main3dWorkpieceWidthSpin_->setSuffix(QStringLiteral(" mm"));

		main3dWorkpieceWidthSpin_->setValue(300.0);

		main3dWorkpieceHeightSpin_ = new QDoubleSpinBox(workpieceGroup);

		main3dWorkpieceHeightSpin_->setRange(10.0, 2000.0);

		main3dWorkpieceHeightSpin_->setDecimals(1);

		main3dWorkpieceHeightSpin_->setSuffix(QStringLiteral(" mm"));

		main3dWorkpieceHeightSpin_->setValue(300.0);

		sizeLayout->addWidget(new QLabel(QStringLiteral("W"), workpieceGroup));

		sizeLayout->addWidget(main3dWorkpieceWidthSpin_);

		sizeLayout->addWidget(new QLabel(QStringLiteral("H"), workpieceGroup));

		sizeLayout->addWidget(main3dWorkpieceHeightSpin_);

		workpieceForm->addRow(QStringLiteral("Size"), sizeRow);



		main3dUseWorkpieceShapeCheck_ = new QCheckBox(QStringLiteral("Use selection shape"), workpieceGroup);

		main3dUseWorkpieceShapeCheck_->setChecked(false);

		workpieceForm->addRow(QString(), main3dUseWorkpieceShapeCheck_);



		auto *shapeRow = new QWidget(workpieceGroup);

		auto *shapeLayout = new QHBoxLayout(shapeRow);

		shapeLayout->setContentsMargins(0, 0, 0, 0);

		main3dUseSelectionButton_ = new QPushButton(QStringLiteral("Use Selection"), workpieceGroup);

		main3dClearWorkpieceButton_ = new QPushButton(QStringLiteral("Clear"), workpieceGroup);

		shapeLayout->addWidget(main3dUseSelectionButton_);

		shapeLayout->addWidget(main3dClearWorkpieceButton_);

		workpieceForm->addRow(QStringLiteral("Shape"), shapeRow);



		workpieceGroup->setLayout(workpieceForm);

		dockLayout->addWidget(workpieceGroup);



		auto *viewGroup = new QGroupBox(QStringLiteral("View"), dockContainer);

		auto *viewForm = new QFormLayout(viewGroup);

		viewForm->setLabelAlignment(Qt::AlignLeft);

		viewForm->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);


		main3dShowGcodePreviewCheck_ = new QCheckBox(QStringLiteral("Show G-code burn preview"), viewGroup);

		main3dShowGcodePreviewCheck_->setChecked(false);

		main3dShowGcodePreviewCheck_->setToolTip(QStringLiteral("Show how the laser burn will appear on the material"));

		viewForm->addRow(QString(), main3dShowGcodePreviewCheck_);


		auto *buttonRow = new QWidget(viewGroup);

		auto *buttonLayout = new QHBoxLayout(buttonRow);

		buttonLayout->setContentsMargins(0, 0, 0, 0);

		main3dRefreshButton_ = new QPushButton(QStringLiteral("Refresh"), viewGroup);

		main3dResetViewButton_ = new QPushButton(QStringLiteral("Reset View"), viewGroup);

		buttonLayout->addWidget(main3dRefreshButton_);

		buttonLayout->addWidget(main3dResetViewButton_);

		viewForm->addRow(buttonRow);

		viewGroup->setLayout(viewForm);

		dockLayout->addWidget(viewGroup);



		dockLayout->addStretch(1);

		main3dControlsDock_->setWidget(dockContainer);

		// Hide before addDockWidget — same rationale as operationsDock_.
		main3dControlsDock_->hide();
		addDockWidget(Qt::RightDockWidgetArea, main3dControlsDock_);

		if (toggle3dControlsDockAction_) {

			QSignalBlocker b(toggle3dControlsDockAction_);

			toggle3dControlsDockAction_->setChecked(main3dControlsDock_->isVisible());

			connect(toggle3dControlsDockAction_, &QAction::toggled, this, [this](bool visible) {

				if (visible) {
					auto &lm = LicenseManager::instance();
					if (lm.licenseType() != LicenseManager::LicenseType::Professional
						&& lm.licenseType() != LicenseManager::LicenseType::Enterprise) {
						QMessageBox::information(this, QStringLiteral("Pro License Required"),
							QStringLiteral("3D design features require a Pro ($150) or Enterprise ($299) license.\n\n"
							               "Visit https://axisglam.com/buy to upgrade."));
						toggle3dControlsDockAction_->blockSignals(true);
						toggle3dControlsDockAction_->setChecked(false);
						toggle3dControlsDockAction_->blockSignals(false);
						return;
					}
				}

				if (main3dControlsDock_) {

					main3dControlsDock_->setVisible(visible);

				}

			});

			connect(main3dControlsDock_, &QDockWidget::visibilityChanged, this, [this](bool visible) {

				if (!toggle3dControlsDockAction_) return;

				QSignalBlocker b2(toggle3dControlsDockAction_);

				toggle3dControlsDockAction_->setChecked(visible);

			});

		}

	}

	centralStack_->setCurrentWidget(canvasContainer_);

	centralWorkspaceSplitter_ = new QSplitter(Qt::Horizontal, this);
	centralWorkspaceSplitter_->setObjectName(QStringLiteral("CentralWorkspaceSplitter"));
	centralWorkspaceSplitter_->setChildrenCollapsible(false);
	// Same rationale as centralStack_: the splitter is the QMainWindow central
	// widget and must never propagate size-hint changes to the window manager.
	centralWorkspaceSplitter_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);
	centralWorkspaceSplitter_->setMinimumSize(1, 1);
	centralWorkspaceSplitter_->addWidget(centralStack_);

	centralWorkspaceCompanionPane_ = new QWidget(centralWorkspaceSplitter_);
	centralWorkspaceCompanionPane_->setObjectName(QStringLiteral("CentralWorkspaceCompanionPane"));
	centralWorkspaceCompanionPane_->setMinimumWidth(320);

	auto *companionLayout = new QVBoxLayout(centralWorkspaceCompanionPane_);
	companionLayout->setContentsMargins(0, 0, 0, 0);
	companionLayout->setSpacing(0);

	centralWorkspaceCompanion2dView_ = new SvgView(centralWorkspaceCompanionPane_);
	centralWorkspaceCompanion2dView_->setObjectName(QStringLiteral("CentralWorkspaceCompanion2dView"));
	centralWorkspaceCompanion2dView_->setInteractive(false);
	centralWorkspaceCompanion2dView_->setTool(SvgView::Tool::Select);
	centralWorkspaceCompanion2dView_->setWorkspaceModeButtonsVisible(false);
	centralWorkspaceCompanion2dView_->setProcessButtonVisible(false);
	centralWorkspaceCompanion2dView_->hide();
	companionLayout->addWidget(centralWorkspaceCompanion2dView_);

	#if !defined(__ANDROID__)
	centralWorkspaceCompanion3dView_ = new laserapp::Canvas3dWidget(centralWorkspaceCompanionPane_);
	centralWorkspaceCompanion3dView_->setObjectName(QStringLiteral("CentralWorkspaceCompanion3dView"));
	centralWorkspaceCompanion3dView_->setHudReservedMargins(0, 0, 0, 0);
	centralWorkspaceCompanion3dView_->hide();
	companionLayout->addWidget(centralWorkspaceCompanion3dView_);
	#else
	centralWorkspaceCompanion3dView_ = nullptr;
	#endif

	centralWorkspaceSplitter_->addWidget(centralWorkspaceCompanionPane_);
	centralWorkspaceSplitter_->setStretchFactor(0, 4);
	centralWorkspaceSplitter_->setStretchFactor(1, 2);
	centralWorkspaceCompanionPane_->hide();
	centralWorkspaceSplitter_->setSizes({1, 0});
	connect(centralWorkspaceSplitter_, &QSplitter::splitterMoved, this, [this](int, int) {
		if (!centralWorkspaceSplitter_ || !centralWorkspaceCompanionPane_) return;
		if (!centralWorkspaceCompanionPane_->isVisible()) return;

		const QList<int> sizes = centralWorkspaceSplitter_->sizes();
		if (sizes.size() < 2) return;
		const int total = sizes.at(0) + sizes.at(1);
		if (total <= 0) return;

		double ratio = double(sizes.at(1)) / double(total);
		ratio = qBound(0.20, ratio, 0.60);
		centralWorkspaceCompanionRatio_ = ratio;

		QSettings settings(QStringLiteral("AxisGlam"), QStringLiteral("AxisGlam"));
		settings.setValue(QStringLiteral("ui/centralWorkspaceCompanionRatio"), centralWorkspaceCompanionRatio_);
	});

	setCentralWidget(centralWorkspaceSplitter_);

	statusBar();

	measureStatusLabel_ = new QLabel(this);

	measureStatusLabel_->setVisible(false);

	statusBar()->addPermanentWidget(measureStatusLabel_);

	editNodesStatusLabel_ = new QLabel(this);

	editNodesStatusLabel_->setVisible(false);

	editNodesStatusLabel_->setText("Edit Nodes: drag anchor \xe2\x80\xa2 double-click segment to add \xe2\x80\xa2 Del=delete \xe2\x80\xa2 B=curve \xe2\x80\xa2 L=line \xe2\x80\xa2 C=smooth/cusp \xe2\x80\xa2 F=fillet (Shift+F drag, Ctrl+F all) \xe2\x80\xa2 Esc=cancel");

	statusBar()->addPermanentWidget(editNodesStatusLabel_);

	// Fillet radius spinbox (visible in Edit Nodes mode)
	filletRadiusLabel_ = new QLabel("Fillet R:", this);
	filletRadiusLabel_->setVisible(false);
	statusBar()->addPermanentWidget(filletRadiusLabel_);

	filletRadiusSpin_ = new QDoubleSpinBox(this);
	filletRadiusSpin_->setDecimals(2);
	filletRadiusSpin_->setRange(0.1, 1000.0);
	filletRadiusSpin_->setValue(2.0);
	filletRadiusSpin_->setSuffix(" mm");
	filletRadiusSpin_->setKeyboardTracking(false);
	filletRadiusSpin_->setMaximumWidth(90);
	filletRadiusSpin_->setToolTip("Fillet radius for corner rounding (F to apply, Shift+F to drag, Ctrl+F all corners)");
	filletRadiusSpin_->setVisible(false);
	statusBar()->addPermanentWidget(filletRadiusSpin_);

	connect(filletRadiusSpin_, QOverload<double>::of(&QDoubleSpinBox::valueChanged),
		this, [this](double r) {
		if (preview_) preview_->filletRadiusMm_ = r;
	});

	preview_->onFilletRadiusPreview = [this](double r) {
		if (filletRadiusSpin_ && !filletRadiusSpin_->hasFocus()) {
			filletRadiusSpin_->setValue(r);
		}
	};

	// Moved xTool Wi-Fi status to process window
	// xtoolWifiStatusLabel_ = new QLabel(this);
	// xtoolWifiStatusLabel_->setVisible(false);
	// xtoolWifiStatusLabel_->setText(QStringLiteral("xTool Wi‑Fi: -"));
	// statusBar()->addPermanentWidget(xtoolWifiStatusLabel_);
	// startXtoolWifiStatusPolling();

	preview_->onSelectionTransformCommitted = [this](QVector<int> indices, QTransform t, QString label) {

		commitSelectionTransform(indices, t, label);

	};

	preview_->onRotationAnglePreview = [this](double angleDeg) {
		if (selRotationSpin_) {
			syncingTransformUi_ = true;
			selRotationSpin_->setValue(angleDeg);
			syncingTransformUi_ = false;
		}
	};

	preview_->onTextBendCommitted = [this](int shapeIndex, QPointF baseline, bool hasCenter, QPointF center, double arcRadius, QString label) {

		commitTextBend(shapeIndex, baseline, hasCenter, center, arcRadius, label);

	};



	auto updateMain3DControlsEnabled = [this]() {

		const bool showMat = !main3dShowMaterialCheck_ || main3dShowMaterialCheck_->isChecked();

		const bool useProfile = main3dUseProfileCheck_ && main3dUseProfileCheck_->isChecked();

		const bool useDocSize = main3dUseDocumentSizeCheck_ && main3dUseDocumentSizeCheck_->isChecked();

		const bool useShape = main3dUseWorkpieceShapeCheck_ && main3dUseWorkpieceShapeCheck_->isChecked();

		if (main3dMaterialTypeCombo_) main3dMaterialTypeCombo_->setEnabled(showMat && !useProfile);

		if (main3dThicknessSpin_) main3dThicknessSpin_->setEnabled(showMat && !useProfile);

		if (main3dBurnSlider_) main3dBurnSlider_->setEnabled(showMat);

		if (main3dWorkpieceWidthSpin_) main3dWorkpieceWidthSpin_->setEnabled(!useDocSize && !useShape);

		if (main3dWorkpieceHeightSpin_) main3dWorkpieceHeightSpin_->setEnabled(!useDocSize && !useShape);

	};

	if (main3dUseProfileCheck_) {

		connect(main3dUseProfileCheck_, &QCheckBox::toggled, this, [this, updateMain3DControlsEnabled](bool) {

			updateMain3DControlsEnabled();

			updateMain3DViewFrom2D();

		});

	}

	if (main3dUseDocumentSizeCheck_) {

		connect(main3dUseDocumentSizeCheck_, &QCheckBox::toggled, this, [this, updateMain3DControlsEnabled](bool) {

			updateMain3DControlsEnabled();

			updateMain3DViewFrom2D();

		});

	}

	if (main3dUseWorkpieceShapeCheck_) {

		connect(main3dUseWorkpieceShapeCheck_, &QCheckBox::toggled, this, [this, updateMain3DControlsEnabled](bool) {

			updateMain3DControlsEnabled();

			updateMain3DViewFrom2D();

		});

	}

	if (main3dShowMaterialCheck_) {

		connect(main3dShowMaterialCheck_, &QCheckBox::toggled, this, [this, updateMain3DControlsEnabled](bool) {

			updateMain3DControlsEnabled();

			updateMain3DViewFrom2D();

		});

	}

	if (main3dShowThicknessCheck_) {

		connect(main3dShowThicknessCheck_, &QCheckBox::toggled, this, [this](bool) {

			updateMain3DViewFrom2D();

		});

	}

	if (main3dMaterialTypeCombo_) {

		connect(main3dMaterialTypeCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int) {

			if (main3dUseProfileCheck_ && main3dUseProfileCheck_->isChecked()) return;

			const QString sel = main3dMaterialTypeCombo_->currentData().toString();

			if (sel.startsWith(QStringLiteral("lib:"))) {

				const QString name = sel.mid(QStringLiteral("lib:").size());

				applyLibraryMaterialSelection(name);

			}

			updateMain3DViewFrom2D();

		});

	}

	if (main3dThicknessSpin_) {

		connect(main3dThicknessSpin_, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [this](double) {

			if (main3dUseProfileCheck_ && main3dUseProfileCheck_->isChecked()) return;

			updateMain3DViewFrom2D();

		});

	}

	if (main3dWorkpieceWidthSpin_) {

		connect(main3dWorkpieceWidthSpin_, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [this](double) {

			if (main3dUseDocumentSizeCheck_ && main3dUseDocumentSizeCheck_->isChecked()) return;

			updateMain3DViewFrom2D();

		});

	}

	if (main3dWorkpieceHeightSpin_) {

		connect(main3dWorkpieceHeightSpin_, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [this](double) {

			if (main3dUseDocumentSizeCheck_ && main3dUseDocumentSizeCheck_->isChecked()) return;

			updateMain3DViewFrom2D();

		});

	}

	if (main3dBurnSlider_) {

		connect(main3dBurnSlider_, &QSlider::valueChanged, this, [this](int) {

			updateMain3DViewFrom2D();

		});

	}

	if (main3dRefreshButton_) {

		connect(main3dRefreshButton_, &QPushButton::clicked, this, [this]() {

			updateMain3DViewFrom2D();

		});

	}

	if (main3dBaseImageButton_) {

		connect(main3dBaseImageButton_, &QPushButton::clicked, this, [this]() {

			const QString path = QFileDialog::getOpenFileName(

				this,

				QStringLiteral("Select Base Image"),

				QString(),

				QStringLiteral("Images (*.png *.jpg *.jpeg *.bmp *.webp);;All Files (*.*)"));

			if (path.isEmpty()) return;

			QImage img(path);

			if (img.isNull()) return;

			main3dBaseImage_ = img;

			main3dBaseImageName_ = QFileInfo(path).completeBaseName();

			if (main3dMaterialTypeCombo_) {

				const int idx = main3dMaterialTypeCombo_->findData(QStringLiteral("custom"));

				if (idx >= 0) main3dMaterialTypeCombo_->setCurrentIndex(idx);

			}

			updateMain3DViewFrom2D();

		});

	}

	if (main3dImportPbrButton_) {

		connect(main3dImportPbrButton_, &QPushButton::clicked, this, [this]() {

			QMessageBox prompt(this);

			prompt.setWindowTitle(QStringLiteral("Import PBR Material"));

			prompt.setText(QStringLiteral("Import an ambientCG PBR material from a zip file or a folder."));

			QPushButton *zipBtn = prompt.addButton(QStringLiteral("Zip File..."), QMessageBox::AcceptRole);

			QPushButton *folderBtn = prompt.addButton(QStringLiteral("Folder..."), QMessageBox::AcceptRole);

			prompt.addButton(QMessageBox::Cancel);

			prompt.exec();

			if (prompt.clickedButton() == zipBtn) {

				const QStringList zipPaths = QFileDialog::getOpenFileNames(

					this,

					QStringLiteral("Select PBR zip(s)"),

					QString(),

					QStringLiteral("Zip Files (*.zip);;All Files (*.*)"));

				if (zipPaths.isEmpty()) return;

				QStringList failures;

				int imported = 0;

				for (const QString &zipPath : zipPaths) {

					const QString baseName = QFileInfo(zipPath).completeBaseName();

					QString name;

					QString error;

					if (!importPbrFromZip(zipPath, &name, &error, baseName)) {

						failures << (baseName.isEmpty() ? zipPath : baseName);

						continue;

					}

					imported++;

				}

				if (!failures.isEmpty()) {

					QMessageBox::warning(this, QStringLiteral("Import PBR"),

						QStringLiteral("Imported %1 material(s). Failed: %2")

							.arg(imported)

							.arg(failures.join(QStringLiteral(", "))));

				}

				updateMain3DViewFrom2D();

				return;

			}

			if (prompt.clickedButton() == folderBtn) {

				const QString folder = QFileDialog::getExistingDirectory(

					this,

					QStringLiteral("Select ambientCG material folder"),

					QString(),

					QFileDialog::ShowDirsOnly | QFileDialog::DontResolveSymlinks);

				if (folder.isEmpty()) return;

				QString name;

				if (!importPbrFromFolder(folder, &name)) {

					QMessageBox::warning(this, QStringLiteral("Import PBR"), QStringLiteral("Could not find a base color/albedo texture in that folder."));

					return;

				}

				updateMain3DViewFrom2D();

				return;

			}

		});

	}

	if (main3dClearBaseImageButton_) {

		connect(main3dClearBaseImageButton_, &QPushButton::clicked, this, [this]() {

			main3dBaseImage_ = QImage();

			main3dBaseImageName_.clear();

			if (main3dMaterialTypeCombo_) {

				const int idx = main3dMaterialTypeCombo_->findData(QStringLiteral("proc:plywood"));

				if (idx >= 0) main3dMaterialTypeCombo_->setCurrentIndex(idx);

			}

			updateMain3DViewFrom2D();

		});

	}

	if (main3dUseSelectionButton_) {

		connect(main3dUseSelectionButton_, &QPushButton::clicked, this, [this]() {

			if (!preview_) return;

			const QVector<int> indices = preview_->selectedShapeIndices();

			if (setWorkpieceFromSelection(indices)) {

				updateMain3DViewFrom2D();

			}

		});

	}

	if (main3dClearWorkpieceButton_) {

		connect(main3dClearWorkpieceButton_, &QPushButton::clicked, this, [this]() {

			main3dHasWorkpieceShape_ = false;

			main3dWorkpieceRect_ = QRectF();

			main3dWorkpiecePath_ = QPainterPath();

			if (main3dUseWorkpieceShapeCheck_) {

				QSignalBlocker b(main3dUseWorkpieceShapeCheck_);

				main3dUseWorkpieceShapeCheck_->setChecked(false);

			}

			updateMain3DViewFrom2D();

		});

	}

	if (main3dResetViewButton_) {

		connect(main3dResetViewButton_, &QPushButton::clicked, this, [this]() {

			if (glMainWindow_) {

				glMainWindow_->resetCamera();

			}

		});

	}

	if (main3dShowGcodePreviewCheck_) {

		connect(main3dShowGcodePreviewCheck_, &QCheckBox::toggled, this, [this](bool) {

			updateMain3DViewFrom2D();

		});

	}

	updateMain3DControlsEnabled();

	// Update toolbar button state when tool changes internally (e.g. crop exits on empty click)
	preview_->onToolChanged = [this](SvgView::Tool tool) {
		updateToolModeStatus(tool);
		if (tool == SvgView::Tool::Select && toolSelectAction_) {
			toolSelectAction_->setChecked(true);
		} else if (tool == SvgView::Tool::Crop && toolCropAction_) {
			toolCropAction_->setChecked(true);
		}
		// Hide text overlay when switching away from Text tool
		if (tool != SvgView::Tool::Text) {
			if (textToolActive_ && textToolEdit_ && !textToolEdit_->text().trimmed().isEmpty()) {
				commitTextFromOverlay();
			} else {
				hideTextToolOverlay();
			}
		}

		if (statusBar()) {
			switch (tool) {
			case SvgView::Tool::Select:
				statusBar()->showMessage(QStringLiteral("Select: click to select, drag to marquee-select"), 2600);
				break;
			case SvgView::Tool::Rect:
				statusBar()->showMessage(QStringLiteral("Rectangle: click and drag to draw"), 2600);
				break;
			case SvgView::Tool::Circle:
				statusBar()->showMessage(QStringLiteral("Ellipse: click and drag to draw"), 2600);
				break;
			case SvgView::Tool::Line:
				statusBar()->showMessage(QStringLiteral("Line: click and drag to draw"), 2600);
				break;
			case SvgView::Tool::Pencil:
				statusBar()->showMessage(QStringLiteral("Pencil: drag to freehand draw"), 2600);
				break;
			case SvgView::Tool::BezierPen:
				statusBar()->showMessage(QStringLiteral("Pen: click points, drag for curves, Enter to finish"), 3200);
				break;
			case SvgView::Tool::Text:
				statusBar()->showMessage(QStringLiteral("Text: click canvas to place text"), 2600);
				break;
			case SvgView::Tool::Crop:
				statusBar()->showMessage(QStringLiteral("Crop: drag a rectangle over the area to keep"), 2800);
				break;
			case SvgView::Tool::EditNodes:
				statusBar()->showMessage(QStringLiteral("Edit Nodes: select a path to edit anchors"), 2800);
				break;
			case SvgView::Tool::Measure:
				statusBar()->showMessage(QStringLiteral("Measure: click and drag between two points"), 2600);
				break;
			}
		}
	};
	updateToolModeStatus(preview_->tool());

	preview_->onMeasureDistanceChanged = [this](double mm) {

		if (!measureStatusLabel_) return;

		const bool show = (preview_ && preview_->tool() == SvgView::Tool::Measure);

		measureStatusLabel_->setVisible(show);

		if (show) {
			const double value = toDocumentUnits(mm);
			measureStatusLabel_->setText(QString("Measure: %1 %2")
				.arg(value, 0, 'f', 3)
				.arg(statusUnitSuffix()));

		}

	};



	// Right-click drag-to-layer: highlight swatch on hover, assign layer on drop.
	preview_->onLayerDragMove = [this](const QPoint &globalPos) {
		if (!layerPaletteBar_) return;
		for (auto it = layerSwatchHoverMap_.begin(); it != layerSwatchHoverMap_.end(); ++it) {
			auto *btn = qobject_cast<QToolButton *>(it.key());
			if (!btn) continue;
			const QRect btnGlobal = QRect(btn->mapToGlobal(QPoint(0, 0)), btn->size());
			const bool over = btnGlobal.contains(globalPos);
			btn->setProperty("layerDragHover", over);
			btn->style()->unpolish(btn);
			btn->style()->polish(btn);
			btn->update();
		}
	};
	preview_->onLayerDragDrop = [this](const QVector<int> &shapeIndices, const QPoint &globalPos) -> bool {
		if (!layerPaletteBar_ || shapeIndices.isEmpty()) return false;
		int targetLayer = -1;
		for (auto it = layerSwatchHoverMap_.begin(); it != layerSwatchHoverMap_.end(); ++it) {
			auto *btn = qobject_cast<QToolButton *>(it.key());
			if (!btn) continue;
			const QRect btnGlobal = QRect(btn->mapToGlobal(QPoint(0, 0)), btn->size());
			if (btnGlobal.contains(globalPos)) {
				targetLayer = it.value();
				break;
			}
		}
		if (targetLayer < 0) return false;
		// Temporarily set selection then call moveSelectionToLayer
		if (preview_) preview_->setSelectedShapeIndices(shapeIndices);
		moveSelectionToLayer(targetLayer);
		statusBar()->showMessage(QString("Moved %1 shape(s) to layer %2").arg(shapeIndices.size()).arg(targetLayer + 1), 2000);
		return true;
	};
	preview_->onLayerDragEnd = [this]() {
		// Clear all swatch highlights
		if (!layerPaletteBar_) return;
		for (auto it = layerSwatchHoverMap_.begin(); it != layerSwatchHoverMap_.end(); ++it) {
			auto *btn = qobject_cast<QToolButton *>(it.key());
			if (!btn) continue;
			btn->setProperty("layerDragHover", false);
			btn->style()->unpolish(btn);
			btn->style()->polish(btn);
			btn->update();
		}
	};

	// Right-click canvas context menu (selection/arrange/layers).

	preview_->onPopulateContextMenu = [this](QMenu &menu, const QPoint &, const QPointF &) {
		auto addContextAction = [](QMenu *target, QAction *action) {
			if (!target || !action) return;
			action->setShortcutVisibleInContextMenu(true);
			target->addAction(action);
		};

		// Make sure enabled/disabled state is up-to-date.

		updateClipboardActionEnabled();

		updateAlignDistributeActionsEnabled();

		updateArrangeActionsEnabled();

		updateLayerStackActionsEnabled();

		updateGroupActionsEnabled();

		updateImageMaskActionsEnabled();



		addContextAction(&menu, undoAction_);

		addContextAction(&menu, redoAction_);

		menu.addSeparator();

		addContextAction(&menu, copyAction_);

		addContextAction(&menu, pasteAction_);

		addContextAction(&menu, deleteSelectionAction_);

		if (!preview_->selectedShapeIndices().isEmpty()) {

			auto *setWorkpieceAction = menu.addAction(QStringLiteral("Set as Workpiece…"));

			connect(setWorkpieceAction, &QAction::triggered, this, [this]() {

				if (!preview_) return;

				const QVector<int> indices = preview_->selectedShapeIndices();

				if (!setWorkpieceFromSelection(indices)) {

					statusBar()->showMessage(QStringLiteral("Selection could not be used as a workpiece."), 2000);

					return;

				}

				updateMain3DViewFrom2D();

				statusBar()->showMessage(QStringLiteral("Workpiece set from selection."), 2000);

			});

			menu.addSeparator();

		}

		if (cropToShapeAction_) addContextAction(&menu, cropToShapeAction_);

		QMenu *arrangeMenu = menu.addMenu("Arrange");

		addContextAction(arrangeMenu, bringForwardAction_);

		addContextAction(arrangeMenu, sendBackwardAction_);

		addContextAction(arrangeMenu, bringToFrontAction_);

		addContextAction(arrangeMenu, sendToBackAction_);

		arrangeMenu->addSeparator();

		addContextAction(arrangeMenu, groupAction_);

		addContextAction(arrangeMenu, ungroupAction_);



		QMenu *alignMenu = menu.addMenu(QStringLiteral("Align & Distribute"));

		QMenu *alignSub = alignMenu->addMenu("Align");

		addContextAction(alignSub, alignLeftAction_);

		addContextAction(alignSub, alignHCenterAction_);

		addContextAction(alignSub, alignRightAction_);

		alignSub->addSeparator();

		addContextAction(alignSub, alignTopAction_);

		addContextAction(alignSub, alignVCenterAction_);

		addContextAction(alignSub, alignBottomAction_);

		QMenu *distSub = alignMenu->addMenu("Distribute");

		addContextAction(distSub, distributeHCentersAction_);

		addContextAction(distSub, distributeVCentersAction_);

		distSub->addSeparator();

		addContextAction(distSub, distributeHGapsAction_);

		addContextAction(distSub, distributeVGapsAction_);

		distSub->addSeparator();

		addContextAction(distSub, distributeHGapsAllAction_);

		addContextAction(distSub, distributeVGapsAllAction_);



		QMenu *layerMenu = menu.addMenu(QStringLiteral("Layers"));

		if (structuredDoc_.has_value() && preview_ && preview_->isStructuredMode()) {
			const auto &layers = structuredDoc_->layers;
			// Determine which layer(s) the selected shapes are currently on
			QSet<int> currentLayers;
			const QVector<int> sel = preview_->selectedShapeIndices();
			for (int si : sel) {
				if (si >= 0 && si < structuredDoc_->shapes.size())
					currentLayers.insert(structuredDoc_->shapes[si].layerIndex);
			}
			const bool hasSelection = !sel.isEmpty();

			for (int i = 0; i < layers.size(); ++i) {
				QString name = layers[i].name.trimmed();
				if (name.isEmpty()) name = QString("Layer %1").arg(i + 1);
				QPixmap swatch(12, 12);
				swatch.fill(layers[i].color);
				QAction *action = layerMenu->addAction(QIcon(swatch), name);
				action->setEnabled(hasSelection && !currentLayers.contains(i));
				if (currentLayers.contains(i)) {
					action->setCheckable(true);
					action->setChecked(true);
				}
				connect(action, &QAction::triggered, this, [this, i]() {
					moveSelectionToLayer(i);
				});
			}

			layerMenu->addSeparator();
			QAction *newLayerAction = layerMenu->addAction(QStringLiteral("New Layer…"));
			newLayerAction->setEnabled(hasSelection);
			connect(newLayerAction, &QAction::triggered, this, [this]() {
				moveSelectionToNewLayer();
			});
		}

		layerMenu->addSeparator();
		addContextAction(layerMenu, maskSelectionAction_);



		QMenu *imageMenu = menu.addMenu(QStringLiteral("Image"));

		addContextAction(imageMenu, traceImageAction_);

		const bool hasImageSelection = (selectedImageShapeIndex() >= 0);

		QAction *autoSplitAction = imageMenu->addAction(QStringLiteral("Auto-Split Image (Preview)…"));

		autoSplitAction->setEnabled(hasImageSelection);

		connect(autoSplitAction, &QAction::triggered, this, [this]() {

			autoSplitSelectedImagePreview();

		});

		QAction *hueSplitAction = imageMenu->addAction(QStringLiteral("Split into Hue Layers"));

		hueSplitAction->setEnabled(hasImageSelection);

		connect(hueSplitAction, &QAction::triggered, this, [this]() {

			splitSelectedImageIntoHueLayers();

		});

		imageMenu->addSeparator();

		if (aiRemoveBackgroundAction_) addContextAction(imageMenu, aiRemoveBackgroundAction_);

		if (aiUpscaleImage2xAction_) addContextAction(imageMenu, aiUpscaleImage2xAction_);

		imageMenu->addSeparator();

		addContextAction(imageMenu, maskImageWithSelectionAction_);

		addContextAction(imageMenu, maskImageWithSelectionEvenOddAction_);

		addContextAction(imageMenu, clearImageMaskAction_);

	};

	preview_->onSelectionChanged = [this](QVector<int> indices, QRectF bounds) {


		// Guard against re-entrancy (some update functions can trigger selection changes)

		static bool inSelectionChanged = false;

		if (inSelectionChanged) return;

		inSelectionChanged = true;

		lastSelectionIndices_ = indices;

		lastSelectionBounds_ = bounds;

		updateSelectionStatus(indices, bounds);

		if (preview_) {

			preview_->clearExternalPreview();

		}

		updateBooleanPanelVisibility(indices);

		updateCenterPanelVisibility(indices);

		updateClipboardActionEnabled();

		updateAlignDistributeActionsEnabled();

		updateArrangeActionsEnabled();

		updateLayerStackActionsEnabled();

		updateGroupActionsEnabled();

		updateImageMaskActionsEnabled();

		updateFlipPanelEnabled();

		updateTilePanelEnabled();

		updateOutputEnabledUi(indices);

		updateImageRasterOverrideUi(indices);

		updateSelectionToolbarVisibility();

		updateAiToolsPanelForSelection();

		updateToolCompartmentForSelection();

		inSelectionChanged = false;


		// Selecting a shape should highlight its layer (including bitmaps).

		if (structuredDoc_.has_value() && !indices.isEmpty()) {

			const int shapeIdx = indices.first();

			if (shapeIdx >= 0 && shapeIdx < structuredDoc_->shapes.size()) {

				const int li = structuredDoc_->shapes[shapeIdx].layerIndex;

				if (li >= 0 && li < structuredDoc_->layers.size() && li != activeLayerIndex_) {

					activeLayerIndex_ = li;

					if (operationsTable_) {

						const QSignalBlocker tb(operationsTable_);

						operationsTable_->setCurrentCell(activeLayerIndex_, 0);

					}

					if (layersList_) {

						const QSignalBlocker lb(layersList_);

						layersList_->setCurrentRow(activeLayerIndex_);

					}

					syncLayerPaletteUiFromDoc();

				}

			}

		}


		if (lastActiveLayerIndex_ != activeLayerIndex_) {

			pulseLayerPreview(activeLayerIndex_);

			lastActiveLayerIndex_ = activeLayerIndex_;

		}

		if (!selWidthSpin_ || !selHeightSpin_) return;

		const bool hasSelection = !indices.isEmpty();

		const bool hasSize = hasSelection && bounds.isValid() && bounds.width() > 1e-9 && bounds.height() > 1e-9;

		keepLayerPropsOnSelectionChange_ = false;

		// Only update properties visibility when selection state actually changes
		// This prevents closing the panel when typing in input boxes (which triggers selection change events)
		static bool hadSelection = false;
		if (hasSelection != hadSelection) {
			setObjectPropertiesVisible(hasSelection && !layerPropsVisible_);
			hadSelection = hasSelection;
		}

		updatePropertiesDockVisibility();

		// Selection overlay text is now maintained by updateSelectionStatus()/updateSelectionOverlayInfo()
		// to keep one consistent feedback pipeline.

		if (traceSelectedImageButton_) {

			bool showTrace = false;

			if (structuredDoc_.has_value() && indices.size() == 1) {

				const int idx = indices.first();

				if (idx >= 0 && idx < structuredDoc_->shapes.size()) {

					showTrace = (structuredDoc_->shapes[idx].type == laserapp::SvgShapeType::Image);

				}

			}

			traceSelectedImageButton_->setVisible(showPropertiesPanel_ && showTrace);

		}

		// Show/hide image tools button in toolbar
		if (imageToolsButton_) {

			bool showImageTools = false;

			if (structuredDoc_.has_value() && indices.size() == 1) {

				const int idx = indices.first();

				if (idx >= 0 && idx < structuredDoc_->shapes.size()) {

					showImageTools = (structuredDoc_->shapes[idx].type == laserapp::SvgShapeType::Image);

				}

			}

			imageToolsButton_->setVisible(showImageTools);

		}

		// Show/hide image properties toolbar
		if (imagePropsToolbar_) {

			bool showImageProps = false;

			if (structuredDoc_.has_value() && indices.size() == 1) {

				const int idx = indices.first();

				if (idx >= 0 && idx < structuredDoc_->shapes.size()) {

					showImageProps = (structuredDoc_->shapes[idx].type == laserapp::SvgShapeType::Image);

				}

			}

			// Keep the toolbar hidden to avoid resizing the main window on image selection.
			imagePropsToolbar_->setVisible(false);

			if (showImageProps) {

				syncImageToolbarFromDoc();

			}


		}

		if (toolOffsetAction_) {

			toolOffsetAction_->setEnabled(structuredDoc_.has_value() && hasSelection);

		}

		if (addTabsAction_) {

			bool ok = false;

			if (structuredDoc_.has_value() && !indices.isEmpty()) {

				ok = true;

				for (int idx : indices) {

					if (idx < 0 || idx >= structuredDoc_->shapes.size()) { ok = false; break; }

					const auto t = structuredDoc_->shapes[idx].type;

					if (t == laserapp::SvgShapeType::Image || t == laserapp::SvgShapeType::Text) { ok = false; break; }

				}

			}

			addTabsAction_->setEnabled(ok);

		}

		if (toolTraceAction_) {

			bool ok = false;

			if (structuredDoc_.has_value() && indices.size() == 1) {

				const int idx = indices.first();

				if (idx >= 0 && idx < structuredDoc_->shapes.size()) {

					ok = (structuredDoc_->shapes[idx].type == laserapp::SvgShapeType::Image);

				}

			}

			toolTraceAction_->setEnabled(ok);

		}

		if (textOnPathAction_) {

			bool ok = false;

			if (structuredDoc_.has_value() && indices.size() == 2) {

				const int a = indices[0];

				const int b = indices[1];

				if (a >= 0 && a < structuredDoc_->shapes.size() && b >= 0 && b < structuredDoc_->shapes.size()) {

					const auto ta = structuredDoc_->shapes[a].type;

					const auto tb = structuredDoc_->shapes[b].type;

					const bool oneText = (ta == laserapp::SvgShapeType::Text) ^ (tb == laserapp::SvgShapeType::Text);

					const bool anyImage = (ta == laserapp::SvgShapeType::Image) || (tb == laserapp::SvgShapeType::Image);

					ok = oneText && !anyImage;

				}

			}

			textOnPathAction_->setEnabled(ok);

		}

		if (textToOutlineAction_) {

			bool ok = false;

			if (structuredDoc_.has_value() && !indices.isEmpty()) {

				ok = true;

				for (int idx : indices) {

					if (idx < 0 || idx >= structuredDoc_->shapes.size()) {

						ok = false;

						break;

					}

					const auto t = structuredDoc_->shapes[idx].type;

					if (t != laserapp::SvgShapeType::Text) {

						ok = false;

						break;

					}

				}

			}

			textToOutlineAction_->setEnabled(ok);

		}

		if (variableTextAction_) {

			bool ok = false;

			if (structuredDoc_.has_value() && indices.size() == 1) {

				const int idx = indices.first();

				if (idx >= 0 && idx < structuredDoc_->shapes.size()) {

					ok = (structuredDoc_->shapes[idx].type == laserapp::SvgShapeType::Text);

				}

			}

			variableTextAction_->setEnabled(ok);

		}

		if (dataMergeCsvAction_) {

			bool ok = false;

			if (structuredDoc_.has_value() && !indices.isEmpty()) {

				for (int idx : indices) {

					if (idx < 0 || idx >= structuredDoc_->shapes.size()) continue;

					if (structuredDoc_->shapes[idx].type == laserapp::SvgShapeType::Text) {

						ok = true;

						break;

					}

				}

			}

			dataMergeCsvAction_->setEnabled(ok);

		}

		if (weldJoinAction_) {

			bool ok = false;

			if (structuredDoc_.has_value() && indices.size() >= 2) {

				ok = true;

				for (int idx : indices) {

					if (idx < 0 || idx >= structuredDoc_->shapes.size()) { ok = false; break; }

					const auto t = structuredDoc_->shapes[idx].type;

					if (t == laserapp::SvgShapeType::Image) { ok = false; break; }

				}

			}

			weldJoinAction_->setEnabled(ok);

			if (joinPathsAction_) joinPathsAction_->setEnabled(ok);

		}

		if (weldUnionCloseGapsAction_) {

			bool ok = false;

			if (structuredDoc_.has_value() && indices.size() >= 2) {

				ok = true;

				for (int idx : indices) {

					if (idx < 0 || idx >= structuredDoc_->shapes.size()) { ok = false; break; }

					const auto t = structuredDoc_->shapes[idx].type;

					if (t == laserapp::SvgShapeType::Image) { ok = false; break; }

				}

			}

			weldUnionCloseGapsAction_->setEnabled(ok);

		}

		if (weldMergeOverlapsAction_) {

			bool ok = false;

			if (structuredDoc_.has_value() && indices.size() >= 2) {

				ok = true;

				for (int idx : indices) {

					if (idx < 0 || idx >= structuredDoc_->shapes.size()) { ok = false; break; }

					const auto t = structuredDoc_->shapes[idx].type;

					if (t == laserapp::SvgShapeType::Image || t == laserapp::SvgShapeType::Text) { ok = false; break; }

				}

			}

			weldMergeOverlapsAction_->setEnabled(ok);

		}

		if (weldCloseOpenPathsAction_) {

			bool ok = false;

			if (structuredDoc_.has_value() && indices.size() >= 1) {

				ok = true;

				for (int idx : indices) {

					if (idx < 0 || idx >= structuredDoc_->shapes.size()) { ok = false; break; }

					const auto t = structuredDoc_->shapes[idx].type;

					if (t == laserapp::SvgShapeType::Image || t == laserapp::SvgShapeType::Text) { ok = false; break; }

				}

			}

			weldCloseOpenPathsAction_->setEnabled(ok);

		}

		if (toolEditNodesAction_) {

			bool ok = false;

			if (structuredDoc_.has_value() && indices.size() == 1) {

				const int idx = indices.first();

				if (idx >= 0 && idx < structuredDoc_->shapes.size()) {

					const auto t = structuredDoc_->shapes[idx].type;

					ok = (t != laserapp::SvgShapeType::Image);

				}

			}

			toolEditNodesAction_->setEnabled(ok);

			if (!ok && toolEditNodesAction_->isChecked()) {

				// Flush any pending node edit commit before switching out of node edit mode
				if (preview_) {
					preview_->flushPendingNodeCommit();
				}

				// Check for null before using
				if (toolSelectAction_) {
					// Block signals to prevent reentrant callbacks during selection change
					QSignalBlocker blocker(toolSelectAction_);
					toolSelectAction_->setChecked(true);
				}

				// Only switch tool if not already in Select mode (prevent reentrant calls)
				if (preview_ && preview_->tool() != SvgView::Tool::Select) {
					preview_->setTool(SvgView::Tool::Select);
				}

			}

		}

		syncingTransformUi_ = true;

		if (selXSpin_) {
			selXSpin_->setEnabled(hasSize);
			if (hasSize) selXSpin_->setValue(bounds.x());
		}
		if (selYSpin_) {
			selYSpin_->setEnabled(hasSize);
			if (hasSize) selYSpin_->setValue(bounds.y());
		}

		selWidthSpin_->setEnabled(hasSize);

		selHeightSpin_->setEnabled(hasSize);

		if (lockAspectCheck_) lockAspectCheck_->setEnabled(hasSize);

		if (hasSize) {

			selWidthSpin_->setValue(bounds.width());

			selHeightSpin_->setValue(bounds.height());

		}

		if (selRotationSpin_) {
			selRotationSpin_->setEnabled(hasSize);
			if (hasSize && indices.size() == 1) {
				const int idx = indices.first();
				if (idx >= 0 && idx < structuredDoc_->shapes.size()) {
					selRotationSpin_->setValue(structuredDoc_->shapes[idx].rotationDeg);
				}
			} else {
				selRotationSpin_->setValue(0.0);
			}
		}

		syncingTransformUi_ = false;


		// Update toolbar size controls
		syncingSelectionSizeUi_ = true;

		if (selectionWidthSpin_) {

			selectionWidthSpin_->setEnabled(hasSize);

			if (hasSize) selectionWidthSpin_->setValue(bounds.width());

		}

		if (selectionHeightSpin_) {

			selectionHeightSpin_->setEnabled(hasSize);

			if (hasSize) selectionHeightSpin_->setValue(bounds.height());

		}

		if (selectionLockAspectCheck_) {

			selectionLockAspectCheck_->setEnabled(hasSize);

		}

		if (hasSize) {

			selectionAspectRatio_ = bounds.width() / bounds.height();

		}

		syncingSelectionSizeUi_ = false;


		// Update toolbar output checkbox
		if (selectionOutputCheck_ && structuredDoc_.has_value() && !indices.isEmpty()) {

			int enabledCount = 0;

			int disabledCount = 0;

			for (int idx : indices) {

				if (idx >= 0 && idx < structuredDoc_->shapes.size()) {

					if (structuredDoc_->shapes[idx].outputEnabled) {

						enabledCount++;

					} else {

						disabledCount++;

					}

				}

			}

			QSignalBlocker blocker(selectionOutputCheck_);

			if (enabledCount > 0 && disabledCount > 0) {

				selectionOutputCheck_->setCheckState(Qt::PartiallyChecked);

			} else if (enabledCount > 0) {

				selectionOutputCheck_->setCheckState(Qt::Checked);

			} else {

				selectionOutputCheck_->setCheckState(Qt::Unchecked);

			}

		}

	};



	createActions();

	loadDocumentUnits();

	createToolBar();

	createToolCompartments(); // New dynamic compartment system
	// createLeftToolBar(); // Old static toolbar

	createStatusBar();

	loadRecentFiles();

	createMenus();

	// Phase 6-9 compartments (must be before createMenuCompartment so toggle actions exist)
	createMachineControlCompartment();
	createCamCompartment();
	createMonitoringDashboard();
	createRemoteMonitorCompartment();
	createFleetCompartments();
	createCncCompartments();

	createMenuCompartment();

	updateMachineStatus();

	createTransformDock();

	// Wire text tool overlay signals for live preview
	if (textToolEdit_) {
		connect(textToolEdit_, &QLineEdit::textChanged, this, &MainWindow::updateTextLivePreview);
		connect(textToolEdit_, &QLineEdit::returnPressed, this, &MainWindow::commitTextFromOverlay);
	}
	if (textToolFontBox_) {
		connect(textToolFontBox_, &QFontComboBox::currentFontChanged, this, [this]() { updateTextLivePreview(); });
	}
	if (textToolSizeSpin_) {
		connect(textToolSizeSpin_, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [this]() { updateTextLivePreview(); });
	}
	if (textToolBoldCheck_) {
		connect(textToolBoldCheck_, &QCheckBox::toggled, this, [this]() { updateTextLivePreview(); });
	}
	if (textToolItalicCheck_) {
		connect(textToolItalicCheck_, &QCheckBox::toggled, this, [this]() { updateTextLivePreview(); });
	}
	if (textToolAlignCombo_) {
		connect(textToolAlignCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this]() { updateTextLivePreview(); });
	}
	if (textToolLetterSpacingSpin_) {
		connect(textToolLetterSpacingSpin_, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [this]() { updateTextLivePreview(); });
	}
	if (textToolLineHeightSpin_) {
		connect(textToolLineHeightSpin_, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [this]() { updateTextLivePreview(); });
	}
	if (textToolVerticalCheck_) {
		connect(textToolVerticalCheck_, &QCheckBox::toggled, this, [this]() { updateTextLivePreview(); });
	}
	if (textToolWeldCheck_) {
		connect(textToolWeldCheck_, &QCheckBox::toggled, this, [this]() { updateTextLivePreview(); });
	}

	createRasterSettingsDock();

	{

		QSettings s("AxisGlam", "AxisGlam");

		defaultLayerOpType_ = opTypeFromIndex(s.value("layers/defaultOpType", int(laserapp::LayerOperationType::Cut)).toInt());

		defaultLayerEngraveMode_ = engraveModeFromIndex(s.value("layers/defaultEngraveMode", int(laserapp::EngraveMode::Fill)).toInt());

		layerHoverPreviewEnabled_ = s.value("layers/hoverPreview", true).toBool();

	}

	createLayerPaletteBar();

	createLayersDock();

	createGrblDock();

	setupAutoSave();

	createAdvancedLayerPropertiesCompartment();

	createMaterialsLibraryCompartment();

	createMachineManagerCompartment();
	createMachineLibraryCompartment();
	createDiscoveredMachinesCompartment();
	createMachineEditorCompartment();
	createAiToolsCompartment();
	createHeightMapCompartment();

	createCameraDock();

	createAiToolsDock();
	createShapeLibraryDock();
	createAssetLibraryDock();

	createRightRailCompartment();

	// --- Auxiliary I/O Compartment ---
	{
		auxiliaryManager_ = new laserapp::AuxiliaryManager(this);
		auxiliaryCompartment_ = new AuxiliaryCompartment(auxiliaryManager_, canvasContainer_);
		auxiliaryCompartment_->move(700, 40);
		auxiliaryCompartment_->setVisible(false);

		if (compartmentManager_) {
			compartmentManager_->registerCompartment(
				QStringLiteral("AuxiliaryIO"), auxiliaryCompartment_, 48);
			compartmentManager_->setCompartmentDefaultPosition(
				QStringLiteral("AuxiliaryIO"), QPointF(700, 40));
		}

		// Load saved settings
		QSettings settings;
		auxiliaryManager_->loadSettings(settings);

		// Wire safety interlock actions to grbl controller
		auxiliaryManager_->onInterlockPause = [this]() {
			grbl_.pause();
		};
		auxiliaryManager_->onInterlockAbort = [this]() {
			grbl_.cancelSendAndStop();
		};
	}

	// Ensure materials dock stays hidden (not shown as panel)
	forceHideMaterialsDock();

	// === Phase 2: Trigger auto-discovery if machine library is empty ===
	QTimer::singleShot(500, this, [this]() {
		if (ProfilesManager::instance().machines().isEmpty() && !isDiscoveredMachinesCompartmentSuppressed()) {
#ifdef QT_DEBUG
			qDebug() << "[AutoDiscovery] Machine library is empty, starting auto-discovery on startup";
#endif
			if (discoveredMachinesCompartment_) {
				// Aggressive visibility: ensure compartment is shown with proper z-order
#ifdef Q_OS_ANDROID
				discoveredMachinesCompartment_->setFixedWidth(240);
				discoveredMachinesCompartment_->adjustSize();
				discoveredMachinesCompartment_->show();
				discoveredMachinesCompartment_->setVisible(true);
				{
					const int cw = canvasContainer_ ? canvasContainer_->width() : this->width();
					const int ch = canvasContainer_ ? canvasContainer_->height() : this->height();
					const int pw = discoveredMachinesCompartment_->width();
					const int ph = discoveredMachinesCompartment_->height();
					discoveredMachinesCompartment_->move(
						std::max(10, (cw - pw) / 2), std::max(10, (ch - ph) / 2));
				}
#else
				discoveredMachinesCompartment_->resize(400, 350);
				discoveredMachinesCompartment_->move(this->width() / 2 - 200, this->height() / 2 - 175);
#endif
				if (compartmentManager_) {
					compartmentManager_->setCompartmentVisible(QStringLiteral("DiscoveredMachines"), true);
					compartmentManager_->raiseCompartment(QStringLiteral("DiscoveredMachines"));
				} else {
					discoveredMachinesCompartment_->show();
					discoveredMachinesCompartment_->setVisible(true);
					discoveredMachinesCompartment_->raise();
				}
				discoveredMachinesCompartment_->activateWindow();
				// Start network scan to find machines
				QTimer::singleShot(100, discoveredMachinesCompartment_, &DiscoveredMachinesCompartment::startAutoDiscoveryScan);
			} else {
				qWarning() << "[AutoDiscovery] ERROR - discoveredMachinesCompartment_ is nullptr!";
			}
		}
	});

	// Material preview is integrated into the main 3D view.

	applyCompactValueInputs(this);

	restoreWindowStateOrDefault();



	connect(&ProfilesManager::instance(), &ProfilesManager::profilesChanged, this, [this] {

		syncMaterialsUiFromProfiles();

	});

	syncMaterialsUiFromProfiles();

	// Background machine discovery is now handled by the machine library compartment



	preview_->onShapeCreated = [this](const laserapp::SvgShape &shape) {

		addShape(shape);

	};

	preview_->onTextPlacementClicked = [this](const QPointF &scenePos) {
		// If text overlay is already active, commit the current text first
		if (textToolActive_ && textToolEdit_ && !textToolEdit_->text().trimmed().isEmpty()) {
			commitTextFromOverlay();
		}
		showTextToolOverlay(scenePos);
	};

	preview_->onCanvasPressed = [this]() {
		if (layersDock_ && layersDock_->isVisible()) {
			layersDock_->hide();
			if (layerPaletteOverlay_) layerPaletteOverlay_->adjustSize();
		}
	};

	preview_->onShapeEdited = [this](int shapeIndex, const laserapp::SvgShape &shape, QString label) {

		if (!structuredDoc_.has_value()) {
#ifdef QT_DEBUG
			qDebug() << "[onShapeEdited] No structured document, returning";
#endif
			return;
		}

		if (shapeIndex < 0 || shapeIndex >= structuredDoc_->shapes.size()) {
			#ifdef QT_DEBUG
			qDebug() << "[onShapeEdited] Invalid shape index, returning";
			#endif
			return;
		}


		auto before = *structuredDoc_;

		auto after = before;

		after.shapes[shapeIndex] = shape;

		undoStack_.push(new ReplaceDocumentCommand(

			this,

			label.trimmed().isEmpty() ? QString("Edit Nodes") : label,

			before,

			after));

	};

	// Node handle selection → dynamic status bar hint in Edit Nodes mode.
	preview_->onNodeHandleSelected = [this](int handleIdx, bool isAnchor, bool isSmooth) {
		if (!editNodesStatusLabel_) return;
		if (handleIdx < 0) {
			editNodesStatusLabel_->setText(
				"Edit Nodes: drag anchor \xe2\x80\xa2 double-click segment to add "
				"\xe2\x80\xa2 Del=delete \xe2\x80\xa2 B=curve \xe2\x80\xa2 L=line "
				"\xe2\x80\xa2 C=smooth/cusp \xe2\x80\xa2 F=fillet (Shift+F drag, Ctrl+F all) "
				"\xe2\x80\xa2 Esc=cancel");
		} else if (isAnchor) {
			if (isSmooth) {
				editNodesStatusLabel_->setText(
					"Smooth anchor \xe2\x80\x94 C: toggle corner "
					"\xe2\x80\xa2 F: fillet \xe2\x80\xa2 Del: delete node");
			} else {
				editNodesStatusLabel_->setText(
					"Corner anchor \xe2\x80\x94 C: toggle smooth "
					"\xe2\x80\xa2 F: fillet \xe2\x80\xa2 Del: delete node");
			}
		} else {
			editNodesStatusLabel_->setText(
				"Bezier handle \xe2\x80\x94 drag to adjust curve tangent "
				"\xe2\x80\xa2 Del: straighten segment");
		}
	};

	// Process button overlay callback
	preview_->onProcessButtonClicked = [this]() {
		processJob();
	};

#if !defined(__ANDROID__)
	preview_->onWorkspaceCut2dRequested = [this]() {
		setUnifiedWorkspaceMode(UnifiedWorkspaceMode::Laser2D);
	};

	preview_->onWorkspaceDesign3dRequested = [this]() {
		setUnifiedWorkspaceMode(UnifiedWorkspaceMode::Design3D);
	};

	preview_->onWorkspaceManufactureRequested = [this]() {
		setUnifiedWorkspaceMode(UnifiedWorkspaceMode::Manufacture);
	};
#endif


#if defined(LASERAPP_USE_QT_MULTIMEDIA)

	// Camera overlay click-to-position handler

	preview_->onCameraOverlayClicked = [this](QPointF scenePos) {

		if (!cameraMoveToClickMode_) return;

		if (!structuredDoc_.has_value() || !preview_) return;


		const QVector<int> selected = preview_->selectedShapeIndices();

		if (selected.isEmpty()) {

			if (cameraStatusLabel_) {

				cameraStatusLabel_->setText("Select shapes first, then click on the camera overlay to position them.");

			}

			return;

		}


		// Calculate selection center

		QRectF selBounds;

		for (int idx : selected) {

			if (idx >= 0 && idx < structuredDoc_->shapes.size()) {

				const auto &shape = structuredDoc_->shapes[idx];

				QRectF b = shapeToScenePath(shape).boundingRect();

				if (b.isValid()) {

					selBounds = selBounds.isNull() ? b : selBounds.united(b);

				}

			}

		}

		if (selBounds.isNull() || !selBounds.isValid()) {

			if (cameraStatusLabel_) {

				cameraStatusLabel_->setText("Cannot calculate selection bounds.");

			}

			return;

		}


		// Calculate offset to move selection center to clicked position

		const QPointF selCenter = selBounds.center();

		const QPointF offset = scenePos - selCenter;


		// Move all selected shapes

		auto before = *structuredDoc_;

		auto after = before;

		for (int idx : selected) {

			if (idx >= 0 && idx < after.shapes.size()) {

				after.shapes[idx].translate += offset;

			}

		}


		undoStack_.push(new ReplaceDocumentCommand(

			this,

			"Position at Camera Click",

			before,

			after));


		if (cameraStatusLabel_) {

			cameraStatusLabel_->setText(QString("Moved %1 shape(s) to position (%2, %3).").arg(selected.size()).arg(scenePos.x(), 0, 'f', 1).arg(scenePos.y(), 0, 'f', 1));

		}

	};

#endif



	// No user text editing UI, so we don't need debounce on text changes.



	setDirty(false);

	editor_->setPlainText(defaultSvgTemplate());

	#if !defined(__ANDROID__)
	// Preload 3D workspace infrastructure at startup so first 3D switch/tab creation
	// is instant and does not pay lazy-initialization cost on first use.
	setup3dCanvasContainer();
	if (!scene3dDoc_.has_value()) {
		scene3dDoc_.emplace();
		lastScene3dSnapshot_ = scene3dDoc_->serialize();
		update3dCanvasFromScene();
	}
	#endif

	// Don't call refreshPreview() here; it will be called via delayed timer

	// if a file is being loaded, or can be called explicitly when needed.

	initProjectTabs();



	// Do not prompt for machine type on first launch.

}

void MainWindow::showStartupWorkflowOnLaunch() {
	showStartupWorkflow(false);
}


void MainWindow::switchToCompartment(int compartmentIndex) {
	if (compartmentIndex == currentCompartmentIndex_) return;
	if (compartmentIndex < 0 || compartmentIndex >= leftToolCompartmentStack_->count()) return;
	
	currentCompartmentIndex_ = compartmentIndex;
	
	if (compartmentSlideAnim_ && compartmentSlideAnim_->state() == QAbstractAnimation::Running) {
		compartmentSlideAnim_->stop();
	}
	
	leftToolCompartmentStack_->setCurrentIndex(compartmentIndex);
	
	// Optional: animate opacity or slide effect here
}
void MainWindow::updateToolCompartmentForSelection() {
	if (!leftToolCompartmentStack_) return;
	
	const bool hasSelection = preview_ && !preview_->selectedShapeIndices().isEmpty();
	bool hasRasterImage = false;
	bool hasPathShapes = false;
	if (hasSelection && structuredDoc_.has_value()) {
		const QVector<int> sel = preview_->selectedShapeIndices();
		for (int idx : sel) {
			if (idx < 0 || idx >= structuredDoc_->shapes.size()) continue;
			if (structuredDoc_->shapes[idx].type == laserapp::SvgShapeType::Image) {
				hasRasterImage = true;
			} else {
				hasPathShapes = true;
			}
			if (hasRasterImage && hasPathShapes) break;
		}
	}
	
	// Switch left tool group based on selection
	// Group 0 = Main tools, Group 1 = Shape tools, Group 2 = Image tools
	if (toolGroupStack_) {
		int targetGroup = 0;
		if (hasRasterImage) {
			targetGroup = 2; // Image tools
		} else if (hasPathShapes) {
			targetGroup = 1; // Shape tools
		}
		if (toolGroupStack_->currentIndex() != targetGroup) {
			toolGroupStack_->setCurrentIndex(targetGroup);
		}
	}
	
	// Show/hide raster bottom overlay
	if (rasterCompartment_) {
		// Hide permanently - raster settings panel is now used instead
		rasterCompartment_->setVisible(false);
	}
	if (aiToolsCompartment_ && !hasRasterImage && aiToolsCompartment_->isVisible()) {
		aiToolsCompartment_->setVisible(false);
	}
	if (rasterSettingsBtn_ && rasterSettingsDock_) {
		QSignalBlocker b(rasterSettingsBtn_);
		rasterSettingsBtn_->setChecked(rasterSettingsDock_->isVisible());
	}
	
	if (hasRasterImage) {
		// Raster image selected - show default tools + raster bar at bottom
		switchToCompartment(Default);
		
		// Update output pill in the bottom-right SELECTION overlay
		if (compartmentOutputPill_ && structuredDoc_.has_value()) {
			const QVector<int> sel = preview_->selectedShapeIndices();
			int enabledCount = 0, disabledCount = 0;
			for (int idx : sel) {
				if (idx >= 0 && idx < structuredDoc_->shapes.size()) {
					if (structuredDoc_->shapes[idx].outputEnabled) enabledCount++;
					else disabledCount++;
				}
			}
			compartmentOutputState_ = (enabledCount > 0);
			setCompartmentPillLit(compartmentOutputPill_, compartmentOutputState_);
			if (enabledCount > 0 && disabledCount > 0)
				compartmentOutputPill_->setText("OUT ~");
			else
				compartmentOutputPill_->setText(compartmentOutputState_ ? "OUT" : "OFF");
		}
	} else if (hasSelection) {
		// Vector selection - stay on default tools
		switchToCompartment(Default);
		
		// Update output pill in the bottom-right SELECTION overlay
		const QVector<int> sel = preview_->selectedShapeIndices();
		if (compartmentOutputPill_ && structuredDoc_.has_value()) {
			int enabledCount = 0, disabledCount = 0;
			for (int idx : sel) {
				if (idx >= 0 && idx < structuredDoc_->shapes.size()) {
					if (structuredDoc_->shapes[idx].outputEnabled) enabledCount++;
					else disabledCount++;
				}
			}
			compartmentOutputState_ = (enabledCount > 0);
			setCompartmentPillLit(compartmentOutputPill_, compartmentOutputState_);
			if (enabledCount > 0 && disabledCount > 0)
				compartmentOutputPill_->setText("OUT ~");
			else
				compartmentOutputPill_->setText(compartmentOutputState_ ? "OUT" : "OFF");
		}
	} else {
		// No selection - show default tools
		switchToCompartment(Default);
	}
}
void MainWindow::setCompartmentPillLit(QLabel *pill, bool lit) {
		if (!pill) return;
		pill->setStyleSheet(lit
			? "QLabel { background: rgba(64,180,255,0.20); color: rgba(140,210,255,0.95);"
			  " border: 1px solid rgba(64,180,255,0.5); border-radius: 9px;"
			  " font-size: 12px; font-weight: 700; padding: 0px; }"
			: "QLabel { background: rgba(255,255,255,0.03); color: rgba(140,160,180,0.45);"
			  " border: 1px solid rgba(255,255,255,0.06); border-radius: 9px;"
			  " font-size: 12px; font-weight: 600; padding: 0px; }");
	}

void MainWindow::setGroupBoxIcon(QGroupBox *groupBox, const QString &iconPath, const QString &text) {

		auto *titleWidget = new QWidget();

		auto *layout = new QHBoxLayout(titleWidget);

		layout->setContentsMargins(0, 0, 0, 0);

		layout->setSpacing(6);

		

		auto *iconLabel = new QLabel();

		iconLabel->setPixmap(QIcon(iconPath).pixmap(16, 16));

		layout->addWidget(iconLabel);

		

		auto *textLabel = new QLabel(text);

		textLabel->setStyleSheet("font-weight: bold;");

		layout->addWidget(textLabel);

		

		// Replace the default title with our custom widget

		groupBox->setTitle("");

		

		// Add the custom title widget to the group box layout

		auto *groupLayout = qobject_cast<QVBoxLayout*>(groupBox->layout());

		if (groupLayout) {

			groupLayout->insertWidget(0, titleWidget);

		}

	}

