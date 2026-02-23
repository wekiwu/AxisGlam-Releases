// MainWindow constructor and initialization implementation
// Extracted from main.cpp

#ifndef NOMINMAX
#define NOMINMAX
#endif

#include "mainwindow.h"
#include "laser_controller.h"
#include "controller_registry.h"
#include "penbox.h"
#include "machine_database.h"
#include "height_map_compartment.h"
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
#include <QProcess>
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
#include "layer_toolbar_compartment.h"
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

	// When compartments are dismissed by click-outside, sync MainWindow state
	connect(compartmentManager_, &CanvasCompartmentManager::compartmentDismissed, this, [this](const QString &id) {
		if (id == QStringLiteral("LayerToolbar") || id == QStringLiteral("LayerPalette")) {
			if (layerPropsCompartmentVisible_) {
				layerPropsVisible_ = false;
				layerPropsCompartmentVisible_ = false;
				layerPropsCompartmentLayerIndex_ = -1;
			}
		}
	});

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
#endif

	// Install event filter to close layer properties on canvas click
	auto canvasClickFilter = new CanvasClickFilter([this]() {
		if (layerPropsCompartmentVisible_) {
			qDebug() << "[canvasClickFilter] CLOSING layer props panel due to canvas click";
			setLayerPropertiesVisible(false);
			layerPropsCompartmentLayerIndex_ = -1;
		}
	}, this);
	preview_->installEventFilter(canvasClickFilter);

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

	// Phase 2: direct transform-change callback (wheel/zoom buttons/fit/reset)

	preview_->onViewTransformChanged = [updateRulers]() { updateRulers(); };

	// Connect to zoom/pan/resize events

	connect(preview_->horizontalScrollBar(), &QScrollBar::valueChanged, this, [updateRulers]{ updateRulers(); });

	connect(preview_->verticalScrollBar(), &QScrollBar::valueChanged, this, [updateRulers]{ updateRulers(); });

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

		addDockWidget(Qt::RightDockWidgetArea, main3dControlsDock_);

		main3dControlsDock_->setVisible(false);

		if (toggle3dControlsDockAction_) {

			QSignalBlocker b(toggle3dControlsDockAction_);

			toggle3dControlsDockAction_->setChecked(main3dControlsDock_->isVisible());

			connect(toggle3dControlsDockAction_, &QAction::toggled, this, [this](bool visible) {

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

	setCentralWidget(centralStack_);

	statusBar();

	measureStatusLabel_ = new QLabel(this);

	measureStatusLabel_->setVisible(false);

	statusBar()->addPermanentWidget(measureStatusLabel_);

	editNodesStatusLabel_ = new QLabel(this);

	editNodesStatusLabel_->setVisible(false);

	editNodesStatusLabel_->setText("Edit Nodes: drag node \xe2\x80\xa2 double-click segment to add \xe2\x80\xa2 Del to delete \xe2\x80\xa2 B curve \xe2\x80\xa2 L line \xe2\x80\xa2 C smooth/cusp \xe2\x80\xa2 F fillet (Shift+F drag, Ctrl+F all) \xe2\x80\xa2 Esc cancel");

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
	};

	preview_->onMeasureDistanceChanged = [this](double mm) {

		if (!measureStatusLabel_) return;

		const bool show = (preview_ && preview_->tool() == SvgView::Tool::Measure);

		measureStatusLabel_->setVisible(show);

		if (show) {

			measureStatusLabel_->setText(QString("Measure: %1 mm").arg(mm, 0, 'f', 3));

		}

	};



	// Right-click canvas context menu (selection/arrange/layers).

	preview_->onPopulateContextMenu = [this](QMenu &menu, const QPoint &, const QPointF &) {

		// Make sure enabled/disabled state is up-to-date.

		updateClipboardActionEnabled();

		updateAlignDistributeActionsEnabled();

		updateArrangeActionsEnabled();

		updateLayerStackActionsEnabled();

		updateGroupActionsEnabled();

		updateImageMaskActionsEnabled();



		menu.addAction(undoAction_);

		menu.addAction(redoAction_);

		menu.addSeparator();

		menu.addAction(copyAction_);

		menu.addAction(pasteAction_);

		menu.addAction(deleteSelectionAction_);

		if (!preview_->selectedShapeIndices().isEmpty()) {

			auto *setWorkpieceAction = menu.addAction(QStringLiteral("Set as Workpiece"));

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

		if (cropToShapeAction_) menu.addAction(cropToShapeAction_);

		QMenu *arrangeMenu = menu.addMenu("Arrange");

		arrangeMenu->addAction(bringForwardAction_);

		arrangeMenu->addAction(sendBackwardAction_);

		arrangeMenu->addAction(bringToFrontAction_);

		arrangeMenu->addAction(sendToBackAction_);

		arrangeMenu->addSeparator();

		arrangeMenu->addAction(groupAction_);

		arrangeMenu->addAction(ungroupAction_);



		QMenu *alignMenu = menu.addMenu("Align / Distribute");

		QMenu *alignSub = alignMenu->addMenu("Align");

		alignSub->addAction(alignLeftAction_);

		alignSub->addAction(alignHCenterAction_);

		alignSub->addAction(alignRightAction_);

		alignSub->addSeparator();

		alignSub->addAction(alignTopAction_);

		alignSub->addAction(alignVCenterAction_);

		alignSub->addAction(alignBottomAction_);

		QMenu *distSub = alignMenu->addMenu("Distribute");

		distSub->addAction(distributeHCentersAction_);

		distSub->addAction(distributeVCentersAction_);

		distSub->addSeparator();

		distSub->addAction(distributeHGapsAction_);

		distSub->addAction(distributeVGapsAction_);

		distSub->addSeparator();

		distSub->addAction(distributeHGapsAllAction_);

		distSub->addAction(distributeVGapsAllAction_);



		QMenu *layerMenu = menu.addMenu("Layer");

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
			QAction *newLayerAction = layerMenu->addAction("+ New Layer");
			newLayerAction->setEnabled(hasSelection);
			connect(newLayerAction, &QAction::triggered, this, [this]() {
				moveSelectionToNewLayer();
			});
		}

		layerMenu->addSeparator();
		layerMenu->addAction(maskSelectionAction_);



		QMenu *imageMenu = menu.addMenu("Image");

		imageMenu->addAction(traceImageAction_);

		const bool hasImageSelection = (selectedImageShapeIndex() >= 0);

		QAction *autoSplitAction = imageMenu->addAction("Auto-split image (preview)…");

		autoSplitAction->setEnabled(hasImageSelection);

		connect(autoSplitAction, &QAction::triggered, this, [this]() {

			autoSplitSelectedImagePreview();

		});

		QAction *hueSplitAction = imageMenu->addAction("Split into hue layers");

		hueSplitAction->setEnabled(hasImageSelection);

		connect(hueSplitAction, &QAction::triggered, this, [this]() {

			splitSelectedImageIntoHueLayers();

		});

		imageMenu->addSeparator();

		if (aiRemoveBackgroundAction_) imageMenu->addAction(aiRemoveBackgroundAction_);

		if (aiUpscaleImage2xAction_) imageMenu->addAction(aiUpscaleImage2xAction_);

		imageMenu->addSeparator();

		imageMenu->addAction(maskImageWithSelectionAction_);

		imageMenu->addAction(maskImageWithSelectionEvenOddAction_);

		imageMenu->addAction(clearImageMaskAction_);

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

		if (keepLayerPropsOnSelectionChange_) {

			// Don't close the panel. Defer clearing the flag to the next
			// event loop iteration so it survives ALL selection changes during
			// the current synchronous rebuild (showStructuredDoc triggers both
			// a clear-items and a re-select, each of which fires selectionChanged).
			QTimer::singleShot(0, this, [this]() {
				keepLayerPropsOnSelectionChange_ = false;
			});

		} else {
			setLayerPropertiesVisible(false);

		}

		// Only update properties visibility when selection state actually changes
		// This prevents closing the panel when typing in input boxes (which triggers selection change events)
		static bool hadSelection = false;
		if (hasSelection != hadSelection) {
			setObjectPropertiesVisible(hasSelection && !layerPropsVisible_);
			hadSelection = hasSelection;
		}

		updatePropertiesDockVisibility();

		if (selectionInfoLabel_) {

			QString info;

			if (!indices.isEmpty() && structuredDoc_.has_value()) {

				if (indices.size() == 1) {

					const int idx = indices.first();

					if (idx >= 0 && idx < structuredDoc_->shapes.size()) {

						const auto &shape = structuredDoc_->shapes[idx];

						const QString typeName = (shape.type == laserapp::SvgShapeType::Image)

							? "Image"

							: "Object";

						QString layerName;

						if (shape.layerIndex >= 0 && shape.layerIndex < structuredDoc_->layers.size()) {

							layerName = structuredDoc_->layers[shape.layerIndex].name;

							if (layerName.trimmed().isEmpty()) {

								layerName = QString("Layer %1").arg(shape.layerIndex + 1);

							}

						}

						info = layerName.isEmpty() ? typeName : QString("%1 (%2)").arg(typeName, layerName);

					}

				} else {

					info = QString("%1 objects selected").arg(indices.size());

				}

			}

			selectionInfoLabel_->setText(info);

		}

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

	createGrblDock();

	createRunJobDock();

	createLayerToolbarCompartment();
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
		if (ProfilesManager::instance().machines().isEmpty()) {
			qDebug() << "[AutoDiscovery] Machine library is empty, starting auto-discovery on startup";
			if (discoveredMachinesCompartment_) {
				qDebug() << "[AutoDiscovery] Compartment pointer valid, making visible";
				qDebug() << "[AutoDiscovery] Canvas container: " << canvasContainer_ << " visible: " << (canvasContainer_ ? canvasContainer_->isVisible() : false);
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
				discoveredMachinesCompartment_->show();
				discoveredMachinesCompartment_->setVisible(true);
				discoveredMachinesCompartment_->move(this->width() / 2 - 200, this->height() / 2 - 175);
#endif
				discoveredMachinesCompartment_->raise();
				discoveredMachinesCompartment_->activateWindow();
				qDebug() << "[AutoDiscovery] Discovery compartment shown at (" << discoveredMachinesCompartment_->x() << "," << discoveredMachinesCompartment_->y() << ") size: " << discoveredMachinesCompartment_->size();
				qDebug() << "[AutoDiscovery] Compartment visible: " << discoveredMachinesCompartment_->isVisible();
				// Start network scan to find machines
				QTimer::singleShot(100, discoveredMachinesCompartment_, &DiscoveredMachinesCompartment::startAutoDiscoveryScan);
			} else {
				qDebug() << "[AutoDiscovery] ERROR - discoveredMachinesCompartment_ is nullptr!";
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

	preview_->onShapeEdited = [this](int shapeIndex, const laserapp::SvgShape &shape, QString label) {
		qDebug() << "[onShapeEdited] Called with index:" << shapeIndex << "label:" << label;

		if (!structuredDoc_.has_value()) {
			qDebug() << "[onShapeEdited] No structured document, returning";
			return;
		}

		if (shapeIndex < 0 || shapeIndex >= structuredDoc_->shapes.size()) {
			qDebug() << "[onShapeEdited] Invalid shape index, returning";
			return;
		}

		qDebug() << "[onShapeEdited] Pushing ReplaceDocumentCommand";
		auto before = *structuredDoc_;

		auto after = before;

		after.shapes[shapeIndex] = shape;

		undoStack_.push(new ReplaceDocumentCommand(

			this,

			label.trimmed().isEmpty() ? QString("Edit Nodes") : label,

			before,

			after));

		qDebug() << "[onShapeEdited] Command pushed";
	};


	// Process button overlay callback
	preview_->onProcessButtonClicked = [this]() {
		processJob();
	};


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

		connectionGroup->setChecked(false);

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

		grblJogZPosButton_ = new QPushButton("⬆ Z+", container);

		grblJogZPosButton_->setMinimumHeight(32);

		grblJogZPosButton_->setStyleSheet(jogBtnStyle);

		grblJogZNegButton_ = new QPushButton("⬇ Z-", container);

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
	frameAgainButton_ = new QPushButton("↻ Frame Again", container);
	frameAgainButton_->setMinimumHeight(32);
	frameAgainButton_->setStyleSheet("font-weight: bold; background-color: #4CAF50; color: white;");
	frameAgainButton_->setToolTip("Repeat the last frame operation (visible during framing mode)");
	frameAgainButton_->setVisible(false);

		auto *grblFrameSettingsButton = new QPushButton("⚙", container);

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



		grblProgressLabel_ = new QLabel("Idle", container);

		jobLayout->addWidget(grblProgressLabel_);



		jobGroupLayout->addWidget(jobBody);

		jobBody->setVisible(true);

		connect(jobGroup, &QGroupBox::toggled, jobBody, &QWidget::setVisible);

		jobGroup->setLayout(jobGroupLayout);

		queueContainerLayout->addWidget(jobGroup);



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

		consoleInputRow->addWidget(grblConsoleInput_, 1);

		consoleInputRow->addWidget(consoleSendBtn);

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



		addDockWidget(Qt::BottomDockWidgetArea, grblConnectionDock_);

		addDockWidget(Qt::BottomDockWidgetArea, grblMovementDock_);

		addDockWidget(Qt::BottomDockWidgetArea, grblQueueDock_);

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

			grblPortCombo_->clear();

			grblPortCombo_->addItems(grbl_.availablePorts());

			const int idx = grblPortCombo_->findText(current);

			if (idx >= 0) {

				grblPortCombo_->setCurrentIndex(idx);

			} else if (!current.trimmed().isEmpty()) {

				// Keep any custom entry (e.g. TCP host:port) across refresh.

				grblPortCombo_->addItem(current);

				grblPortCombo_->setCurrentIndex(grblPortCombo_->count() - 1);

			}

		};



		auto saveGrblUiSettings = [this] {

			if (!grblPortCombo_ || !grblBaudCombo_ || !grblFirmwareCombo_) {

				return;

			}

			QSettings s("AxisGlam", "AxisGlam");

			const QString port = grblPortCombo_->currentText().trimmed();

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

			const QString t = text.trimmed();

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

		QTimer::singleShot(0, this, [this]() {

			if (!grblConnectButton_ || !grblPortCombo_) {

				return;

			}

			const QString port = grblPortCombo_->currentText().trimmed();

			if (port.isEmpty()) {

				return;

			}

			if (grbl_.isConnected()) {

				return;

			}

			if (!grblConnectButton_->isEnabled()) {

				return;

			}

			if (grblAutoDetector_ && grblAutoDetector_->isRunning()) {

				return;

			}

			grblConnectButton_->click();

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

			// Check if selected controller type is supported.

			if (controllerType_ != QStringLiteral("grbl")) {

				const auto info = laserapp::ControllerRegistry::instance().infoFor(controllerType_);

				const QString name = info.displayName.isEmpty() ? controllerType_ : info.displayName;

				QMessageBox::information(this, QStringLiteral("Controller Not Yet Implemented"),

					QStringLiteral("The '%1' controller backend is not yet fully implemented.\n\n"

"Currently GRBL, Ruida DSP, Smoothieware, Galvo, and Industrial (Modbus TCP) controllers are supported.\n\n"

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

			const QString port = grblPortCombo_->currentText().trimmed();

			const int baud = grblBaudCombo_->currentText().toInt();

			if (port.isEmpty()) {

				statusBar()->showMessage("Select a serial port.", 2500);

				return;

			}

			const bool isSerial = isSerialPortName(port);

			if (isSerial) {

				if (grblAssertDtrCheck_) {

					grbl_.setAssertDtrRts(grblAssertDtrCheck_->isChecked());

				}

				if (!grbl_.connectTo(port, baud, &err)) {

					QMessageBox::critical(this, "GRBL Connect Failed", err);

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

				QMessageBox::critical(this, "GRBL Connect Failed", err);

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

				statusBar()->showMessage("Info failed (not connected or busy).", 2500);

			}

		});

		connect(grblUnlockButton_, &QPushButton::clicked, this, [this] {
			// Try active controller first
			if (auto *ctrl = getActiveController()) {
				if (ctrl->connectionState() == laserapp::ConnectionState::Connected) {
					if (ctrl->unlock()) {
						statusBar()->showMessage(QString("%1: Unlocked").arg(ctrl->displayName()), 2500);
					} else {
						statusBar()->showMessage(QString("%1: Unlock failed").arg(ctrl->displayName()), 2500);
					}
					return;
				}
			}

			// Fallback to GRBL
			const QString fw = grblFirmwareCombo_ ? grblFirmwareCombo_->currentData().toString().trimmed().toLower() : QStringLiteral("grbl");
			if (fw == QStringLiteral("marlin")) {
				statusBar()->showMessage("Unlock is not supported for Marlin here.", 2500);
				return;
			}
			if (!grbl_.sendImmediateLine("$X")) {
				statusBar()->showMessage("Unlock failed (not connected or busy).", 2500);
			}
		});

		connect(grblHomeButton_, &QPushButton::clicked, this, [this] {
			// Try active controller first
			if (auto *ctrl = getActiveController()) {
				if (ctrl->connectionState() == laserapp::ConnectionState::Connected) {
					if (ctrl->home()) {
						statusBar()->showMessage(QString("%1: Homing...").arg(ctrl->displayName()), 2500);
					} else {
						statusBar()->showMessage(QString("%1: Home failed").arg(ctrl->displayName()), 2500);
					}
					return;
				}
			}

			// Fallback to GRBL
			const QString fw = grblFirmwareCombo_ ? grblFirmwareCombo_->currentData().toString().trimmed().toLower() : QStringLiteral("grbl");
			const QString cmd = (fw == QStringLiteral("marlin")) ? QStringLiteral("G28") : QStringLiteral("$H");
			if (!grbl_.sendImmediateLine(cmd)) {
				statusBar()->showMessage("Home failed (not connected or busy).", 2500);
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
						statusBar()->showMessage(QString("%1: Paused").arg(ctrl->displayName()), 2500);
					} else {
						statusBar()->showMessage(QString("%1: Pause failed").arg(ctrl->displayName()), 2500);
					}
					updateGrblQueueUi();
					return;
				}
			}

			// Fallback to GRBL
			if (!grbl_.pause()) {
				statusBar()->showMessage("Pause failed (not connected or not sending).", 2500);
			}
			updateGrblQueueUi();
		});

		connect(grblResumeButton_, &QPushButton::clicked, this, [this] {
			// Try active controller first
			if (auto *ctrl = getActiveController()) {
				if (ctrl->connectionState() == laserapp::ConnectionState::Connected) {
					if (ctrl->resume()) {
						statusBar()->showMessage(QString("%1: Resumed").arg(ctrl->displayName()), 2500);
					} else {
						statusBar()->showMessage(QString("%1: Resume failed").arg(ctrl->displayName()), 2500);
					}
					updateGrblQueueUi();
					return;
				}
			}

			// Fallback to GRBL
			if (!grbl_.resume()) {
				statusBar()->showMessage("Resume failed (not connected or not sending).", 2500);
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

				statusBar()->showMessage("Check mode is GRBL-only ($C).", 2500);

				return;

			}

			if (!grbl_.sendImmediateLine("$C")) {

				statusBar()->showMessage("Check mode toggle failed (not connected or busy).", 2500);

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

				statusBar()->showMessage("Command send failed.", 2500);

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
		if (mt == QStringLiteral("smoothie")) {
			return SendMethod::GcodeController;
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

void MainWindow::createToolCompartments() {
		// Tool compartment overlay – floats on top of left side of canvas
		leftToolCompartmentContainer_ = new QWidget(canvasContainer_);
		leftToolCompartmentContainer_->setObjectName(QStringLiteral("ToolCompartmentOverlay"));
		leftToolCompartmentContainer_->setAttribute(Qt::WA_StyledBackground, true);
		leftToolCompartmentContainer_->setStyleSheet(
			"QWidget#ToolCompartmentOverlay {"
			" background: qlineargradient(x1:0, y1:0, x2:0, y2:1,"
			"   stop:0 rgba(18, 22, 32, 0.95), stop:0.5 rgba(12, 16, 24, 0.93),"
			"   stop:1 rgba(8, 10, 18, 0.90));"
			" border: 1px solid rgba(64, 180, 255, 0.18);"
			" border-top: 1px solid rgba(100, 200, 255, 0.25);"
			" border-radius: 12px;"
			"}");
		
		const int kCompartmentWidth = 52;
		leftToolCompartmentContainer_->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Preferred);
		leftToolCompartmentContainer_->setFixedWidth(kCompartmentWidth);
		
		// Add shadow effect - subtle blue glow
		{
			auto *shadow = new QGraphicsDropShadowEffect(leftToolCompartmentContainer_);
			shadow->setBlurRadius(24);
			shadow->setColor(QColor(30, 120, 220, 70));
			shadow->setOffset(0, 4);
			leftToolCompartmentContainer_->setGraphicsEffect(shadow);
		}
		
		auto *containerLayout = new QVBoxLayout(leftToolCompartmentContainer_);
		containerLayout->setContentsMargins(4, 6, 4, 6);
		containerLayout->setSpacing(0);
		
		// Stacked widget holds all compartments
		leftToolCompartmentStack_ = new QStackedWidget(leftToolCompartmentContainer_);
		leftToolCompartmentStack_->setStyleSheet("QStackedWidget { background: transparent; }");
		containerLayout->addWidget(leftToolCompartmentStack_);
		
		// Create all compartments
		createDefaultCompartment();
		createRasterCompartment();
		
		// Setup slide animation
		compartmentSlideAnim_ = new QPropertyAnimation(leftToolCompartmentStack_, "currentIndex", this);
		compartmentSlideAnim_->setDuration(250);
		compartmentSlideAnim_->setEasingCurve(QEasingCurve::OutCubic);
		
		currentCompartmentIndex_ = Default;
		leftToolCompartmentStack_->setCurrentIndex(Default);
		
		// Float over canvas at (1,1) with left/top alignment - not (0,0) which stretches ruler column
		if (auto *cGrid = qobject_cast<QGridLayout*>(canvasContainer_->layout())) {
			cGrid->addWidget(leftToolCompartmentContainer_, 1, 1, Qt::AlignLeft | Qt::AlignTop);
		}
		
		leftToolCompartmentContainer_->setVisible(true);

		// Hide the old left tools bar since the compartment replaces it
		if (leftToolsBar_) leftToolsBar_->setVisible(false);
		leftToolCompartmentContainer_->raise();
		
		if (aiToolsCompartment_) aiToolsCompartment_->setVisible(false);
		updateToolCompartmentForSelection();
	}

void MainWindow:: createLayerToolbarCompartment() {
		// Create the layer toolbar as a floating overlay compartment
		layerToolbarCompartment_ = new LayerToolbarCompartment(canvasContainer_);
		layerToolbarCompartment_->setProperty("compartmentIgnoreDismiss", true);
		// Set initial position before registration (will be overridden by saved state if it exists)
		layerToolbarCompartment_->move(921, 24);
		
		// Register with compartment manager
		if (compartmentManager_) {
#ifndef Q_OS_ANDROID
			compartmentManager_->registerCompartment("LayerToolbar", layerToolbarCompartment_, 45);
			compartmentManager_->setCompartmentDefaultPosition("LayerToolbar", QPointF(921, 24));
#endif
		}
		
		// Keep floating; position when shown
		
		layerToolbarCompartment_->setVisible(false);  // Hidden by default
		layerToolbarCompartment_->raise();
		
		// Wire up compartment controls to update the document (same handlers as toolbar)
		auto updateDocFromCompartment = [this]() {
			if (syncingLayerBasicUi_ || !structuredDoc_.has_value()) return;
			const int idx = qBound(0, activeLayerIndex_, structuredDoc_->layers.size() - 1);
			if (idx < 0 || idx >= structuredDoc_->layers.size()) return;
		};
		
		// Name changes
		auto *nameEdit = layerToolbarCompartment_->nameEdit();
		connect(nameEdit, &QLineEdit::editingFinished, this, [this, nameEdit]() {
			if (syncingLayerBasicUi_ || !structuredDoc_.has_value()) return;
			const int idx = qBound(0, activeLayerIndex_, structuredDoc_->layers.size() - 1);
			if (idx >= 0 && idx < structuredDoc_->layers.size()) {
				structuredDoc_->layers[idx].name = nameEdit->text();
				// Also update toolbar for consistency
				if (layerPropsToolbarName_) layerPropsToolbarName_->setText(nameEdit->text());
				keepLayerPropsOnSelectionChange_ = true;  // Keep layer properties open during edit
				applyDocument(*structuredDoc_, true);
				syncLayersUiFromDoc();
			}
		});
		
		// Type changes
		auto *typeCombo = layerToolbarCompartment_->typeCombo();
		connect(typeCombo, QOverload<int>::of(&QComboBox::activated), this, [this, typeCombo](int) {
			if (syncingLayerBasicUi_ || !structuredDoc_.has_value()) return;
			const int idx = qBound(0, activeLayerIndex_, structuredDoc_->layers.size() - 1);
			if (idx >= 0 && idx < structuredDoc_->layers.size()) {
				structuredDoc_->layers[idx].opType = opTypeFromIndex(typeCombo->currentIndex());
				if (structuredDoc_->layers[idx].opType == laserapp::LayerOperationType::Engrave) {
					structuredDoc_->layers[idx].engraveMode = laserapp::EngraveMode::Fill;
				}
				if (layerPropsToolbarType_) layerPropsToolbarType_->setCurrentIndex(typeCombo->currentIndex());
				keepLayerPropsOnSelectionChange_ = true;  // Keep layer properties open during edit
				applyDocument(*structuredDoc_, true);
				syncLayersUiFromDoc();
				syncLayerToolbarFromDoc();
			}
		});

		// Mode changes
		auto *modeCombo = layerToolbarCompartment_->modeCombo();
		connect(modeCombo, QOverload<int>::of(&QComboBox::activated), this, [this, modeCombo](int) {
			if (syncingLayerBasicUi_ || !structuredDoc_.has_value()) return;
			const int idx = qBound(0, activeLayerIndex_, structuredDoc_->layers.size() - 1);
			if (idx >= 0 && idx < structuredDoc_->layers.size() &&
				structuredDoc_->layers[idx].opType == laserapp::LayerOperationType::Engrave) {
				structuredDoc_->layers[idx].engraveMode = engraveModeFromIndex(modeCombo->currentIndex());
				if (layerPropsToolbarMode_) layerPropsToolbarMode_->setCurrentIndex(modeCombo->currentIndex());
				keepLayerPropsOnSelectionChange_ = true;  // Keep layer properties open during edit
				applyDocument(*structuredDoc_, true);
				syncLayersUiFromDoc();
			}
		});
		
		// Speed changes
		auto *speedSpin = layerToolbarCompartment_->speedSpin();
		connect(speedSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [this, speedSpin](double) {
			if (syncingLayerBasicUi_ || !structuredDoc_.has_value()) return;
			const int idx = qBound(0, activeLayerIndex_, structuredDoc_->layers.size() - 1);
			if (idx >= 0 && idx < structuredDoc_->layers.size()) {
				structuredDoc_->layers[idx].feedRateMmPerMin = std::max(0.01, speedSpin->value()) * 60.0;
				if (layerPropsToolbarSpeed_) layerPropsToolbarSpeed_->setValue(speedSpin->value());
				keepLayerPropsOnSelectionChange_ = true;  // Keep layer properties open during edit
				applyDocument(*structuredDoc_, true);
			}
		});

		// Power changes
		auto *powerSpin = layerToolbarCompartment_->powerSpin();
		connect(powerSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [this, powerSpin](double) {
			if (syncingLayerBasicUi_ || !structuredDoc_.has_value()) return;
			const int idx = qBound(0, activeLayerIndex_, structuredDoc_->layers.size() - 1);
			if (idx >= 0 && idx < structuredDoc_->layers.size()) {
				const int s = int(std::lround(std::clamp(powerSpin->value(), 0.0, 100.0) * 10.0));
				structuredDoc_->layers[idx].powerS = std::clamp(s, 0, 1000);
				if (layerPropsToolbarPower_) layerPropsToolbarPower_->setValue(powerSpin->value());
				keepLayerPropsOnSelectionChange_ = true;  // Keep layer properties open during edit
				applyDocument(*structuredDoc_, true);
			}
		});

			// Passes changes
		auto *passesSpin = layerToolbarCompartment_->passesSpin();
		connect(passesSpin, QOverload<int>::of(&QSpinBox::valueChanged), this, [this, passesSpin](int) {
			if (syncingLayerBasicUi_ || !structuredDoc_.has_value()) return;
			const int idx = qBound(0, activeLayerIndex_, structuredDoc_->layers.size() - 1);
			if (idx >= 0 && idx < structuredDoc_->layers.size()) {
				structuredDoc_->layers[idx].passes = passesSpin->value();
				if (layerPropsToolbarPasses_) layerPropsToolbarPasses_->setValue(passesSpin->value());
				keepLayerPropsOnSelectionChange_ = true;  // Keep layer properties open during edit
				applyDocument(*structuredDoc_, true);
			}
		});
		
		// Connect Advanced button to show advanced compartment
		connect(layerToolbarCompartment_, &LayerToolbarCompartment::advancedClicked, this, [this]() {
			if (advancedLayerPropertiesCompartment_) {
				advancedLayerPropertiesCompartment_->setVisible(!advancedLayerPropertiesCompartment_->isVisible());
				advancedLayerPropertiesCompartment_->raise();
			}
		});
	}
	
void MainWindow:: createAdvancedLayerPropertiesCompartment() {
		// Create the advanced layer properties as a floating overlay compartment
		advancedLayerPropertiesCompartment_ = new AdvancedLayerPropertiesCompartment(canvasContainer_);
		// Set initial position before registration (will be overridden by saved state if it exists)
		advancedLayerPropertiesCompartment_->move(632, 26);
		
		//Populate penbox combo with available penboxes
		{
			const auto allPb = laserapp::PenboxLibrary::instance().allPenboxes();
			for (const auto &pb : allPb) {
				advancedLayerPropertiesCompartment_->penboxCombo()->addItem(pb.name, pb.name);
			}
		}
		
		// Register with compartment manager
		if (compartmentManager_) {
			compartmentManager_->registerCompartment("AdvancedLayerProperties", advancedLayerPropertiesCompartment_, 46);
			// Set default position (will be overridden by saved state if it exists)
			compartmentManager_->setCompartmentDefaultPosition("AdvancedLayerProperties", QPointF(632, 26));
		}
		
		advancedLayerPropertiesCompartment_->setVisible(false);  // Hidden by default
		advancedLayerPropertiesCompartment_->raise();
		
		// Wobble enable toggle
		auto *wobbleCheck = advancedLayerPropertiesCompartment_->wobbleCheck();
		auto *wobblePatternCombo = advancedLayerPropertiesCompartment_->wobblePatternCombo();
		connect(wobbleCheck, &QCheckBox::toggled, this, [this, wobbleCheck, wobblePatternCombo](bool on) {
			wobblePatternCombo->setEnabled(on);
			if (syncingLayerBasicUi_ || !structuredDoc_.has_value()) return;
			const int idx = qBound(0, activeLayerIndex_, structuredDoc_->layers.size() - 1);
			if (idx >= 0 && idx < structuredDoc_->layers.size()) {
				structuredDoc_->layers[idx].wobbleEnabled = on;
				if (layerPropsToolbarWobble_) layerPropsToolbarWobble_->setChecked(on);
				keepLayerPropsOnSelectionChange_ = true;  // Keep layer properties open during edit
				applyDocument(*structuredDoc_, true);
			}
		});

		// Wobble pattern
		connect(wobblePatternCombo, QOverload<int>::of(&QComboBox::activated), this, [this, wobblePatternCombo](int) {
			if (syncingLayerBasicUi_ || !structuredDoc_.has_value()) return;
			const int idx = qBound(0, activeLayerIndex_, structuredDoc_->layers.size() - 1);
			if (idx >= 0 && idx < structuredDoc_->layers.size()) {
				structuredDoc_->layers[idx].wobblePattern = wobblePatternCombo->currentData().toInt();
				if (layerPropsToolbarWobblePattern_) layerPropsToolbarWobblePattern_->setCurrentIndex(wobblePatternCombo->currentIndex());
				keepLayerPropsOnSelectionChange_ = true;  // Keep layer properties open during edit
				applyDocument(*structuredDoc_, true);
			}
		});
		
	}

void MainWindow:: createMaterialsLibraryCompartment() {
		// Create the materials library as a floating overlay compartment
		materialsLibraryCompartment_ = new MaterialsLibraryCompartment(canvasContainer_);
		
		// Register with compartment manager
		if (compartmentManager_) {
			compartmentManager_->registerCompartment("MaterialsLibrary", materialsLibraryCompartment_, 44);
			// Set default position (will be overridden by saved state if it exists)
			compartmentManager_->setCompartmentDefaultPosition("MaterialsLibrary", QPointF(863, 18));
		}
		
		materialsLibraryCompartment_->setVisible(false);  // Hidden by default
		materialsLibraryCompartment_->move(1100, 150);  // Top-right on canvas
	}

void MainWindow::createAiToolsDock() {

		aiToolsDock_ = new QDockWidget(QStringLiteral("AI Tools"), this);

		aiToolsDock_->setObjectName(QStringLiteral("AiToolsDock"));

		aiToolsDock_->setAllowedAreas(Qt::NoDockWidgetArea);  // Force floating

		aiToolsDock_->setFeatures(QDockWidget::DockWidgetClosable | QDockWidget::DockWidgetMovable | QDockWidget::DockWidgetFloatable);
		
		aiToolsDock_->setFloating(true);  // Start as floating window



		aiToolsPanel_ = new laserapp::ai::AiToolsPanel(aiToolsDock_);

		applyModernPanelStyle(aiToolsPanel_);

		installAdvanceOnEnter(aiToolsPanel_);

		aiToolsDock_->setWidget(aiToolsPanel_);

		addDockWidget(Qt::RightDockWidgetArea, aiToolsDock_);

		aiToolsDock_->setVisible(false);



		// Connect apply callback

		aiToolsPanel_->onApplyRequested = [this](laserapp::ai::AiToolsPanel::Operation op) {

			// Finalize the preview - it's already applied to the shape

			if (aiPreviewActive_) {

				aiPreviewOriginalHref_.clear();

				aiPreviewShapeIndex_ = -1;

				aiPreviewActive_ = false;

				setDirty(true);

				statusBar()->showMessage(QStringLiteral("AI operation applied"), 2000);

			} else {

				// No preview active, apply directly

				if (op == laserapp::ai::AiToolsPanel::Operation::BackgroundRemoval) {

					aiRemoveBackgroundWithPanelSettings();

				} else if (op == laserapp::ai::AiToolsPanel::Operation::Upscale) {

					aiUpscaleWithPanelSettings();

				}

			}

		};



		// Connect preview callback

		aiToolsPanel_->onPreviewRequested = [this](laserapp::ai::AiToolsPanel::Operation op) {

			aiGenerateLivePreview(op);

		};

		

		// Connect cancel callback

		aiToolsPanel_->onCancelRequested = [this]() {

			aiCancelPreview();

		};



		// Connect settings changed callback for live preview

		aiToolsPanel_->onSettingsChanged = [this]() {

			if (aiToolsPanel_->isLivePreviewEnabled()) {

				aiGenerateLivePreview(aiToolsPanel_->currentOperation());

			}

		};



		// Toggle action wiring

		if (toggleAiToolsDockAction_) {

			QSignalBlocker b(toggleAiToolsDockAction_);

			toggleAiToolsDockAction_->setChecked(false);

			connect(toggleAiToolsDockAction_, &QAction::toggled, this, [this](bool visible) {

				if (aiToolsDock_) {

					aiToolsDock_->setVisible(visible);

					if (visible) {

						aiToolsDock_->raise();

						updateAiToolsPanelForSelection();

					}

				}

			});

		}

		connect(aiToolsDock_, &QDockWidget::visibilityChanged, this, [this](bool visible) {

			if (toggleAiToolsDockAction_) {

				QSignalBlocker b(toggleAiToolsDockAction_);

				toggleAiToolsDockAction_->setChecked(visible);

			}

			if (visible) {

				updateAiToolsPanelForSelection();

			}

		});

	}

	// ========================================================================
	// Shape Library Dock
	// ========================================================================
void MainWindow::createShapeLibraryDock() {
		shapeLibraryDock_ = new QDockWidget(QStringLiteral("Shape Library"), this);
		shapeLibraryDock_->setObjectName(QStringLiteral("ShapeLibraryDock"));
		shapeLibraryDock_->setAllowedAreas(Qt::LeftDockWidgetArea | Qt::RightDockWidgetArea);
		shapeLibraryDock_->setFeatures(QDockWidget::DockWidgetClosable | QDockWidget::DockWidgetMovable | QDockWidget::DockWidgetFloatable);

		// Create the new modern shape library panel
		auto *shapePanel = new laserapp::ShapeLibraryPanel(shapeLibraryDock_);
		
		// Connect shape insertion signal
		connect(shapePanel, &laserapp::ShapeLibraryPanel::shapeInsertRequested, this, 
				[this](const laserapp::ShapeAsset &shape) {
			insertShapeFromAsset(shape);
		});
		
		shapeLibraryDock_->setWidget(shapePanel);
		addDockWidget(Qt::LeftDockWidgetArea, shapeLibraryDock_);
		shapeLibraryDock_->setFloating(false);
		shapeLibraryDock_->setVisible(false);

		// Toggle action
		if (toggleShapeLibraryDockAction_) {
			connect(toggleShapeLibraryDockAction_, &QAction::toggled, this, [this](bool checked) {
				if (shapeLibraryDock_) {
					shapeLibraryDock_->setVisible(checked);
					if (checked) {
						shapeLibraryDock_->raise();
					}
				}
			});
			connect(shapeLibraryDock_, &QDockWidget::visibilityChanged, this, [this](bool visible) {
				if (toggleShapeLibraryDockAction_) {
					QSignalBlocker blk(toggleShapeLibraryDockAction_);
					toggleShapeLibraryDockAction_->setChecked(visible);
				}
			});
		}
	}

void MainWindow::createMachineManagerCompartment() {
		// Create the machine manager as a floating overlay compartment
		machineManagerCompartment_ = new MachineManagerCompartment(canvasContainer_);
		
		// Register with compartment manager
		if (compartmentManager_) {
			compartmentManager_->registerCompartment("MachineManager", machineManagerCompartment_, 55);
		}
		
		if (compartmentManager_) {
			QTimer::singleShot(0, this, [this]() {
				if (!machineManagerCompartment_ || !canvasContainer_ || !compartmentManager_) return;
				const int margin = 12;
				const QSize hint = machineManagerCompartment_->sizeHint();
				const int w = std::max(hint.width(), machineManagerCompartment_->width());
				const int h = std::max(hint.height(), machineManagerCompartment_->height());
				const int x = canvasContainer_->width() - w - margin;
				const int y = margin;
				compartmentManager_->setCompartmentDefaultPosition("MachineManager", QPointF(x, y));
			});
		}
		
		machineManagerCompartment_->setVisible(false);  // Start hidden, toggle by clicking status bar
		machineManagerCompartment_->raise();
		
		// Populate initial machine list
		refreshMachineManagerCompartment();
		
		// Probe xTool WiFi connection if the active machine has wifiHost configured
		QTimer::singleShot(500, this, [this]() {
			const QString active = ProfilesManager::instance().activeMachineName();
			qDebug() << "[xTool WiFi] startup probe: active machine=" << active << "xtoolWifiHost_=" << xtoolWifiHost_;
			if (active.isEmpty()) return;
			const auto mp = ProfilesManager::instance().machineByName(active);
			qDebug() << "[xTool WiFi] startup probe: profile extras keys=" << mp.extras.keys();
			if (mp.extras.contains(QStringLiteral("wifiHost"))) {
				xtoolWifiHost_ = mp.extras.value(QStringLiteral("wifiHost")).toString().trimmed();
				xtoolWifiHostConfigured_ = !xtoolWifiHost_.isEmpty();
				if (mp.extras.contains(QStringLiteral("wifiPort"))) {
					xtoolWifiPort_ = std::clamp(mp.extras.value(QStringLiteral("wifiPort")).toInt(8080), 1, 65535);
				}
				saveMachineType();
				probeXtoolWifiConnection();
			} else if (!xtoolWifiHost_.trimmed().isEmpty()) {
				// Even without extras, probe the default/saved host
				probeXtoolWifiConnection();
			}
		});
		
		// Wire up machine selection changes
		connect(machineManagerCompartment_, &MachineManagerCompartment::machineSelectionChanged,
				this, [this](const QString &machineName) {
			if (machineName.isEmpty() || machineName.startsWith("(")) return;
			
			// Update active machine
			ProfilesManager::instance().setActiveMachine(machineName);
			
			// Check if the new machine has WiFi settings
			const auto mp = ProfilesManager::instance().machineByName(machineName);
			if (mp.extras.contains(QStringLiteral("wifiHost"))) {
				xtoolWifiHost_ = mp.extras.value(QStringLiteral("wifiHost")).toString().trimmed();
				xtoolWifiHostConfigured_ = !xtoolWifiHost_.isEmpty();
				if (mp.extras.contains(QStringLiteral("wifiPort"))) {
					xtoolWifiPort_ = std::clamp(mp.extras.value(QStringLiteral("wifiPort")).toInt(8080), 1, 65535);
				}
				saveMachineType();
				xtoolWifiConnected_ = false;  // reset until probe confirms
				probeXtoolWifiConnection();
			} else {
				xtoolWifiConnected_ = false;
			}
			
			// Update UI status
			updateMachineStatus();
			updateMachineManagerConnectionStatus();
			
			// Show success notification (optional)
			if (statusBar()) {
				statusBar()->showMessage(QString("Switched to machine: %1").arg(machineName), 3000);
			}
		});
		
		// Wire up manage button
		connect(machineManagerCompartment_, &MachineManagerCompartment::manageButtonClicked,
				this, [this]() {
			// Toggle the auto-discovery compartment only
			bool shouldShow = discoveredMachinesCompartment_ && !discoveredMachinesCompartment_->isVisible();
			
			if (shouldShow && canvasContainer_) {
				int centerX = canvasContainer_->width() / 2;
				int startY = 150;
				if (discoveredMachinesCompartment_) {
					discoveredMachinesCompartment_->move(centerX - 210, startY);
					discoveredMachinesCompartment_->setVisible(true);
					discoveredMachinesCompartment_->raise();
				}
			} else {
				if (discoveredMachinesCompartment_) {
					discoveredMachinesCompartment_->setVisible(false);
				}
			}
		});
		
		// Update connection status (initially disconnected)
		updateMachineManagerConnectionStatus();
	}
	
void MainWindow::createMachineLibraryCompartment() {
		// Create the machine library compartment as a floating overlay
		machineLibraryCompartment_ = new MachineLIbraryCompartment(canvasContainer_);
		
		// Connect signals
		connect(machineLibraryCompartment_, &MachineLIbraryCompartment::editMachineRequested,
				this, [this](const QString &machineName) {
			if (machineEditorCompartment_ && canvasContainer_) {
				// Position editor in center when opening
				int centerX = canvasContainer_->width() / 2;
				int centerY = canvasContainer_->height() / 2;
				machineEditorCompartment_->move(centerX - 210, centerY - 260);
				machineEditorCompartment_->loadMachine(machineName);
				machineEditorCompartment_->setVisible(true);
				machineEditorCompartment_->raise();
			}
		});
		connect(machineLibraryCompartment_, &MachineLIbraryCompartment::newMachineRequested,
				this, [this]() {
			if (machineEditorCompartment_ && canvasContainer_) {
				// Position editor in center when opening
				int centerX = canvasContainer_->width() / 2;
				int centerY = canvasContainer_->height() / 2;
				machineEditorCompartment_->move(centerX - 210, centerY - 260);
				machineEditorCompartment_->newMachine();
				machineEditorCompartment_->setVisible(true);
				machineEditorCompartment_->raise();
			}
		});
		
		// Register with compartment manager
		if (compartmentManager_) {
			compartmentManager_->registerCompartment("MachineLibrary", machineLibraryCompartment_, 52);
		}
		
		machineLibraryCompartment_->setVisible(false);  // Start hidden
		machineLibraryCompartment_->raise();
	}

void MainWindow::createDiscoveredMachinesCompartment() {
		// Create the discovered machines compartment
		discoveredMachinesCompartment_ = new DiscoveredMachinesCompartment(canvasContainer_);
		
		// Connect signals
		connect(discoveredMachinesCompartment_, &DiscoveredMachinesCompartment::machineAdded,
				this, [this](const QString &machineName) {
			if (machineLibraryCompartment_) {
				machineLibraryCompartment_->refreshMachineList();
			}
			// Also refresh the machine manager so the new machine appears in the selections
			refreshMachineManagerCompartment();

			// Set this machine as the active machine
			ProfilesManager::instance().setActiveMachine(machineName);

			// Check if this is an xTool WiFi machine and activate WiFi connection
			const auto mp = ProfilesManager::instance().machineByName(machineName);
			const auto ex = mp.extras;
			if (ex.contains(QStringLiteral("wifiHost"))) {
				xtoolWifiHost_ = ex.value(QStringLiteral("wifiHost")).toString().trimmed();
				xtoolWifiHostConfigured_ = !xtoolWifiHost_.isEmpty();
				xtoolWifiPort_ = 8080;
				if (ex.contains(QStringLiteral("wifiPort"))) {
					xtoolWifiPort_ = std::clamp(ex.value(QStringLiteral("wifiPort")).toInt(8080), 1, 65535);
				}
				saveMachineType();
				probeXtoolWifiConnection();
			}

			updateMachineStatus();
		});
		connect(discoveredMachinesCompartment_, &DiscoveredMachinesCompartment::machineConfigured,
				this, [this](const QString &machineId) {
			if (!machineEditorCompartment_ || !canvasContainer_ || !discoveredMachinesCompartment_) return;
			const auto discovered = discoveredMachinesCompartment_->getDiscoveredMachines();
			for (const auto &dm : discovered) {
				if (dm.id != machineId) continue;
				QString type = dm.machineType.trimmed();
				if (type == "xtool_wifi") type = "grbl_laser";
				// Position editor in center when opening
				int centerX = canvasContainer_->width() / 2;
				int centerY = canvasContainer_->height() / 2;
				machineEditorCompartment_->move(centerX - 210, centerY - 260);
				machineEditorCompartment_->setPrefilledData(dm.displayName, type, dm.connectionStr);
				machineEditorCompartment_->setVisible(true);
				machineEditorCompartment_->raise();
				break;
			}
		});
		connect(discoveredMachinesCompartment_, &DiscoveredMachinesCompartment::manualCreateRequested,
				this, [this]() {
			if (machineEditorCompartment_ && canvasContainer_) {
				int centerX = canvasContainer_->width() / 2;
				int centerY = canvasContainer_->height() / 2;
				machineEditorCompartment_->move(centerX - 210, centerY - 260);
				machineEditorCompartment_->newMachine();
				machineEditorCompartment_->setVisible(true);
				machineEditorCompartment_->raise();
			}
		});
		
		// Register with compartment manager
		if (compartmentManager_) {
			compartmentManager_->registerCompartment("DiscoveredMachines", discoveredMachinesCompartment_, 53);
			// Set default position (will be overridden by saved state if it exists)
			compartmentManager_->setCompartmentDefaultPosition("DiscoveredMachines", QPointF(487, 190));
		}
		
		discoveredMachinesCompartment_->setVisible(false);
		discoveredMachinesCompartment_->raise();
	}

void MainWindow::createMachineEditorCompartment() {
		// Create the machine editor compartment
		machineEditorCompartment_ = new MachineEditorCompartment(canvasContainer_);
		
		// Connect signals
		connect(machineEditorCompartment_, &MachineEditorCompartment::machinesSaved,
				this, [this](const QString &machineName) {
			if (machineLibraryCompartment_) {
				machineLibraryCompartment_->refreshMachineList();
			}
			if (machineEditorCompartment_) {
				machineEditorCompartment_->setVisible(false);
			}
		});
		connect(machineEditorCompartment_, &MachineEditorCompartment::editCancelled,
				this, [this]() {
			if (machineEditorCompartment_) {
				machineEditorCompartment_->setVisible(false);
			}
		});
		
		// Register with compartment manager
		if (compartmentManager_) {
			compartmentManager_->registerCompartment("MachineEditor", machineEditorCompartment_, 54);
		}
		
		machineEditorCompartment_->setVisible(false);
		machineEditorCompartment_->raise();
	}

void MainWindow::createAiToolsCompartment() {
		// Create the AI tools compartment as a floating overlay
		aiToolsCompartment_ = new AiToolsCompartment(canvasContainer_);
		
		// Register with compartment manager
		if (compartmentManager_) {
			compartmentManager_->registerCompartment("AiTools", aiToolsCompartment_, 50);
		}
		
		// Place on canvas grid at left side
		if (auto *cGrid = qobject_cast<QGridLayout*>(canvasContainer_->layout())) {
			cGrid->addWidget(aiToolsCompartment_, 1, 1, Qt::AlignLeft | Qt::AlignVCenter);
		}
		
		aiToolsCompartment_->setVisible(false);  // Start hidden, toggle by clicking AI button
		aiToolsCompartment_->raise();
		
		// Any button opens the AI Tools dock with the selected operation
		connect(aiToolsCompartment_, &AiToolsCompartment::operationRequested, this, [this](int opIndex) {
			if (!aiToolsDock_ || !aiToolsPanel_) return;
			auto op = static_cast<laserapp::ai::AiToolsPanel::Operation>(opIndex);
			aiToolsPanel_->setCurrentOperation(op);
			aiToolsDock_->setVisible(true);
			aiToolsDock_->raise();
			updateAiToolsPanelForSelection();
			if (toggleAiToolsDockAction_) {
				QSignalBlocker b(toggleAiToolsDockAction_);
				toggleAiToolsDockAction_->setChecked(true);
			}
		});
	}

void MainWindow::createHeightMapCompartment() {
	heightMapCompartment_ = new HeightMapCompartment(canvasContainer_);

	// Register with compartment manager
	if (compartmentManager_) {
		compartmentManager_->registerCompartment("HeightMap", heightMapCompartment_, 56);
	}

	heightMapCompartment_->setVisible(false);
	heightMapCompartment_->raise();

	// Wire up scanner and height map
	heightMapCompartment_->setContext(heightMapScanner_, sensorManager_, preview_, activeHeightMap_);

	// Create overlay item and attach to view
	auto *overlayItem = new HeightMapOverlayItem();
	preview_->setHeightMapOverlay(overlayItem);
	heightMapCompartment_->setOverlayItem(overlayItem);

	// Handle scan requests
	connect(heightMapCompartment_, &HeightMapCompartment::scanRequested,
	        this, [this](const QRectF &area, int cols, int rows,
	                     double feed, double safeZ, double settleMs, int avgCount) {
		if (!heightMapScanner_ || !sensorManager_) return;
		auto *sensor = sensorManager_->primarySensor();
		if (!sensor || !getActiveController()) return;

		laserapp::HeightMapScanConfig config;
		config.areaMm = area;
		config.cols = cols;
		config.rows = rows;
		config.probeFeedMmPerMin = feed;
		config.safeZMm = safeZ;
		config.settleTimeMs = settleMs;
		config.averagingCount = avgCount;

		heightMapScanner_->startScan(config, getActiveController(), sensor);
	});

	// Handle scan completion: copy map data to active
	connect(heightMapScanner_, &laserapp::HeightMapScanner::scanCompleted,
	        this, [this](const laserapp::HeightMap &map) {
		if (activeHeightMap_) {
			*activeHeightMap_ = map;
			heightMapCompartment_->updateStats();
		}
	});

	// Save/load
	connect(heightMapCompartment_, &HeightMapCompartment::saveRequested,
	        this, [this]() {
		if (!activeHeightMap_) return;
		const QString path = QFileDialog::getSaveFileName(
			this, "Save Height Map", QString(), "Height Map JSON (*.json)");
		if (!path.isEmpty())
			activeHeightMap_->saveToFile(path);
	});

	connect(heightMapCompartment_, &HeightMapCompartment::loadRequested,
	        this, [this]() {
		const QString path = QFileDialog::getOpenFileName(
			this, "Load Height Map", QString(), "Height Map JSON (*.json)");
		if (path.isEmpty()) return;
		auto loaded = laserapp::HeightMap::loadFromFile(path);
		if (!loaded.isEmpty() && activeHeightMap_) {
			*activeHeightMap_ = loaded;
			heightMapCompartment_->updateStats();
		}
	});

	// Pause/cancel
	connect(heightMapCompartment_, &HeightMapCompartment::scanPauseToggled,
	        this, [this]() {
		if (!heightMapScanner_) return;
		if (heightMapScanner_->state() == laserapp::HeightMapScanner::ScanState::Running)
			heightMapScanner_->pauseScan();
		else if (heightMapScanner_->state() == laserapp::HeightMapScanner::ScanState::Paused)
			heightMapScanner_->resumeScan();
	});

	connect(heightMapCompartment_, &HeightMapCompartment::scanCancelled,
	        this, [this]() {
		if (heightMapScanner_)
			heightMapScanner_->cancelScan();
	});
}

void MainWindow::insertShapeFromAsset(const laserapp::ShapeAsset &asset) {
		if (!structuredDoc_.has_value()) {
			// Create a new document
			newDocumentFromTemplate();
		}
		if (!structuredDoc_.has_value()) return;

		laserapp::SvgDocument before = *structuredDoc_;
		laserapp::SvgDocument after = before;

		// Load and parse the SVG file
		QFile file(asset.filePath);
		if (!file.open(QIODevice::ReadOnly)) {
			if (statusBar()) {
				statusBar()->showMessage(QString("Failed to load shape: %1").arg(asset.name), 3000);
			}
			return;
		}
		
		QByteArray svgData = file.readAll();
		file.close();
		
		// Parse the SVG to get the shapes
		auto parseResult = laserapp::tryParseStructuredSvg(svgData, laserapp::StructuredSvgMode::BestEffortEditable);
		if (!parseResult.doc.has_value() || parseResult.doc->shapes.isEmpty()) {
			if (statusBar()) {
				statusBar()->showMessage(QString("Failed to parse shape: %1").arg(asset.name), 3000);
			}
			return;
		}
		
		// Get the first shape from the parsed SVG
		laserapp::SvgShape importedShape = parseResult.doc->shapes[0];
		
		// Scale to reasonable size (20mm) and center on work area
		QRectF shapeBounds = importedShape.path.boundingRect();
		if (!shapeBounds.isEmpty()) {
			double targetSizeMm = 20.0;
			double scaleFactor = targetSizeMm / qMax(shapeBounds.width(), shapeBounds.height());
			QTransform xform;
			xform.translate(-shapeBounds.center().x(), -shapeBounds.center().y());
			xform.scale(scaleFactor, scaleFactor);
			importedShape.path = xform.map(importedShape.path);
		}
		
		// Place at work area center
		const QRectF wa = workAreaRect();
		importedShape.translate = wa.center();
		importedShape.layerIndex = activeLayerIndex_;
		importedShape.outputEnabled = true;
		importedShape.style.fillNone = true;

		const int strokeLayer = (activeLayerIndex_ >= 0 && activeLayerIndex_ < after.layers.size())
			? activeLayerIndex_ : 0;
		if (strokeLayer < after.layers.size()) {
			importedShape.style.stroke = after.layers[strokeLayer].color;
		}

		int newIdx = after.shapes.size();
		after.shapes.push_back(std::move(importedShape));
		pendingReselectIndices_ = {newIdx};
		undoStack_.push(new ReplaceDocumentCommand(this, QString("Insert %1").arg(asset.name), before, after));
		statusBar()->showMessage(QString("Inserted '%1' shape.").arg(asset.name), 2000);
	}


void MainWindow::refreshMachineManagerCompartment() {
		if (!machineManagerCompartment_) return;
		
		// Get all machine profiles
		const auto machines = ProfilesManager::instance().machines();
		QStringList machineNames;
		for (const auto &m : machines) {
			if (!m.name.trimmed().isEmpty()) {
				machineNames.append(m.name);
			}
		}
		const QString activeMachine = ProfilesManager::instance().activeMachineName();
		
		// Update the compartment
		machineManagerCompartment_->refreshMachineList(machineNames, activeMachine);
	}

// ---------------------------------------------------------------------------
// Phase 6-9 compartment creation
// ---------------------------------------------------------------------------

void MainWindow::createMachineControlCompartment() {
	using namespace laserapp;
	machineControlCompartment_ = new MachineControlCompartment(canvasContainer_);

	if (compartmentManager_) {
		compartmentManager_->registerCompartment(
			QStringLiteral("MachineControl"), machineControlCompartment_, 56);

		QTimer::singleShot(0, this, [this]() {
			if (!machineControlCompartment_ || !canvasContainer_ || !compartmentManager_) return;
			const int margin = 12;
			const QSize hint = machineControlCompartment_->sizeHint();
			const int w = std::max(hint.width(), machineControlCompartment_->width());
			const int x = canvasContainer_->width() - w - margin;
			const int y = 250;
			compartmentManager_->setCompartmentDefaultPosition(
				QStringLiteral("MachineControl"), QPointF(x, y));
		});
	}

	machineControlCompartment_->setVisible(false);
	machineControlCompartment_->raise();

	// Toggle action for panels menu
	toggleMachineControlPanelAction_ = new QAction(QStringLiteral("Machine Control Panel"), this);
	toggleMachineControlPanelAction_->setCheckable(true);
	connect(toggleMachineControlPanelAction_, &QAction::triggered, this, [this](bool checked) {
		if (machineControlCompartment_) {
			machineControlCompartment_->setVisible(checked);
			if (checked) machineControlCompartment_->raise();
		}
	});

	// Set initial category from active machine type
	machineControlCompartment_->setMachineCategory(
		laserapp::categoryForMachineType(machineType_));

	// Wire send-gcode requests to GRBL queue
	connect(machineControlCompartment_, &MachineControlCompartment::sendGcodeRequested,
		this, [this](const QString &gcode) {
			enqueueGrblGcodeJob(QStringLiteral("Manual Command"), gcode, true);
		});

	// Wire controller and session — updated dynamically when connection changes
	if (auto *ctrl = getActiveController())
		machineControlCompartment_->setController(ctrl);
}

void MainWindow::createCamCompartment() {
	using namespace laserapp;
	camCompartment_ = new CamCompartment(canvasContainer_);

	if (compartmentManager_) {
		compartmentManager_->registerCompartment(
			QStringLiteral("CamOperations"), camCompartment_, 57);

		QTimer::singleShot(0, this, [this]() {
			if (!camCompartment_ || !canvasContainer_ || !compartmentManager_) return;
			const int margin = 12;
			const int x = margin;
			const int y = 300;
			compartmentManager_->setCompartmentDefaultPosition(
				QStringLiteral("CamOperations"), QPointF(x, y));
		});
	}

	camCompartment_->setVisible(false);
	camCompartment_->raise();

	// Toggle action for panels menu
	toggleCamOperationsAction_ = new QAction(QStringLiteral("CAM Operations"), this);
	toggleCamOperationsAction_->setCheckable(true);
	connect(toggleCamOperationsAction_, &QAction::triggered, this, [this](bool checked) {
		if (camCompartment_) {
			camCompartment_->setVisible(checked);
			if (checked) camCompartment_->raise();
		}
	});

	// Wire generated G-code to the GRBL job queue
	connect(camCompartment_, &CamCompartment::gcodeGenerated,
		this, [this](const QString &gcode) {
			enqueueGrblGcodeJob(QStringLiteral("CAM Job"), gcode, false);
		});

	// Feed selected shape contour to CAM when shown
	connect(toggleCamOperationsAction_, &QAction::triggered, this, [this](bool checked) {
		if (checked && camCompartment_ && structuredDoc_.has_value()) {
			QPainterPath combined;
			for (int idx : lastSelectionIndices_) {
				if (idx >= 0 && idx < structuredDoc_->shapes.size()) {
					const auto &shape = structuredDoc_->shapes[idx];
					if (shape.type == laserapp::SvgShapeType::Path && !shape.path.isEmpty())
						combined.addPath(shape.path);
				}
			}
			if (!combined.isEmpty())
				camCompartment_->setContour(combined);
		}
	});
}

void MainWindow::createMonitoringDashboard() {
	using namespace laserapp;
	monitoringDashboard_ = new MonitoringDashboard(canvasContainer_);

	if (compartmentManager_) {
		compartmentManager_->registerCompartment(
			QStringLiteral("MonitoringDashboard"), monitoringDashboard_, 58);

		QTimer::singleShot(0, this, [this]() {
			if (!monitoringDashboard_ || !canvasContainer_ || !compartmentManager_) return;
			const int margin = 12;
			const QSize hint = monitoringDashboard_->sizeHint();
			const int w = std::max(hint.width(), monitoringDashboard_->width());
			const int x = canvasContainer_->width() - w - margin;
			const int y = 450;
			compartmentManager_->setCompartmentDefaultPosition(
				QStringLiteral("MonitoringDashboard"), QPointF(x, y));
		});
	}

	monitoringDashboard_->setVisible(false);
	monitoringDashboard_->raise();

	// Toggle action for panels menu
	toggleMonitoringDashboardAction_ = new QAction(QStringLiteral("Monitoring Dashboard"), this);
	toggleMonitoringDashboardAction_->setCheckable(true);
	connect(toggleMonitoringDashboardAction_, &QAction::triggered, this, [this](bool checked) {
		if (monitoringDashboard_) {
			monitoringDashboard_->setVisible(checked);
			if (checked) monitoringDashboard_->raise();
		}
	});
}

void MainWindow::createRemoteMonitorCompartment() {
	using namespace laserapp;

	// Create the server instance first
	remoteMonitorServer_ = new RemoteMonitorServer(this);

	remoteMonitorCompartment_ = new RemoteMonitorCompartment(canvasContainer_);

	if (compartmentManager_) {
		compartmentManager_->registerCompartment(
			QStringLiteral("RemoteMonitor"), remoteMonitorCompartment_, 59);

		QTimer::singleShot(0, this, [this]() {
			if (!remoteMonitorCompartment_ || !canvasContainer_ || !compartmentManager_) return;
			const int margin = 12;
			const QSize hint = remoteMonitorCompartment_->sizeHint();
			const int w = std::max(hint.width(), remoteMonitorCompartment_->width());
			const int x = canvasContainer_->width() - w - margin;
			const int y = 600;
			compartmentManager_->setCompartmentDefaultPosition(
				QStringLiteral("RemoteMonitor"), QPointF(x, y));
		});
	}

	remoteMonitorCompartment_->setVisible(false);
	remoteMonitorCompartment_->raise();

	// Toggle action for panels menu
	toggleRemoteMonitorAction_ = new QAction(QStringLiteral("Remote Monitor"), this);
	toggleRemoteMonitorAction_->setCheckable(true);
	connect(toggleRemoteMonitorAction_, &QAction::triggered, this, [this](bool checked) {
		if (remoteMonitorCompartment_) {
			remoteMonitorCompartment_->setVisible(checked);
			if (checked) remoteMonitorCompartment_->raise();
		}
	});

	// Wire the server to the compartment
	remoteMonitorCompartment_->setServer(remoteMonitorServer_);
}

void MainWindow::createFleetCompartments() {
	using namespace laserapp;

	// --- Fleet Manager ---
	fleetManager_ = &FleetManager::instance();
	{
		QSettings s;
		fleetManager_->loadFromSettings(s);
	}

	// Wire RemoteMonitorServer to FleetManager
	if (remoteMonitorServer_)
		remoteMonitorServer_->setFleetManager(fleetManager_);

	// Wire fleet manager to remote monitor compartment
	if (remoteMonitorCompartment_)
		remoteMonitorCompartment_->setFleetManager(fleetManager_);

	// --- Fleet Dashboard Compartment (priority 60) ---
	fleetDashboardCompartment_ = new FleetDashboardCompartment(canvasContainer_);
	fleetDashboardCompartment_->setFleetManager(fleetManager_);
	fleetDashboardCompartment_->setVisible(false);

	// Wire session selection
	connect(fleetDashboardCompartment_, &FleetDashboardCompartment::sessionSelectRequested,
		this, [this](const QString &sessionId) {
			if (fleetManager_)
				fleetManager_->setActiveSession(sessionId);
		});

	if (compartmentManager_) {
		compartmentManager_->registerCompartment(
			QStringLiteral("FleetDashboard"), fleetDashboardCompartment_, 60);
		compartmentManager_->setCompartmentDefaultPosition(
			QStringLiteral("FleetDashboard"), QPointF(400, 40));
	}

	// --- Production Tracking (priority 61) ---
	productionManager_ = &ProductionManager::instance();
	barcodeScanner_ = new BarcodeScanner(this);

	productionCompartment_ = new ProductionCompartment(canvasContainer_);
	productionCompartment_->setProductionManager(productionManager_);
	productionCompartment_->setBarcodeScanner(barcodeScanner_);
	productionCompartment_->setVisible(false);

	if (compartmentManager_) {
		compartmentManager_->registerCompartment(
			QStringLiteral("Production"), productionCompartment_, 61);
		compartmentManager_->setCompartmentDefaultPosition(
			QStringLiteral("Production"), QPointF(400, 100));
	}

	// --- Fleet Job Router (priority 62) ---
	fleetJobRouter_ = new FleetJobRouter(this);
	fleetJobRouter_->setFleetManager(fleetManager_);

	fleetJobRouterCompartment_ = new FleetJobRouterCompartment(canvasContainer_);
	fleetJobRouterCompartment_->setRouter(fleetJobRouter_);
	fleetJobRouterCompartment_->setFleetManager(fleetManager_);
	fleetJobRouterCompartment_->setVisible(false);

	if (compartmentManager_) {
		compartmentManager_->registerCompartment(
			QStringLiteral("FleetJobRouter"), fleetJobRouterCompartment_, 62);
		compartmentManager_->setCompartmentDefaultPosition(
			QStringLiteral("FleetJobRouter"), QPointF(400, 160));
	}

	// --- Automation Pipeline (priority 63) ---
	automationPipeline_ = new AutomationPipeline(this);

	automationCompartment_ = new AutomationCompartment(canvasContainer_);
	automationCompartment_->setPipeline(automationPipeline_);
	automationCompartment_->setVisible(false);

	if (compartmentManager_) {
		compartmentManager_->registerCompartment(
			QStringLiteral("Automation"), automationCompartment_, 63);
		compartmentManager_->setCompartmentDefaultPosition(
			QStringLiteral("Automation"), QPointF(400, 220));
	}

	// --- Toggle actions for Panels menu ---
	toggleFleetDashboardAction_ = new QAction(QStringLiteral("Fleet Dashboard"), this);
	toggleFleetDashboardAction_->setCheckable(true);
	connect(toggleFleetDashboardAction_, &QAction::triggered, this, [this](bool checked) {
		if (fleetDashboardCompartment_) {
			fleetDashboardCompartment_->setVisible(checked);
			if (checked) fleetDashboardCompartment_->raise();
		}
	});

	toggleProductionAction_ = new QAction(QStringLiteral("Production Tracking"), this);
	toggleProductionAction_->setCheckable(true);
	connect(toggleProductionAction_, &QAction::triggered, this, [this](bool checked) {
		if (productionCompartment_) {
			productionCompartment_->setVisible(checked);
			if (checked) productionCompartment_->raise();
		}
	});

	toggleFleetJobRouterAction_ = new QAction(QStringLiteral("Fleet Job Router"), this);
	toggleFleetJobRouterAction_->setCheckable(true);
	connect(toggleFleetJobRouterAction_, &QAction::triggered, this, [this](bool checked) {
		if (fleetJobRouterCompartment_) {
			fleetJobRouterCompartment_->setVisible(checked);
			if (checked) fleetJobRouterCompartment_->raise();
		}
	});

	toggleAutomationAction_ = new QAction(QStringLiteral("Automation Pipeline"), this);
	toggleAutomationAction_->setCheckable(true);
	connect(toggleAutomationAction_, &QAction::triggered, this, [this](bool checked) {
		if (automationCompartment_) {
			automationCompartment_->setVisible(checked);
			if (checked) automationCompartment_->raise();
		}
	});
}

void MainWindow::createCncCompartments() {
	using namespace laserapp;

	// --- Probe Compartment (priority 64) ---
	probeCompartment_ = new ProbeCompartment(canvasContainer_);
	if (auto *ctrl = getActiveController())
		probeCompartment_->setController(ctrl);
	probeCompartment_->setVisible(false);

	if (compartmentManager_) {
		compartmentManager_->registerCompartment(
			QStringLiteral("Probe"), probeCompartment_, 64);
		compartmentManager_->setCompartmentDefaultPosition(
			QStringLiteral("Probe"), QPointF(400, 280));
	}

	connect(probeCompartment_, &ProbeCompartment::sendGcodeRequested,
		this, [this](const QStringList &lines) {
			const QString gcode = lines.join(QStringLiteral("\n"));
			enqueueGrblGcodeJob(QStringLiteral("Probe Cycle"), gcode, true);
		});

	toggleProbeAction_ = new QAction(QStringLiteral("Probing"), this);
	toggleProbeAction_->setCheckable(true);
	connect(toggleProbeAction_, &QAction::triggered, this, [this](bool checked) {
		if (probeCompartment_) {
			probeCompartment_->setVisible(checked);
			if (checked) probeCompartment_->raise();
		}
	});

	// --- Tool Library Compartment (priority 65) ---
	toolLibraryCompartment_ = new ToolLibraryCompartment(canvasContainer_);
	toolLibraryCompartment_->setVisible(false);

	if (compartmentManager_) {
		compartmentManager_->registerCompartment(
			QStringLiteral("ToolLibrary"), toolLibraryCompartment_, 65);
		compartmentManager_->setCompartmentDefaultPosition(
			QStringLiteral("ToolLibrary"), QPointF(400, 340));
	}

	connect(toolLibraryCompartment_, &ToolLibraryCompartment::toolSelected,
		this, [this](int toolNumber) {
			// Send tool change command to active controller
			if (auto *ctrl = getActiveController())
				ctrl->sendCommand(QStringLiteral("T%1 M6").arg(toolNumber));
		});

	toggleToolLibraryAction_ = new QAction(QStringLiteral("Tool Library"), this);
	toggleToolLibraryAction_->setCheckable(true);
	connect(toggleToolLibraryAction_, &QAction::triggered, this, [this](bool checked) {
		if (toolLibraryCompartment_) {
			toolLibraryCompartment_->setVisible(checked);
			if (checked) {
				toolLibraryCompartment_->refreshToolTable();
				toolLibraryCompartment_->raise();
			}
		}
	});

	// --- Work Offset Compartment (priority 66) ---
	workOffsetCompartment_ = new WorkOffsetCompartment(canvasContainer_);
	if (auto *ctrl = getActiveController())
		workOffsetCompartment_->setController(ctrl);
	workOffsetCompartment_->setVisible(false);

	if (compartmentManager_) {
		compartmentManager_->registerCompartment(
			QStringLiteral("WorkOffsets"), workOffsetCompartment_, 66);
		compartmentManager_->setCompartmentDefaultPosition(
			QStringLiteral("WorkOffsets"), QPointF(400, 400));
	}

	connect(workOffsetCompartment_, &WorkOffsetCompartment::sendGcodeRequested,
		this, [this](const QString &gcode) {
			enqueueGrblGcodeJob(QStringLiteral("Work Offset"), gcode, true);
		});

	connect(workOffsetCompartment_, &WorkOffsetCompartment::workOffsetSelected,
		this, [this](int index) {
			// Activate the selected work coordinate system (G54=0, G55=1, etc.)
			const QString cmd = QStringLiteral("G%1").arg(54 + index);
			if (auto *ctrl = getActiveController())
				ctrl->sendCommand(cmd);
		});

	toggleWorkOffsetsAction_ = new QAction(QStringLiteral("Work Offsets"), this);
	toggleWorkOffsetsAction_->setCheckable(true);
	connect(toggleWorkOffsetsAction_, &QAction::triggered, this, [this](bool checked) {
		if (workOffsetCompartment_) {
			workOffsetCompartment_->setVisible(checked);
			if (checked) {
				workOffsetCompartment_->refreshTable();
				workOffsetCompartment_->raise();
			}
		}
	});
}

void MainWindow::createMenuCompartment() {
	menuCompartment_ = new MenuCompartment(canvasContainer_);
	menuCompartment_->setProperty("compartmentIgnoreDismiss", true);
	menuCompartment_->move(60, 10);

	// Populate FILE section
	menuCompartment_->populateFileSection(
		newAction_, openAction_, openGcodeProcessAction_,
		recentFilesMenu_,
		saveAction_, saveAsAction_,
		{importIntoLayerAction_, importImageIntoLayerAction_},
		{exportGcodeAction_, exportBatchGcodeCsvAction_,
		 exportSvgTextOutlinedAction_, exportDspInterchangeAction_, uploadDspAction_},
		printDesignAction_, printPreviewDesignAction_,
		exitAction_);

	// Populate EDIT section
	menuCompartment_->populateEditSection(
		undoAction_, redoAction_, undoHistoryAction_,
		copyAction_, pasteAction_, deleteSelectionAction_,
		groupAction_, ungroupAction_,
		preferencesAction_);

	// Populate DESIGN section
	menuCompartment_->populateDesignSection(
		/* shapes */ {toolRectAction_, toolCircleAction_, toolLineAction_,
					  addPolygonAction_, toolTextAction_, toolPencilAction_},
		/* generators (categorized) */ {
			{QStringLiteral("Boxes & Enclosures"), {
				generateBoxAction_, generateCardboardBoxAction_,
				generateHingedLidBoxAction_, generateSlidingLidBoxAction_,
				generateElectronicsEnclosureAction_, generateLampBoxAction_,
				generateStorageBinAction_, generateDividerTrayAction_,
				generateGridfinityAction_}},
			{QStringLiteral("Gears & Mechanical"), {
				showGearAnimatorAction_, generatePlanetaryGearAction_,
				generateGearTrainSolverAction_,
				generateBearingAction_, generateShaftAction_,
				generateCamProfileAction_, generatePulleyAction_,
				generateSpoolAction_, generateFlexureSpringAction_}},
			{QStringLiteral("Joinery"), {
				generateDovetailJointAction_, generateSlotTabJointAction_,
				generateCrossLapJointAction_,
				generateLivingHingeAction_, generateMountingPlateAction_}},
			{QStringLiteral("Furniture & Fixtures"), {
				generateShelfAction_, generatePictureFrameAction_,
				generateEaselAction_, generateLaptopStandAction_,
				generatePhoneStandAction_, generateWallHookAction_,
				generatePegboardAction_, generateConsolePanelAction_,
				generateNameplateAction_, generateClockFaceAction_}},
			{QStringLiteral("Patterns & Decorative"), {
				generateSpirographAction_, generateHoneycombAction_,
				generateWaveLatticeAction_, generateVoronoiAction_,
				generateCelticKnotAction_, generateMandalaAction_,
				generateFractalAction_, generateMazeAction_,
				generateCoasterAction_, generateRulerScaleAction_}},
			{QStringLiteral("Christmas Ornaments"), {
				generateOrnamentAction_, generateSnowflakeAction_,
				generateInterlockingBaubleAction_, generateShadowBoxOrnamentAction_,
				generateNameOrnamentAction_, generateGeometricStarAction_,
				generateChristmasTree3dAction_, generateArticulatedFigureAction_,
				generateWreathAction_, generateNestingOrnamentAction_,
				generateGeodesicOrnamentAction_}},
			{QStringLiteral("Codes & Labels"), {
				generateQrCodeAction_, generateBarcodeAction_,
				generateDataMatrixAction_, generateAztecAction_,
				generateMicroQrAction_,
				generateMapSignAction_, generateStencilTextAction_}},
			{QStringLiteral("Image to Vector"), {
				generateSquiggleCamAction_}},
			{QStringLiteral("Fun & Games"), {
				generatePuzzleAction_, generateDiceTowerAction_}},
			{QStringLiteral("Testing & Calibration"), {
				generateKerfTestAction_, generateMaterialTestAction_,
				generate3dSlicesAction_}},
		},
		/* transform */ {resizeSelectionAction_, rotateSelectionAction_,
						 rotate90CwAction_, rotate90CcwAction_,
						 flipHorizontalAction_, flipVerticalAction_,
						 arrayCopyAction_, autoArrangeAction_},
		/* align */ {alignLeftAction_, alignHCenterAction_, alignRightAction_,
					 alignTopAction_, alignVCenterAction_, alignBottomAction_,
					 distributeHCentersAction_, distributeVCentersAction_},
		/* arrange */ {bringForwardAction_, sendBackwardAction_,
					   bringToFrontAction_, sendToBackAction_},
		/* path */ {offsetSelectionAction_, addTabsAction_,
					boolUnionAction_, boolSubtractAction_, boolIntersectAction_,
					cropToShapeAction_, releasePathAction_, breakApartPathAction_,
					reversePathAction_, weldJoinAction_, joinPathsAction_,
					weldCloseOpenPathsAction_},
		/* image */ {traceImageAction_, alphaOutlineAction_,
					 aiRemoveBackgroundAction_, aiUpscaleImage2xAction_,
					 maskImageWithSelectionAction_, clearImageMaskAction_},
		/* text */ {textOnPathAction_, variableTextAction_, textToOutlineAction_},
		resizeDocumentAction_);

	// Populate VIEW section
	menuCompartment_->populateViewSection(
		zoomInAction_, zoomOutAction_, zoomResetAction_, zoomFitAction_,
		toggle3dViewAction_,
		/* grid & snap */ {showGridAction_, gridSettingsAction_, snapAction_, snapToObjectsAction_},
		/* rulers & guides */ {showRulersAction_, showGuidesAction_, clearGuidesAction_},
		showKerfPreviewAction_, showPathOrderAction_, lighterCanvasAction_,
		/* units */ {unitsMmAction_, unitsInAction_},
		/* panels */ {toggleToolsBarAction_, toggleOperationsDockAction_,
					  toggleMaterialsDockAction_, togglePropertiesDockAction_,
					  toggleRunJobDockAction_, toggleCameraDockAction_,
					  toggleGrblConnectionDockAction_, toggleGrblMovementDockAction_,
					  toggleGrblQueueDockAction_, toggleGrblConsoleDockAction_,
					  toggleAiToolsDockAction_, toggle3dControlsDockAction_,
					  toggleShapeLibraryDockAction_, toggleAuxiliaryDockAction_,
					  toggleMachineControlPanelAction_, toggleCamOperationsAction_,
					  toggleMonitoringDashboardAction_, toggleRemoteMonitorAction_,
					  toggleFleetDashboardAction_, toggleProductionAction_,
					  toggleFleetJobRouterAction_, toggleAutomationAction_,
				  toggleProbeAction_, toggleToolLibraryAction_,
				  toggleWorkOffsetsAction_},
		toggleHeightMapAction_,
		resetCanvasCompartmentsAction_);

	// Populate LASER section
	menuCompartment_->populateLaserSection(
		selectMachineAction_, manageMachinesAction_,
		rotarySetupWizardAction_, firmwareUpdateAction_,
		processJobAction_, exportGcodeAction_,
		{frameXtoolWifiAction_, frameSelectionAction_, frameAllAction_, frameOutlineAction_},
		grblSettingsViewerAction_, toggleRuidaEmulatorAction_);

	// Populate HELP section
	menuCompartment_->populateHelpSection(keyboardShortcutsAction_);

	// Register with compartment manager
	if (compartmentManager_) {
		compartmentManager_->registerCompartment(QStringLiteral("MenuCompartment"), menuCompartment_, 70);
		compartmentManager_->setCompartmentDefaultPosition(QStringLiteral("MenuCompartment"), QPointF(60, 10));
	}

	menuCompartment_->setVisible(false);

	// Connect hamburger button to toggle menu compartment
	if (menuHamburgerBtn_) {
		connect(menuHamburgerBtn_, &QToolButton::toggled, this, [this](bool checked) {
			if (compartmentManager_) {
				compartmentManager_->setCompartmentVisible(QStringLiteral("MenuCompartment"), checked);
			}
			if (menuCompartment_) {
				menuCompartment_->setVisible(checked);
			}
		});
	}

	// Sync hamburger button state when compartment is dismissed externally
	if (compartmentManager_ && menuHamburgerBtn_) {
		connect(compartmentManager_, &CanvasCompartmentManager::compartmentDismissed,
				this, [this](const QString &id) {
			if (id == QStringLiteral("MenuCompartment")) {
				QSignalBlocker blocker(menuHamburgerBtn_);
				menuHamburgerBtn_->setChecked(false);
			}
		});
	}
}

void MainWindow::createDefaultCompartment() {
		defaultCompartment_ = new QWidget();
		defaultCompartment_->setAttribute(Qt::WA_StyledBackground, true);
		defaultCompartment_->setStyleSheet(
			"QWidget { background: transparent; border: none; }");
		
		auto *layout = new QVBoxLayout(defaultCompartment_);
		layout->setContentsMargins(4, 4, 4, 4);
		layout->setSpacing(2);

		// Hamburger menu button - toggles the main menu compartment
		menuHamburgerBtn_ = new QToolButton(defaultCompartment_);
		menuHamburgerBtn_->setToolTip(QStringLiteral("Menu"));
		menuHamburgerBtn_->setIcon(makeHamburgerIcon(QColor(64, 180, 255), QColor(245, 245, 255)));
		menuHamburgerBtn_->setIconSize(QSize(18, 18));
		menuHamburgerBtn_->setFixedSize(40, 40);
		menuHamburgerBtn_->setCheckable(true);
		menuHamburgerBtn_->setCursor(Qt::PointingHandCursor);
		menuHamburgerBtn_->setStyleSheet(
			"QToolButton {"
			"  background: rgba(64, 180, 255, 0.05);"
			"  border: 1px solid rgba(64, 180, 255, 0.15);"
			"  border-radius: 6px;"
			"  padding: 2px;"
			"}"
			"QToolButton:hover {"
			"  background: rgba(64, 180, 255, 0.12);"
			"  border: 1px solid rgba(64, 180, 255, 0.35);"
			"}"
			"QToolButton:checked {"
			"  background: rgba(64, 180, 255, 0.22);"
			"  border: 1px solid rgba(64, 180, 255, 0.60);"
			"}"
			"QToolButton:pressed {"
			"  background: rgba(64, 180, 255, 0.30);"
			"}");
		layout->addWidget(menuHamburgerBtn_, 0, Qt::AlignHCenter);

		auto *menuDivider = new QFrame(defaultCompartment_);
		menuDivider->setFixedHeight(1);
		menuDivider->setStyleSheet(
			"background: rgba(64, 180, 255, 0.18);"
			"border: none; margin: 3px 6px;");
		layout->addWidget(menuDivider);
		layout->addSpacing(2);

		// Global lock aspect ratio toggle - always visible at top
		lockAspectRatioBtn_ = new QToolButton(defaultCompartment_);
		lockAspectRatioBtn_->setText(QString::fromUtf8("\xf0\x9f\x94\x97")); // 🔗
		lockAspectRatioBtn_->setToolTip("Lock aspect ratio (draw + resize)\nShift: temporary constraint");
		lockAspectRatioBtn_->setCheckable(true);
		lockAspectRatioBtn_->setChecked(initialLockAspectEnabled_);
		lockAspectRatioBtn_->setIconSize(QSize(16, 16));
		lockAspectRatioBtn_->setFixedSize(40, 40);
		lockAspectRatioBtn_->setCursor(Qt::PointingHandCursor);
		lockAspectRatioBtn_->setStyleSheet(
			"QToolButton {"
			"  background: rgba(64, 180, 255, 0.05);"
			"  border: 1px solid rgba(64, 180, 255, 0.15);"
			"  border-radius: 6px;"
			"  padding: 2px;"
			"  color: rgba(140, 190, 240, 0.6);"
			"  font-size: 14px;"
			"  font-weight: bold;"
			"}"
			"QToolButton:hover {"
			"  background: rgba(64, 180, 255, 0.12);"
			"  border: 1px solid rgba(64, 180, 255, 0.35);"
			"  color: rgba(140, 190, 240, 0.8);"
			"}"
			"QToolButton:checked {"
			"  background: rgba(64, 180, 255, 0.22);"
			"  border: 1px solid rgba(64, 180, 255, 0.60);"
			"  color: rgba(64, 180, 255, 1.0);"
			"}"
			"QToolButton:pressed {"
			"  background: rgba(64, 180, 255, 0.30);"
			"}");
		layout->addWidget(lockAspectRatioBtn_, 0, Qt::AlignHCenter);

		auto *lockDivider = new QFrame(defaultCompartment_);
		lockDivider->setFixedHeight(1);
		lockDivider->setStyleSheet(
			"background: rgba(64, 180, 255, 0.18);"
			"border: none;"
			"margin: 3px 6px;"
		);
		layout->addWidget(lockDivider);
		layout->addSpacing(2);

		auto *groupContainer = new QWidget(defaultCompartment_);
		toolGroupStack_ = new QStackedLayout(groupContainer);
		toolGroupStack_->setContentsMargins(0, 0, 0, 0);
		toolGroupStack_->setSpacing(0);
		layout->addWidget(groupContainer);

		mainToolsGroup_ = new QWidget(groupContainer);
		auto *mainLayout = new QVBoxLayout(mainToolsGroup_);
		mainLayout->setContentsMargins(0, 0, 0, 0);
		mainLayout->setSpacing(2);
		toolGroupStack_->addWidget(mainToolsGroup_);

		shapeToolsGroup_ = new QWidget(groupContainer);
		auto *shapeLayout = new QVBoxLayout(shapeToolsGroup_);
		shapeLayout->setContentsMargins(0, 0, 0, 0);
		shapeLayout->setSpacing(2);
		toolGroupStack_->addWidget(shapeToolsGroup_);
		
		// Helper to add a tool-switching button that directly calls setTool
		auto addToolBtn = [&](QVBoxLayout *targetLayout, const QString &iconName, const QString &tooltip, QAction *action) {
			auto *btn = new QToolButton(defaultCompartment_);
			btn->setIcon(toolIconFor(iconName, palette()));
			btn->setToolTip(tooltip);
			btn->setIconSize(QSize(20, 20));
			btn->setFixedSize(40, 40);
			btn->setCheckable(false);
			btn->setCursor(Qt::PointingHandCursor);
			btn->setStyleSheet(
				"QToolButton {"
				"  background: transparent;"
				"  border: none;"
				"  border-left: 2px solid transparent;"
				"  border-radius: 6px;"
				"  padding: 2px;"
				"}"
				"QToolButton:hover {"
				"  background: rgba(64, 180, 255, 0.08);"
				"  border-left: 2px solid rgba(64, 180, 255, 0.4);"
				"}"
				"QToolButton[active=\"true\"] {"
				"  background: rgba(64, 180, 255, 0.15);"
				"  border-left: 2px solid rgba(64, 180, 255, 0.9);"
				"}"
				"QToolButton:pressed {"
				"  background: rgba(64, 180, 255, 0.22);"
				"}");
			targetLayout->addWidget(btn, 0, Qt::AlignHCenter);
			return btn;
		};
		auto addIconBtn = [&](QVBoxLayout *targetLayout, const QIcon &icon, const QString &tooltip, QAction *action) {
			auto *btn = new QToolButton(defaultCompartment_);
			btn->setIcon(icon);
			btn->setToolTip(tooltip);
			btn->setIconSize(QSize(18, 18));
			btn->setFixedSize(40, 40);
			btn->setCheckable(false);
			btn->setCursor(Qt::PointingHandCursor);
			btn->setStyleSheet(
				"QToolButton {"
				"  background: transparent;"
				"  border: none;"
				"  border-left: 2px solid transparent;"
				"  border-radius: 6px;"
				"  padding: 2px;"
				"}"
				"QToolButton:hover {"
				"  background: rgba(64, 180, 255, 0.08);"
				"  border-left: 2px solid rgba(64, 180, 255, 0.4);"
				"}"
				"QToolButton:pressed {"
				"  background: rgba(64, 180, 255, 0.22);"
				"}");
			if (action) {
				btn->setEnabled(action->isEnabled());
				connect(action, &QAction::changed, btn, [btn, action]() {
					btn->setEnabled(action->isEnabled());
				});
				connect(btn, &QToolButton::clicked, action, &QAction::trigger);
			}
			targetLayout->addWidget(btn, 0, Qt::AlignHCenter);
			return btn;
		};
		
		// Map of compartment buttons for visual sync
		auto &toolBtns = compartmentToolButtons_;
		toolBtns.clear();
		toolBtns.clear();
		
		auto wireToolBtn = [&](QToolButton *btn, QAction *act, auto toolEnum) {
			connect(btn, &QToolButton::clicked, this, [this, act, toolEnum]() {
				if (!preview_) return;
				preview_->setTool(toolEnum);
				if (act) act->setChecked(true);
				if (measureStatusLabel_) measureStatusLabel_->setVisible(false);
				if (editNodesStatusLabel_) editNodesStatusLabel_->setVisible(false);
				if (filletRadiusLabel_) filletRadiusLabel_->setVisible(false);
				if (filletRadiusSpin_) filletRadiusSpin_->setVisible(false);
			});
			toolBtns.push_back({btn, act});
		};
		
		// Selection & editing
		auto *selBtn = addToolBtn(mainLayout, "select", "Select (V)", toolSelectAction_);
		wireToolBtn(selBtn, toolSelectAction_, SvgView::Tool::Select);
		
		mainLayout->addSpacing(2);
		
		// Shapes
		auto *rectBtn = addToolBtn(mainLayout, "rect", "Rectangle (R)", toolRectAction_);
		wireToolBtn(rectBtn, toolRectAction_, SvgView::Tool::Rect);
		
		auto *circBtn = addToolBtn(mainLayout, "circle", "Ellipse (E)", toolCircleAction_);
		wireToolBtn(circBtn, toolCircleAction_, SvgView::Tool::Circle);
		
		if (addPolygonAction_) {
			auto *polyBtn = addToolBtn(mainLayout, "hex", "Polygon (G)", addPolygonAction_);
			connect(polyBtn, &QToolButton::clicked, addPolygonAction_, &QAction::trigger);
		}
		
		auto *lineBtn = addToolBtn(mainLayout, "line", "Line (L)", toolLineAction_);
		wireToolBtn(lineBtn, toolLineAction_, SvgView::Tool::Line);
		
		mainLayout->addSpacing(2);
		
		// Drawing
		auto *pencilBtn = addToolBtn(mainLayout, "pencil", "Pencil (P)", toolPencilAction_);
		wireToolBtn(pencilBtn, toolPencilAction_, SvgView::Tool::Pencil);
		
		auto *penBtn = addToolBtn(mainLayout, "pen", "Pen (B)", toolBezierPenAction_);
		connect(penBtn, &QToolButton::clicked, this, [this]() {
			if (!preview_) return;
			preview_->setTool(SvgView::Tool::BezierPen);
			if (toolBezierPenAction_) toolBezierPenAction_->setChecked(true);
			if (measureStatusLabel_) measureStatusLabel_->setVisible(false);
			if (editNodesStatusLabel_) editNodesStatusLabel_->setVisible(false);
			if (filletRadiusLabel_) filletRadiusLabel_->setVisible(false);
			if (filletRadiusSpin_) filletRadiusSpin_->setVisible(false);
			statusBar()->showMessage("Pen: Click to add points, drag for curves, Enter to finish, Esc to cancel", 5000);
		});
		toolBtns.push_back({penBtn, toolBezierPenAction_});
		
		auto *textBtn = addToolBtn(mainLayout, "text", "Text (T)", toolTextAction_);
		wireToolBtn(textBtn, toolTextAction_, SvgView::Tool::Text);
		
		mainLayout->addSpacing(2);
		
		// Measure
		auto *measBtn = addToolBtn(mainLayout, "measure", "Measure (M)", toolMeasureAction_);
		connect(measBtn, &QToolButton::clicked, this, [this]() {
			if (!preview_) return;
			preview_->setTool(SvgView::Tool::Measure);
			if (toolMeasureAction_) toolMeasureAction_->setChecked(true);
			if (measureStatusLabel_) {
				measureStatusLabel_->setVisible(true);
				measureStatusLabel_->setText("Measure: 0.000 mm");
			}
			if (editNodesStatusLabel_) editNodesStatusLabel_->setVisible(false);
			if (filletRadiusLabel_) filletRadiusLabel_->setVisible(false);
			if (filletRadiusSpin_) filletRadiusSpin_->setVisible(false);
		});
		toolBtns.push_back({measBtn, toolMeasureAction_});
		
		// Import (non-tool, just triggers action)
		auto *importBtn = addToolBtn(mainLayout, "import", "Import Image", importImageIntoLayerAction_);
		if (importImageIntoLayerAction_) {
			connect(importBtn, &QToolButton::clicked, importImageIntoLayerAction_, &QAction::trigger);
		}
		
		// Sync visual active state: when any tool action changes, update all buttons
		for (auto &entry : toolBtns) {
			if (entry.action && entry.action->isCheckable()) {
				connect(entry.action, &QAction::toggled, entry.btn, [entry](bool checked) {
					entry.btn->setProperty("active", checked);
					entry.btn->style()->unpolish(entry.btn);
					entry.btn->style()->polish(entry.btn);
					entry.btn->update();
				});
				// Set initial state
				entry.btn->setProperty("active", entry.action->isChecked());
			}
		}
		
		mainLayout->addStretch();

#ifdef Q_OS_ANDROID
		// Android: canvas control icons at bottom of tool compartment
		// These replace the status bar pills that don't fit on mobile
		auto *canvasDivider = new QFrame(defaultCompartment_);
		canvasDivider->setFixedHeight(1);
		canvasDivider->setStyleSheet(
			"background: rgba(64, 180, 255, 0.18);"
			"border: none;"
			"margin: 3px 6px;"
		);
		mainLayout->addWidget(canvasDivider);
		mainLayout->addSpacing(2);

		auto makeToggleIcon = [&](const QString &emoji, const QString &tooltip) {
			auto *btn = new QToolButton(defaultCompartment_);
			btn->setText(emoji);
			btn->setToolTip(tooltip);
			btn->setFixedSize(40, 40);
			btn->setCheckable(true);
			btn->setCursor(Qt::PointingHandCursor);
			btn->setStyleSheet(
				"QToolButton {"
				"  background: rgba(64, 180, 255, 0.05);"
				"  border: 1px solid rgba(64, 180, 255, 0.15);"
				"  border-radius: 6px;"
				"  padding: 2px;"
				"  color: rgba(140, 190, 240, 0.5);"
				"  font-size: 16px;"
				"}"
				"QToolButton:hover {"
				"  background: rgba(64, 180, 255, 0.12);"
				"  border: 1px solid rgba(64, 180, 255, 0.35);"
				"  color: rgba(140, 190, 240, 0.8);"
				"}"
				"QToolButton:checked {"
				"  background: rgba(64, 180, 255, 0.22);"
				"  border: 1px solid rgba(64, 180, 255, 0.60);"
				"  color: rgba(64, 180, 255, 1.0);"
				"}"
				"QToolButton:pressed {"
				"  background: rgba(64, 180, 255, 0.30);"
				"}");
			mainLayout->addWidget(btn, 0, Qt::AlignHCenter);
			return btn;
		};

		// Snap toggle
		snapToggleBtn_ = makeToggleIcon(QString::fromUtf8("\u2b8c"), "Snap to grid");
		snapToggleBtn_->setText(QString::fromUtf8("\xf0\x9f\xa7\xb2")); // 🧲 magnet
		snapToggleBtn_->setChecked(snapEnabled_);
		connect(snapToggleBtn_, &QToolButton::toggled, this, [this](bool on) {
			snapEnabled_ = on;
			if (preview_) preview_->setSnapEnabled(on);
			updateSnapGridStatus();
		});

		// Grid toggle
		gridToggleBtn_ = makeToggleIcon(QString::fromUtf8("#"), "Show grid");
		gridToggleBtn_->setText(QString::fromUtf8("\xf0\x9f\x94\xb2")); // 🔲 grid-ish
		gridToggleBtn_->setChecked(preview_ && preview_->isGridEnabled());
		connect(gridToggleBtn_, &QToolButton::toggled, this, [this](bool on) {
			if (preview_) preview_->setGridEnabled(on);
			updateSnapGridStatus();
		});

		// Canvas background toggle (light/dark)
		bgToggleBtn_ = makeToggleIcon(QString::fromUtf8("\u2600"), "Light/dark canvas");
		bgToggleBtn_->setText(QString::fromUtf8("\xf0\x9f\x8c\x93")); // 🌓 half moon
		bgToggleBtn_->setChecked(preview_ && preview_->isCanvasBackgroundLight());
		connect(bgToggleBtn_, &QToolButton::toggled, this, [this](bool on) {
			if (preview_) preview_->setCanvasBackgroundLight(on);
			updateSnapGridStatus();
		});

		// Machine (opens machine manager compartment)
		machineToggleBtn_ = makeToggleIcon(QString::fromUtf8("\u2699"), "Machine");
		machineToggleBtn_->setText(QString::fromUtf8("\xe2\x9a\x99\xef\xb8\x8f")); // ⚙️
		machineToggleBtn_->setCheckable(false);
		connect(machineToggleBtn_, &QToolButton::clicked, this, [this]() {
			if (compartmentManager_) {
				bool vis = compartmentManager_->isCompartmentVisible("MachineManager");
				compartmentManager_->setCompartmentVisible("MachineManager", !vis);
			}
		});

		// Material library (opens material compartment)
		materialToggleBtn_ = makeToggleIcon(QString::fromUtf8("\U0001F4E6"), "Materials");
		materialToggleBtn_->setText(QString::fromUtf8("\xf0\x9f\x93\x8b")); // 📋 clipboard
		materialToggleBtn_->setCheckable(false);
		connect(materialToggleBtn_, &QToolButton::clicked, this, [this]() {
			if (compartmentManager_) {
				bool vis = compartmentManager_->isCompartmentVisible("MaterialsLibrary");
				compartmentManager_->setCompartmentVisible("MaterialsLibrary", !vis);
			}
		});

		mainLayout->addSpacing(2);
#endif
		
		// Shape tools group (shown on vector selection)
		const QColor boolAccent(255, 140, 50);
		const QColor boolStroke(220, 190, 160);
		
		auto *shapeSelBtn = addToolBtn(shapeLayout, "select", "Select (V)", toolSelectAction_);
		wireToolBtn(shapeSelBtn, toolSelectAction_, SvgView::Tool::Select);
		shapeLayout->addSpacing(2);

		auto *nodesBtn = addToolBtn(shapeLayout, "nodes", "Edit Nodes (A)", toolEditNodesAction_);
		connect(nodesBtn, &QToolButton::clicked, this, [this]() {
			if (!preview_) return;
			preview_->setTool(SvgView::Tool::EditNodes);
			if (toolEditNodesAction_) toolEditNodesAction_->setChecked(true);
			if (measureStatusLabel_) measureStatusLabel_->setVisible(false);
			if (editNodesStatusLabel_) editNodesStatusLabel_->setVisible(true);
			if (filletRadiusLabel_) filletRadiusLabel_->setVisible(true);
			if (filletRadiusSpin_) filletRadiusSpin_->setVisible(true);
		});
		toolBtns.push_back({nodesBtn, toolEditNodesAction_});
		shapeLayout->addSpacing(4);
		
		boolUnionBtn_ = addIconBtn(shapeLayout, makeBooleanIcon(BooleanOp::Union, boolAccent, boolStroke), "Union", boolUnionAction_);
		boolSubtractBtn_ = addIconBtn(shapeLayout, makeBooleanIcon(BooleanOp::Subtract, boolAccent, boolStroke), "Subtract", boolSubtractAction_);
		boolIntersectBtn_ = addIconBtn(shapeLayout, makeBooleanIcon(BooleanOp::Intersect, boolAccent, boolStroke), "Intersect", boolIntersectAction_);
		// Install event filters for live preview on hover
		if (boolUnionBtn_) boolUnionBtn_->installEventFilter(this);
		if (boolSubtractBtn_) boolSubtractBtn_->installEventFilter(this);
		if (boolIntersectBtn_) boolIntersectBtn_->installEventFilter(this);
		if (cropToShapeAction_) addIconBtn(shapeLayout, cropToShapeAction_->icon(), "Crop to Shape", cropToShapeAction_);
		reversePathBtn_ = addIconBtn(shapeLayout, makeArrowDownIcon(boolAccent, boolStroke), "Reverse Path", reversePathAction_);
		releasePathBtn_ = addIconBtn(shapeLayout, makeArrowUpIcon(boolAccent, boolStroke), "Release Path", releasePathAction_);
		
		shapeLayout->addStretch();
		
		// Image tools group (shown on raster image selection)
		imageToolsGroup_ = new QWidget(groupContainer);
		auto *imageLayout = new QVBoxLayout(imageToolsGroup_);
		imageLayout->setContentsMargins(0, 0, 0, 0);
		imageLayout->setSpacing(2);
		toolGroupStack_->addWidget(imageToolsGroup_);
		
		const QColor imageAccent(100, 200, 255);
		const QColor imageStroke(180, 220, 255);
		
		auto *imageSelBtn = addToolBtn(imageLayout, "select", "Select (V)", toolSelectAction_);
		wireToolBtn(imageSelBtn, toolSelectAction_, SvgView::Tool::Select);
		imageLayout->addSpacing(2);

		rasterSettingsBtn_ = addIconBtn(imageLayout, makeRasterSettingsIcon(imageAccent, imageStroke), "Raster Settings", nullptr);
		rasterSettingsBtn_->setCheckable(true);
		connect(rasterSettingsBtn_, &QToolButton::toggled, this, [this](bool checked) {
			if (!rasterSettingsDock_) return;
			rasterSettingsDock_->setVisible(checked);
			if (checked) rasterSettingsDock_->raise();
		});
		if (rasterSettingsDock_) {
			QSignalBlocker b(rasterSettingsBtn_);
			rasterSettingsBtn_->setChecked(rasterSettingsDock_->isVisible());
		}
		
		imageLayout->addSpacing(4);

		cropBtn_ = addToolBtn(imageLayout, "crop", "Crop Image", toolCropAction_);
		wireToolBtn(cropBtn_, toolCropAction_, SvgView::Tool::Crop);

		imageLayout->addSpacing(4);
		
		traceBtn_ = addToolBtn(imageLayout, "trace", "Trace Image (vectorize)", traceImageAction_);
		if (traceImageAction_) {
			connect(traceBtn_, &QToolButton::clicked, traceImageAction_, &QAction::trigger);
		}
		
		imageLayout->addSpacing(4);
		
		maskBtn_ = addIconBtn(imageLayout, makeMaskIcon(imageAccent, imageStroke), "Mask", layerMaskAction_);
		
		imageLayout->addSpacing(4);
		
		aiToolsBtn_ = addIconBtn(imageLayout, makeAiToolsIcon(imageAccent, imageStroke), "AI Tools", nullptr);
		connect(aiToolsBtn_, &QToolButton::clicked, this, [this] {
			if (!aiToolsCompartment_) return;
			const bool isVisible = aiToolsCompartment_->isVisible();
			aiToolsCompartment_->setVisible(!isVisible);
			if (!isVisible) aiToolsCompartment_->raise();
		});
		
		imageLayout->addStretch();
		
		toolGroupStack_->setCurrentIndex(0);
		
		leftToolCompartmentStack_->addWidget(defaultCompartment_);
	}

void MainWindow::createRasterCompartment() {
		// Raster overlay - floats at bottom of canvas (like selection/camera overlays)
		rasterCompartment_ = new QWidget(canvasContainer_);
		rasterCompartment_->setObjectName(QStringLiteral("RasterCompartmentOverlay"));
		rasterCompartment_->setAttribute(Qt::WA_StyledBackground, true);
		rasterCompartment_->setStyleSheet(
			"QWidget#RasterCompartmentOverlay {"
			" background: qlineargradient(x1:0, y1:0, x2:1, y2:0,"
			"   stop:0 rgba(18, 22, 32, 0.95), stop:0.5 rgba(14, 18, 28, 0.93),"
			"   stop:1 rgba(10, 14, 22, 0.90));"
			" border: 1px solid rgba(64, 180, 255, 0.20);"
			" border-top: 1px solid rgba(100, 200, 255, 0.28);"
			" border-radius: 12px;"
			"}"
			"QLabel { color: rgba(160, 200, 245, 0.85); font-size: 9px; font-weight: 600;"
			"  background: transparent; border: none; }"
			"QComboBox, QSpinBox { background: rgba(22, 28, 38, 0.9); color: #d8e4f0;"
			"  border: 1px solid rgba(64, 180, 255, 0.22); border-radius: 6px;"
			"  padding: 3px 6px; font-size: 10px; }"
			"QComboBox:hover, QSpinBox:hover { border: 1px solid rgba(64, 180, 255, 0.45); }"
			"QComboBox::drop-down { border: none; padding-right: 4px; }"
			"QPushButton {"
			"  background: rgba(64, 180, 255, 0.12);"
			"  color: rgba(180, 220, 255, 0.95); border: 1px solid rgba(64, 180, 255, 0.35);"
			"  border-radius: 6px; padding: 5px 12px; font-weight: 600; font-size: 10px; }"
			"QPushButton:hover {"
			"  background: rgba(64, 180, 255, 0.22);"
			"  border: 1px solid rgba(64, 180, 255, 0.55); color: #fff; }"
			"QPushButton:pressed { background: rgba(64, 180, 255, 0.30); }");
		
		// Horizontal layout for bottom bar
		auto *layout = new QHBoxLayout(rasterCompartment_);
		layout->setContentsMargins(10, 6, 10, 6);
		layout->setSpacing(10);
		
		// Title pill
		auto *titleLabel = new QLabel("RASTER", rasterCompartment_);
		titleLabel->setStyleSheet(
			"font-size: 9px; font-weight: 700; color: rgba(64, 180, 255, 0.95);"
			"letter-spacing: 1.5px; background: rgba(64, 180, 255, 0.08);"
			"border: 1px solid rgba(64, 180, 255, 0.2); border-radius: 8px;"
			"padding: 2px 8px;");
		layout->addWidget(titleLabel);
		
		// Separator
		auto *sep1 = new QFrame(rasterCompartment_);
		sep1->setFrameShape(QFrame::VLine);
		sep1->setStyleSheet("color: rgba(64, 180, 255, 0.3);");
		layout->addWidget(sep1);
		
		// Mode
		layout->addWidget(new QLabel("Mode:", rasterCompartment_));
		auto *modeCombo = new QComboBox(rasterCompartment_);
		populateRasterModeCombo(modeCombo, true);
		modeCombo->setMinimumWidth(140);
		layout->addWidget(modeCombo);
		
		// Wire mode combo to raster override system
		connect(modeCombo, &QComboBox::activated, this, [this, modeCombo](int) {
			if (syncingRasterUi_) return;
			const int mode = modeCombo->currentData().toInt();
			if (mode < 0) {
				setRasterOverridesEnabledForSelectedImage(false);
				return;
			}
			setRasterOverridesEnabledForSelectedImage(true);
			setRasterOverrideFieldForSelectedImage("Raster Mode", [mode](laserapp::SvgShape &s) {
				s.rasterModeOverride = mode;
			});
			// Sync the other raster mode combo if present
			if (rasterModeCombo_) {
				syncingRasterUi_ = true;
				const int idx = rasterModeCombo_->findData(mode);
				if (idx >= 0) rasterModeCombo_->setCurrentIndex(idx);
				syncingRasterUi_ = false;
			}
		});
		rasterBarModeCombo_ = modeCombo;
		
		// DPI
		layout->addWidget(new QLabel("DPI:", rasterCompartment_));
		auto *dpiCombo = new QComboBox(rasterCompartment_);
		dpiCombo->addItem("127", 127);
		dpiCombo->addItem("254", 254);
		dpiCombo->addItem("318", 318);
		dpiCombo->addItem("508", 508);
		dpiCombo->setCurrentIndex(1);
		dpiCombo->setFixedWidth(60);
		layout->addWidget(dpiCombo);
		
		// Levels
		layout->addWidget(new QLabel("Levels:", rasterCompartment_));
		auto *levelsSpin = new QSpinBox(rasterCompartment_);
		levelsSpin->setRange(2, 256);
		levelsSpin->setValue(16);
		levelsSpin->setFixedWidth(50);
		layout->addWidget(levelsSpin);
		
		// Separator
		auto *sep2 = new QFrame(rasterCompartment_);
		sep2->setFrameShape(QFrame::VLine);
		sep2->setStyleSheet("color: rgba(64, 180, 255, 0.3);");
		layout->addWidget(sep2);
		
		// Action buttons
		auto *traceBtn = new QPushButton("Trace", rasterCompartment_);
		traceBtn->setIcon(toolIconFor("trace", palette()));
		layout->addWidget(traceBtn);
		connect(traceBtn, &QPushButton::clicked, this, [this] {
			if (toolTraceAction_) toolTraceAction_->trigger();
		});
		
		auto *cropBtn = new QPushButton("Crop", rasterCompartment_);
		cropBtn->setIcon(toolIconFor("crop", palette()));
		layout->addWidget(cropBtn);
		connect(cropBtn, &QPushButton::clicked, this, [this] {
			if (toolCropAction_) toolCropAction_->trigger();
		});
		
		auto *selectBtn = new QPushButton("Select", rasterCompartment_);
		selectBtn->setIcon(toolIconFor("select", palette()));
		layout->addWidget(selectBtn);
		connect(selectBtn, &QPushButton::clicked, this, [this] {
			if (toolSelectAction_) toolSelectAction_->trigger();
		});
		
		// AI Tools button
		auto *aiBtn = new QPushButton("AI", rasterCompartment_);
		aiBtn->setIcon(toolIconFor("ai", palette()));
		aiBtn->setToolTip("Toggle AI Tools - Remove background, upscale, enhance");
		aiBtn->setStyleSheet(
			"QPushButton {"
			"  background: rgba(160, 80, 255, 0.12);"
			"  color: rgba(220, 190, 255, 0.95); border: 1px solid rgba(160, 80, 255, 0.35);"
			"  border-radius: 6px; padding: 5px 12px; font-weight: 600; font-size: 10px; }"
			"QPushButton:hover {"
			"  background: rgba(160, 80, 255, 0.22);"
			"  border: 1px solid rgba(160, 80, 255, 0.55); color: #fff; }"
			"QPushButton:pressed { background: rgba(160, 80, 255, 0.30); }");
		layout->addWidget(aiBtn);
		connect(aiBtn, &QPushButton::clicked, this, [this] {
			if (aiToolsCompartment_) {
				const bool isVisible = aiToolsCompartment_->isVisible();
				aiToolsCompartment_->setVisible(!isVisible);
				if (!isVisible) {
					aiToolsCompartment_->raise();
				}
			}
		});
		
		// Position at bottom-left of canvas
		if (auto *cGrid = qobject_cast<QGridLayout*>(canvasContainer_->layout())) {
			cGrid->addWidget(rasterCompartment_, 1, 1, Qt::AlignBottom | Qt::AlignLeft);
		}
		
		// Shadow for raster bar
		{
			auto *shadow = new QGraphicsDropShadowEffect(rasterCompartment_);
			shadow->setBlurRadius(20);
			shadow->setColor(QColor(20, 100, 200, 60));
			shadow->setOffset(0, -3);
			rasterCompartment_->setGraphicsEffect(shadow);
		}
		rasterCompartment_->setVisible(false);  // Hidden until raster image selected
		rasterCompartment_->raise();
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

			statusBar()->showMessage(QStringLiteral("Preset saved."), 2500);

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
