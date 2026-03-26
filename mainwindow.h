// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#ifndef MAINWINDOW_H
#define MAINWINDOW_H

// Qt Core
#include <QMainWindow>
#include <QString>
#include <QVector>
#include <QHash>
#include <QSet>
#include <QByteArray>
#include <QRectF>
#include <QPointF>
#include <QTransform>
#include <QTimer>
#include <QMetaObject>
#include <QUndoStack>
#include <QUndoGroup>
#include <QElapsedTimer>
#include <QColor>
#include <QSharedPointer>
#include <QStatusBar>
#include <QDockWidget>
#include <QStackedWidget>
#include <QFuture>
#include <optional>
#include <functional>

// Project headers for complete types
#include "svg_structured.h"
#include "gcode_export.h"
#include "gcode_preview_view.h"
#include "sleep_guard.h"
#include "fiducial_detector.h"
#include "mainwindow_helper_widgets.h"
#include "ai/ai_tools_panel.h"
#include "commands.h"
#include "svg_view.h"
#include "tool_icon_for.h"
#include "ruler_widget.h"
#include "canvas_compartment_manager.h"
#include "machine_library_compartment.h"
#include "materials_library_compartment.h"
#include "gear_animator_dialog.h"
#include "generator_overlay_host.h"
#include "scene_3d_document.h"

class GeneratorOverlay;
class CameraDockWidget;
class HeightMapCompartment;

namespace laserapp {
class CameraManager;
class SensorManager;
class HeightMap;
class HeightMapScanner;
class AuxiliaryManager;
class CollaborationEngine;
class AssemblyDocument;
class ParametricFeatureEngine;
class PcbAutoRouter;
struct PcbBoard;
class SchematicModel;
class GlobalParameterTable;
class DesignConfigurationManager;
class DesignTemplateLibrary;
class SnapEngine;
class OfflineSyncManager;
class MotionStudy;
class SchematicCanvas;
class PcbLayoutCanvas;
} // namespace laserapp

// Qt Widgets includes
#include <QTextEdit>
#include <QProgressBar>

// Qt Widgets
class QTextEdit;
class QStackedWidget;
class QWidget;
class QLabel;
class QAction;
class QMenu;
class QToolBar;
class QToolButton;
class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QSpinBox;
class QSlider;
class QPushButton;
class QLineEdit;
class QFontComboBox;
class QDockWidget;
class QListWidget;
class QTableWidget;
class QTreeWidget;
class ReorderableOperationsTable;
class QAbstractButton;
class QGroupBox;
#include "themed_overlay_widget.h"
class QTabWidget;
class QStackedLayout;
class QPropertyAnimation;
class QActionGroup;
class QTabBar;
class QTextBrowser;
class QNetworkAccessManager;
class QWizard;
class QStatusBar;
class QDir;
class QFormLayout;
class QPrinter;
class QSplitter;

// Qt Multimedia
#if defined(LASERAPP_USE_QT_MULTIMEDIA)
class QCamera;
class QMediaCaptureSession;
class QVideoSink;
#endif

// Qt Gui
#include <QPainterPath>
class QImage;
class QIcon;
class QKeyEvent;
class QCloseEvent;
class QResizeEvent;
class QDragEnterEvent;
class QDragMoveEvent;
class QDropEvent;
class QEvent;
class QMovie;
class QWizard;

// Forward declarations
class SvgView;
class RulerWidget;
class ToolPaletteWidget;
class GrblAutoDetector;
class GcodePreviewView;
class MaterialsLibraryCompartment;
class CanvasCompartmentManager;
class LayerToolbarCompartment;
class AdvancedLayerPropertiesCompartment;
class MachineManagerCompartment;
class MachineLIbraryCompartment;
class DiscoveredMachinesCompartment;
class MachineEditorCompartment;
class AiToolsCompartment;
class MenuCompartment;
class AuxiliaryCompartment;
class RightRailCompartment;
class RightRailAiPanel;
class GeneratorPanelWidget;
class BlueprintEditorOverlay;

namespace laserapp {
	class AssetLibraryPanel;
	class CloudLibraryClient;
	class BuiltinAssetBrowser;
	class MachineControlCompartment;
	class CamCompartment;
	class MonitoringDashboard;
	class RemoteMonitorCompartment;
	class RemoteMonitorServer;
	class FleetManager;
	class FleetDashboardCompartment;
	class ProductionCompartment;
	class ProductionManager;
	class FleetJobRouter;
	class FleetJobRouterCompartment;
	class AutomationPipeline;
	class AutomationCompartment;
	class BarcodeScanner;
	class ProbeCompartment;
	class ToolLibraryCompartment;
	class WorkOffsetCompartment;
	class TransportDockCompartment;
}

namespace laserapp {
	class GrblController;
	class LaserController;
	class RuidaController;
	class SmoothieController;
	class GalvoController;
	class IndustrialController;
	class GweikeController;
	class RuidaEmulator;
	class Gl3DPreviewWindow;
	class Gl3DPreviewWidget;
	class Canvas3dWidget;
	class Design3dDock;
	class Design3dManufactureWidget;
	class MaterialPreview3DWidget;
	class Scene3dDocument;
	class SleepGuard;
	enum class MachineType;
	enum class LayerOperationType;
	enum class EngraveMode;
	enum class SvgShapeType;
	enum class MaterialType;
	struct SvgShape;
	struct SvgDocument;
	struct GcodeSettings;
	struct PathOptimizationStats;
	struct TriangleMesh;
	struct ProjectMetadata;
	struct ShapeAsset;
	namespace ai {
		class AiToolsPanel;
		struct BackgroundRemovalParams;
	}
}

struct GcodeEstimate;
struct LaserAppDetectedFiducial;
enum class MachineSurfaceMode;
enum class EasySetOpKind;

// Document units enum
enum class DocumentUnits {
	Millimeters = 0,
	Inches = 1,
};

class MainWindow final : public QMainWindow, public GeneratorOverlayHost {

	// Friend declarations for commands that need access to private members
	friend class MoveShapeCommand;
	friend class BooleanCommand;
	friend class TransformShapeCommand;
	friend class ImageHrefCommand;
	friend class ReplaceDocumentCommand;
	friend class ReplaceScene3dCommand;
	friend class GeneratorOverlay;
	friend class BoxGeneratorOverlay;
	friend class KerfTestOverlay;
	friend class PuzzleOverlay;
	friend class BearingOverlay;
	friend class ShaftOverlay;
	friend class LivingHingeOverlay;
	friend class MountingPlateOverlay;
	friend class MaterialTestOverlay;
	friend class CardboardBoxOverlay;
	friend class PlanetaryGearsOverlay;
	friend class QrCodeOverlay;
	friend class BarcodeOverlay;
	friend class MapSignOverlay;
	friend class OrnamentOverlay;
	friend class Slices3dOverlay;
	friend class GearTrainOverlay;
	friend class GearAnimatorOverlay;

public:
	// Public methods
	void importImageAtPath(const QString &path);
	void showRotarySetupWizard();
	void showGrblSettingsViewer();
	void showFirmwareUpdateDialog();

	// GeneratorOverlayHost interface
	SvgView *canvasPreview() const override;
	QRectF hostWorkAreaRect() const override;
	bool hasStructuredDoc() const override;
	laserapp::SvgDocument currentDocument() const override;
	laserapp::SvgDocument makeGeneratorBaseDoc() const override;
	QVector<int> ensureGenLayers(laserapp::SvgDocument &doc, int count,
								 const QString &baseName) override;
	void pushGeneratorCommand(const QString &label,
							  const laserapp::SvgDocument &before,
							  const laserapp::SvgDocument &after,
							  const QVector<int> &selectIndices = {}) override;
	void showStatusMessage(const QString &msg, int ms = 4000) override;
	int activeLayerIndex() const override;
	double mmPerDocUnit() const override;
	bool usesInches() const override;
	bool ensureStructuredForGenerator(const QString &title) override;
	int ensureTraceLayerInDoc(laserapp::SvgDocument &doc, int baseLayer,
							  const QString &name, const QColor &color) override;

	/// Called by DesignScriptEngine to commit a script's document mutations as
	/// a single undoable command.
	void commitScriptDocument(const laserapp::SvgDocument &before,
	                          const laserapp::SvgDocument &after,
	                          const QString &label);

	// Generator overlay management
	void showGeneratorOverlay(const QString &id);
	void hideActiveGeneratorOverlay();

	// Nested structures
	struct GrblJob {
		QString id;
		QString name;
		QString gcodePath;
		int totalLines = 0;
		int resumeLine = 0;
		quint64 fileFingerprint = 0;
	};

	struct CustomMaterialEntry {
		QString name;
		QString imagePath;
	};

	/// Distinguishes 2D laser tabs from 3D design tabs.
	enum class TabType { Laser2D = 0, Design3D = 1 };

	struct ProjectTabState {
		QString title;
		QString path;
		bool dirty = false;
		TabType tabType = TabType::Laser2D;
		int design3dCanvasSlot = -1; ///< Phase 2: per-tab 3D canvas pool slot
		int design3dUndoSlot = -1;   ///< Phase 2: per-tab 3D undo stack pool slot
		int pairedTabIndex = -1;
		int unifiedWorkspaceMode = 0; ///< 0=Laser2D, 1=Design3D, 2=Manufacture
		QByteArray payload;           ///< 2D: serialized project; 3D: serialized Scene3dDocument
		std::optional<laserapp::Scene3dDocument> liveScene3dDoc; ///< Phase 2: in-memory 3D tab document
		QByteArray liveScene3dSnapshot; ///< Phase 2: in-memory 3D tab snapshot baseline
		bool payloadIsProject = false;
		laserapp::GcodeSettings gcodeSettings{};
		laserapp::MachineType machineType;
		QString activeMachine;
		QString activeMaterial;
	};

	struct GrblSession {
		int id = 0;
		QString label;
		QSharedPointer<laserapp::GrblController> controller;
		QVector<GrblJob> queue;
		int activeJobIndex = -1;
		bool isQueueRunning = false;
		int checkModeDisableRetries = 0;
		QString lastPortName;
		int lastBaudRate = 115200;
		bool autoReconnectEnabled = true;
		int autoReconnectAttempts = 0;
		QTimer *autoReconnectTimer = nullptr;
		bool logEnabled = false;
		QString logPath;
		QString firmwareKey;
		QString portName;
		int baudRate = 115200;
		QString preferredCameraSourceId; // Camera associated with this machine for alignment
	};

	// Public enums
	enum class PivotPoint {
		TopLeft,
		Top,
		TopRight,
		Left,
		Center,
		Right,
		BottomLeft,
		Bottom,
		BottomRight,
	};

	enum class FlipMode {
		BakeVectors = 0,
		Transform = 1,
	};

	enum class QrEccLevel { L = 0, M = 1, Q = 2, H = 3 };

	// Public member variables
	QLabel *docStatusLabel_ = nullptr;
	QLabel *zoomStatusLabel_ = nullptr;
	QLabel *cursorStatusLabel_ = nullptr;
	QLabel *selectionStatusLabel_ = nullptr;
	QLabel *modeStatusLabel_ = nullptr;
	QString lastCursorPos_;
	QString lastSelectionInfo_;
	QLabel *snapStatusLabel_ = nullptr;
	QLabel *gridStatusLabel_ = nullptr;
	QLabel *canvasBackgroundStatusLabel_ = nullptr;

	// Constructor
	MainWindow();

	// Public helper methods
	void setupAutoSave();
	void performAutoSave();
	void clearAutoSave();
	void startXtoolWifiStatusPolling();
	void probeXtoolWifiConnection();
	void probeXtoolWifiEndpoint(const QString &path, bool isFallback);
	void pollXtoolWifiProgress();
	void pollXtoolWifiPosition();
	bool openFileAtPath(const QString &path);
	void openGcodeAndProcess();
	void showStartupWorkflowOnLaunch();

protected:
	// Event handlers
	bool eventFilter(QObject *obj, QEvent *event) override;
	void closeEvent(QCloseEvent *event) override;
	void resizeEvent(QResizeEvent *event) override;
	void changeEvent(QEvent *event) override;
	void dragEnterEvent(QDragEnterEvent *event) override;
	void dragMoveEvent(QDragMoveEvent *event) override;
	void dropEvent(QDropEvent *event) override;
	void keyPressEvent(QKeyEvent *event) override;
#if !defined(__ANDROID__) && !defined(Q_OS_IOS)
	void mousePressEvent(QMouseEvent *event) override;
	void mouseMoveEvent(QMouseEvent *event) override;
	void mouseReleaseEvent(QMouseEvent *event) override;
	void mouseDoubleClickEvent(QMouseEvent *event) override;
#endif

private:
	enum class UnifiedWorkspaceMode : int;

	// Document management
	void applyDocument(const laserapp::SvgDocument &doc, bool markDirty);
	void setDirty(bool dirty);
	bool maybeSave();
	bool maybeSaveAllTabs();
	void syncCurrentTabInfo();
	void updateWindowTitleFromTab();

	// Tab management
	void switchToTab(int index);
	ProjectTabState buildCurrentTabState() const;
	void storeCurrentTabState();
	QString tabTitleForState(const ProjectTabState &state) const;
	void setTabIconForType(int index, TabType type);
	void ensurePlusTab();
	int plusTabIndex() const;
	bool isPlusTabIndex(int idx) const;
	laserapp::ProjectMetadata buildProjectMetadataForCurrent(const laserapp::SvgDocument &doc) const;
	void applyProjectMetadataToCurrent(const laserapp::ProjectMetadata &metadata);
	bool applyTabState(const ProjectTabState &state);
	int createNewTab(const QString &titleHint = QString());
	void closeTab(int index, bool forceDiscard = false);
	void initProjectTabs();
	void ensureCrossTabViewerDock();
	void refreshCrossTabViewerPane();
	void toggleCrossTabViewerPane(bool on);
	void syncCompanion3dCameraFromActiveCanvas();

	// File operations
	void openFile();
	bool openFilePath(const QString &path);
	bool openFileInNewTab(const QString &path);
	bool save();
	bool saveAs();
	void saveProjectToCloud();
	void openProjectFromCloud();
	void renameProjectInCloud();
	void duplicateProjectInCloud();
	void deleteProjectFromCloud();
	void importSvgIntoNewLayer();  // Prompts for file
	void importSvgIntoNewLayer(const QString &path, bool heuristics = false);
	void importSvgFromString(const QString &svgString, const QString &undoLabel);
	QString exportSelectedShapesToSvgString() const;
	void importImageIntoNewLayer();  // Prompts for file
	void importImageIntoNewLayer(const QString &path);
	void installCatalogAsset(const QJsonObject &catalogItem);
	void insertBuiltinAsset(const QJsonObject &asset);
	void exportGcode();
	void exportBatchGcodeCsv();
	void openMarketplaceExportDialog();
	void exportSvg();
	void exportSelectionToSvg();
	void exportSvgTextOutlined(bool forceSavePath = false);
	void showOrderCuttingDialog();
	bool newDocumentFromTemplate();
	void showTemplateGallery();
	void showKeyboardShortcutsEditor();
	void loadSavedShortcuts();

	// Job operations
	void processJob(bool pauseAtEnd = false);
	void showDspUploadDialog();
	void runMeshQfdAnalysis();
	void ensureQfdReportsDock();
	void showQfdReportInApp(const QString &qfdDirPath, const QString &selectedAnimationPath = QString());
	void frameActiveMachine();

	// Print operations
	void printDesign();
	void printPreviewDesign();
	void printToolpath();
	void printPreviewToolpath();
	void renderSceneToPrinter(QGraphicsScene *scene, const QRectF &contentRect, QPrinter *printer, bool scaleToFit);
	void printGcodeText(const QString &gcode);

	// 3D Printing
	void show3dPrintDialog();

	// UV Subsurface Laser Engraving (SSLE)
	void showSsleDialog();

	// 3D Design (CSG modelling)
	void show3dDesignDialog();
	int createNew3dTab(const QString &titleHint = QString(),
		UnifiedWorkspaceMode initialMode = UnifiedWorkspaceMode::Design3D);
	void setup3dCanvasContainer();
	void setUnifiedWorkspaceMode(UnifiedWorkspaceMode mode);
	void syncUnifiedWorkspaceModeButtons();
	void updateWorkspaceModeActionGating();
	void sync3dHudReservedMargins();
	void toggle3dSceneCompartment();
	void toggle3dManufactureCompartment();
	void position3dManufactureCompartment();
	void store3dTabState();
	void apply3dTabState(const ProjectTabState &state);
	void update3dCanvasFromScene();
	void record3dSceneChangeForUndo(const QString &sourceLabel, const QString &sourceKey = QString());
	void switchCanvasForTabType(TabType type);
	void update3dDockVisibility(bool show3d);
	void extrudeSelectedShapesTo3d();
	void createPlateWithCenterHole();
	void createMekiwuParametricIdeaAndPrint();
	void run3dParametricGenerator(const QString &generatorKey);
	void startViewportSketchWorkspace();
	void wireDesign3dCanvas(laserapp::Canvas3dWidget *canvas);
	int ensure3dCanvasPoolSlot(ProjectTabState &state);
	void activate3dCanvasPoolSlot(int slot);
	QUndoStack *ensure3dUndoStackForSlot(int slot);
	void activate3dUndoStackForTab(ProjectTabState &state);

	// Session management
	GrblSession &createGrblSession(const QString &name = QString());

	// UI update methods
	void updateZoomStatus();
	void updateWorkspaceStatus();
	void updateSelectionStatus(const QVector<int> &indices, const QRectF &bounds);
	void updateToolModeStatus(SvgView::Tool tool);
	void updateAiToolsPanelForSelection();
	void updateToolCompartmentForSelection();
	void switchToCompartment(int compartmentIndex);
	void setLayerPropertiesVisible(bool visible);
	void setObjectPropertiesVisible(bool visible);
	void showTextToolOverlay(const QPointF &scenePos);
	void hideTextToolOverlay();
	void updateTextLivePreview();
	void commitTextFromOverlay();
	void showPolygonOverlay();
	void hidePolygonOverlay();
	void updatePolygonLivePreview();
	void commitPolygonFromOverlay();
	void installAdvanceOnEnter(QWidget *root);
	void syncLayerPaletteUiFromDoc();
	void pulseLayerPreview(int layerIndex);
	void updatePropertiesDockVisibility();
	void syncImageToolbarFromDoc();
	void loadDocumentUnits();
	void updateMachineStatus();
	void refreshRunJobDock(bool recompute);
	void updateGrblQueueUi();
	void updateStatusStrip();
	void updateCursorStatus(const QPointF &scenePos, bool valid);
	void showLayerHoverPreview(int layerIndex);
	void clearLayerHoverPreview();
	int computeLayerReorderTargetIndex(const QPoint &globalPos);
	void reorderLayersByMove(int fromIndex, int toIndex);
	QColor nextLayerColor(int index) const;
	void updateSnapGridStatus();
	void refreshStatusChipThemes();
	void updateSelectionOverlayInfo();
	void setChipActive(QLabel *label, bool active, const QColor &accent = QColor(34, 197, 94));
	QString statusUnitSuffix() const;
	double toDocumentUnits(double mm) const;

	// Helper methods
	QIcon neonIcon(QStyle::StandardPixmap sp, const QSize &size = QSize(20, 20)) const;

	// UI creation methods
	void createStatusBar();
	void createLayerPaletteBar();
	void createGrblDock();

	void createToolCompartments();
	void createToolBar();
	void createLeftToolBar();
	void createTransformDock();
	void createRasterSettingsDock();
	void createAdvancedLayerPropertiesCompartment();
	void createMaterialsLibraryCompartment();
	void createMachineManagerCompartment();
	void createMachineLibraryCompartment();
	void createDiscoveredMachinesCompartment();
	void createMachineEditorCompartment();
	bool isDiscoveredMachinesCompartmentSuppressed() const;
	void setDiscoveredMachinesCompartmentSuppressed(bool suppressed) const;
	void createAiToolsCompartment();
	void createRightRailCompartment();
	void createHeightMapCompartment();
	void createMenuCompartment();
	void createMachineControlCompartment();
	void createCamCompartment();
	void createMonitoringDashboard();
	void createRemoteMonitorCompartment();
	void createFleetCompartments();
	void createCncCompartments();
	void createCameraDock();
	void onCameraTraceRequested(const QString &sourceId, const QImage &frame, const QTransform &imageToScene);
	void onCameraDetectMaterial(const QString &sourceId, const QImage &frame);
	bool automaticPartAlignmentEnabled() const;
	void setAutomaticPartAlignmentEnabled(bool enabled) const;
	QString preferredAutomaticPartAlignmentCamera() const;
	void setPreferredAutomaticPartAlignmentCamera(const QString &sourceId) const;
	bool prepareAutomaticPartAlignment(const laserapp::SvgDocument &sourceDoc, laserapp::SvgDocument *alignedDocOut = nullptr, QString *statusOut = nullptr, bool ignorePreference = false);
	laserapp::SvgDocument applyAutomaticPartAlignment(const laserapp::SvgDocument &doc) const;
	void clearAutomaticPartAlignment(bool clearCanvasPreview = true);
	void updateAutomaticPartAlignmentStatusChip(const QString &statusMessage = QString());
	void onPhotogrammetryRequested();
	void createAiToolsDock();
	void createShapeLibraryDock();
	void createAssetLibraryDock();
	void createTransportDock();
	void showTransportManager();

	// ── Assembly / Collaboration / PCB advanced docks ──
	void createAssemblyDock();
	void createCollaborationDock();
	void createPcbAdvancedDock();
	void createSchematicDock();

	// ── 3D Boolean Operations ──
	void booleanUnionMeshes();
	void booleanSubtractMeshes();
	void booleanIntersectMeshes();

	// ── Advanced 2D editing operations ──
	void filletSelectedPaths();
	void chamferSelectedPaths();
	void offsetSelectedPaths();
	void trimSelectedPath();
	void extendSelectedPath();

	// Workflow and initialization
	void showStartupWorkflow(bool onLaunch);
	void checkForUpdatesOnStartup();
	void syncMaterialsUiFromProfiles();

	// Helper functions
	laserapp::LayerOperationType opTypeFromIndex(int idx) const;
	laserapp::EngraveMode engraveModeFromIndex(int idx) const;

	// Layer operations
	void moveSelectionToRelativeLayer(int delta);
	void moveSelectionToNewLayer();
	void createMaskForSelection();

	// Document settings
	void setDocumentUnits(DocumentUnits u);

	// Generator functions
	void showGearAnimator();

	// Machine control
	void toggleRuidaEmulator(bool on);

	// Nested enums
	enum class UnifiedWorkspaceMode {
		Laser2D,
		Design3D,
		Manufacture,
	};

	enum class Main3DContentMode {
		None,
		Flat2D,
		MeshSlices,
	};

	enum ToolCompartment { Default = 0, AI = 1 };

	struct CompartmentToolBtn {
		QToolButton *btn = nullptr;
		QAction *action = nullptr;
	};

	enum class BooleanOp {
		Union,
		Subtract,
		Intersect,
	};

	enum class ArrangeOp {
		BringForward,
		SendBackward,
		BringToFront,
		SendToBack,
	};

	enum class CenterAxis {
		X,
		Y,
		Both,
	};

	enum class AlignOp {
		Left,
		HCenter,
		Right,
		Top,
		VCenter,
		Bottom,
	};

	enum class DistributeOp {
		HCenters,
		VCenters,
		HGaps,
		VGaps,
		HGapsAll,
		VGapsAll,
	};

	enum class SendMethod {
		GrblSerial,
		XtoolWifi,
		Ruida,
		GcodeController,  // Non-GRBL controllers with G-code streaming (Smoothie)
		Unsupported
	};

	enum class BoreShape {
		Round = 0,
		DFlat = 1,
	};
	enum class BoxJointMode {
		TabsOnly = 0,
		SlotsOnly = 1,
		TabsAndSlots = 2
	};

	// Private helper methods
	laserapp::GrblController *activeGrbl();
	GrblSession &activeGrblSession();
	laserapp::LaserController *getActiveController() const;
	SendMethod activeMachinePreferredSendMethod() const;
	bool activeMachinePrefersWifiSend() const;
	bool supportsLiveSerial() const;
	bool supportsOfflineUpload() const;
	void showFrameSettingsDialog();
	void enqueueFrameSelectionJob();
	void enqueueFrameRectJob();
	void handleFrameSelection();
	void handleFrameAll();
	void handleFrameOutline();
	void enterFramingMode();
	void exitFramingMode();
	void updateFramingModeUI();
	void triggerFrameSelection();
	void triggerFrameAll();
	void triggerFrameOutline();
	QString buildFrameGcodeForSelection(bool boundingRect, QString *warningsOut = nullptr);
	QString buildFrameOutlineGcode(QString *warningsOut = nullptr);
	QString buildFrameGcodeForBoundsMm(const QRectF &boundsMm, QString *warningsOut = nullptr);
	laserapp::GcodeSettings makeFrameSettings() const;
	laserapp::SvgLayer makeFrameLayer(const laserapp::GcodeSettings &s) const;
	void insertShapeFromAsset(const laserapp::ShapeAsset &asset);
	void refreshMachineManagerCompartment();
	void createDefaultCompartment();
	void createRasterCompartment();
	void setCompartmentPillLit(QLabel *pill, bool lit);
	static void setGroupBoxIcon(QGroupBox *groupBox, const QString &iconPath, const QString &text);
	QString grblJobsDirPath() const;
	QStringList cleanGcodeLinesForQueue(const QString &gcode);
	void saveGrblQueueCheckpoint();
	void flushGrblQueueCheckpoint();
	static QString grblQueueCheckpointPath(int sessionIndex);
	void saveGrblQueueCheckpointNow();
	void loadGrblQueueCheckpoint();
	void attemptGrblReconnect(int sessionIndex);
	void startSilentAutoConnectRetry();
	void stopSilentAutoConnectRetry();
	QStringList parseCsvLine(const QString &line);
	QString padSerialValue(int value, int digits) const;
	bool isDefaultSvgTemplatePlaceholderDoc() const;
	static bool isDefaultSvgTemplatePlaceholderDoc(const laserapp::SvgDocument &doc);
	struct AutomaticPartAlignmentState;
	QString uniqueLayerName(const QString &baseName) const;
	static QString uniqueLayerName(const QVector<laserapp::SvgLayer> &layers, const QString &baseName);
	void separateImageShapesIntoOwnLayers(laserapp::SvgDocument &doc) const;
	QVector<int> ensureGeneratorLayers(laserapp::SvgDocument &doc, int count, const QString &baseName);
	laserapp::SvgDocument makeGeneratorBaseDocument() const;
	/// Scan AppDataLocation/generators/ for installed .axblueprint files and
	/// register each as a named generator in the generator panel.
	void loadInstalledBlueprints();
	/// Open (or raise) the floating JS Script Editor dialog.
	void openScriptEditor();
	QVector<laserapp::SvgShape> makeBoxPanelShapes(double w, double h, double d, double thickness, double fingerSizeOverride, double kerfMm, BoxJointMode mode, bool includeTopBottom) const;
	static QPainterPath makePuzzleGrid(int cols, int rows, double pieceW, double pieceH, double tabSize, double tabNeck, unsigned int seed);
	QVector<laserapp::SvgShape> makeOrnamentShapes(int typeIndex, double widthMm, double heightMm, double holeDiameterMm, double holeInsetFromTopMm) const;
	QVector<laserapp::SvgShape> makeGearShapes(int teeth, double moduleMm, double pressureAngleDeg, double boreDiameterMm, double backlashMm, double clearanceMm) const;
	QVector<QPointF> makeInvoluteGearOutlinePoints(int teeth, double moduleMm, double pressureAngleDeg, double backlashMm, double clearanceMm, double *outRootRadius = nullptr, double *outOuterRadius = nullptr) const;
	static void rotateShapes(QVector<laserapp::SvgShape> &shapes, double deg);
	static double halfPitchDeg(int teeth);
	static QPointF polarPoint(double r, double aRad);
	static double involuteInv(double aRad);
	static double thetaAtRadius(double r, double rb, double thetaPitchHalf, double invAtPitch);
	static laserapp::SvgShape makeCircleShape(double radiusMm);
	static laserapp::SvgShape combineContoursIntoSinglePath(const QVector<laserapp::SvgShape> &shapes);
	QVector<laserapp::SvgShape> makeTreeOrnamentShapes(double widthMm, double heightMm, double holeDiameterMm, double holeInsetFromTopMm) const;
	QVector<laserapp::SvgShape> makeRoundOrnamentShapes(double widthMm, double heightMm, double holeDiameterMm, double holeInsetFromTopMm) const;
	QVector<laserapp::SvgShape> makeBulbOrnamentShapes(double widthMm, double heightMm, double holeDiameterMm, double holeInsetFromTopMm) const;
	QVector<laserapp::SvgShape> makeSnowGlobeOrnamentShapes(double widthMm, double heightMm, double holeDiameterMm, double holeInsetFromTopMm) const;
	static laserapp::SvgShape makePolygonShape(const QVector<QPointF> &pts);
	QVector<QPointF> makeInternalGearInnerOutlinePoints(int teeth, double moduleMm, double pressureAngleDeg, double backlashMm, double clearanceMm, double *outTipRadius = nullptr, double *outRootRadius = nullptr) const;
	QVector<laserapp::SvgShape> makeInternalGearRingShapes(int teeth, double moduleMm, double pressureAngleDeg, double backlashMm, double clearanceMm, double rimMm) const;
	void applyGearAnimatorToCanvas(GearAnimatorDialog::GeneratorTarget target, const QVariantMap &payload);
	static void applyBoreShapeToGear(QVector<laserapp::SvgShape> &shapes, double boreDiameterMm, BoreShape boreShape, double flatOffsetMm);
	static void appendGearKeyway(QVector<laserapp::SvgShape> &shapes, int teeth, double moduleMm, double boreDiameterMm, double clearanceMm, double keyWidthMm, double keyDepthMm, double angleDeg);
	static void appendGearHubCircle(QVector<laserapp::SvgShape> &shapes, int teeth, double moduleMm, double boreDiameterMm, double clearanceMm, double hubOuterDiameterMm);
	static void appendGearLighteningHoles(QVector<laserapp::SvgShape> &shapes, int teeth, double moduleMm, double boreDiameterMm, double clearanceMm, int holeCount, double boltCircleDiameterMm, double holeDiameterMm);
	QVector<laserapp::SvgShape> makeRackShapes(double lengthMm, double moduleMm, double pressureAngleDeg, double backlashMm, double clearanceMm, double rackHeightMm) const;
	static QVector<QRectF> makeSlotRects(double w, double h, double thickness, double fingerSizeOverride, double kerfMm, bool slotTop, bool slotRight, bool slotBottom, bool slotLeft);
	static QPainterPath makePuzzleEdge(double length, bool hasTab, bool tabOut, double tabSize, double tabNeck);
	static QPainterPath makeTabbedRectPath(double w, double h, double thickness, double fingerSizeOverride, bool tabTop, bool tabRight, bool tabBottom, bool tabLeft);
	static int fingerCountForEdge(double edgeLen, double thickness, double fingerSizeOverride);
	double mmPerDocumentUnit() const;
	QStringList loadRecentFiles();
	QString grblSessionDisplayName(const GrblSession &s) const;
	void rebuildGrblControllerCombo();
	void handleGrblConnectionChanged(int sessionIndex, bool connected, bool updateUi);
	void setActiveGrblIndex(int idx);
	void noteGrblResponseEvidence(const QString &line);
	void clearGrblResponseEvidence();
	void noteXtoolWifiResponseEvidence();
	void clearXtoolWifiResponseEvidence();
	bool hasFreshGrblResponseEvidence() const;
	bool hasFreshXtoolWifiResponseEvidence() const;

	// Window state management
	void saveWindowStateToSettings();
	bool restoreWindowStateFromSettings();
	void clearWindowStateInSettings(bool clearGeometry, bool clearDockState);
	void forceHideMaterialsDock();
	void showMaterialsLibrary(bool visible);
	void syncDockToggleActionsFromVisibility();
	void applyDefaultDockLayout();
	void registerDockForLayoutSafety(QDockWidget *dock, int preferredSideWidth = 380);
	void enforceDockLayoutSafety(QDockWidget *triggerDock = nullptr);
	QVector<QDockWidget *> dockWidgetsForLayoutSafety() const;
	void ensurePanelsVisible();
	void repositionCanvasOverlays();
	void restoreWindowStateOrDefault();
	void sanitizeWindowGeometryForCurrentScreen(bool enforceMinimumSize);
	void anchorRightRailCompartment();
	void normalizeTopToolbars();
	void installWindowGeometryWatchdog();
	void rebindScreenGeometryWatchdog();

	// UI Helper methods
	void createMaterialsDock();
	void createLayersDock();
	void createOperationsDock();
	void syncLayersUiFromDoc();
	void setToolActionsEnabled(bool enabled);
	void hideToolStatusLabels(bool showNodes = false, bool showMeasure = false);
	void showEstimateLayerDetails();
	bool centerJobInWorkspace(QString *outReason);
	void enqueueFrameJobBounds();
	void enqueueFrameOutline();
	void enqueueFramePerMachine();
	bool enqueueGrblGcodeJob(const QString &name, const QString &gcode, bool startNow = false);
	void enqueueCurrentDocumentAsGrblJob(bool startNow = false);
	void startNextGrblJobIfAny();
	void cancelActiveGrblJob();
	void emergencyStopAll();
	QString makeDryRunGcodeLaserOff(const QString &gcode, QString *notesOut = nullptr) const;
	void populateRasterModeCombo(QComboBox *combo, bool includeHeightMap);
	void updateRasterQuickModePanel(int mode);
	void applyModernPanelStyle(QWidget *panel);
	void setLayerVisibility(int layerIndex, bool visible);
	void setLayerLocked(int layerIndex, bool locked);
	void setCompartmentPillLit(QWidget *widget, bool lit);
	void selectAllShapesInLayer(int layerIndex);
	void addLayer();
	void moveSelectionToLayer(int targetLayerIndex);
	void moveSelectionToNextLayer();
	void smooshLayersIntoActiveLayer();
	void deleteActiveLayer();
	void renameActiveLayer();
	void duplicateActiveLayer();
	void duplicateActiveLayerWithOffsets();
	void setOutputEnabledForLayer(int layerIndex, bool enabled);
	void rebuildLayerPaletteBarBase();
	void setLayersUiEnabled(bool enabled);
	void onLayerVisibilityToggled(int layerIndex);
	void onLayerLockToggled(int layerIndex);
	void ensureStructuredForGenerator();
	void syncOperationsUiFromDoc();
	void syncBasicLayerPanelFromDoc();
	void setOperationsUiEnabled(bool enabled);
	static bool editMaterialDialog(QWidget *parent, ProfilesManager::MaterialProfile &m);
	static void easySetTryImportMaterialParaIntoLibrary(QWidget *parent, int materialId);
	QString easySetPreferredDeviceModeCode() const;
	void applyTransformToShape(laserapp::SvgShape &shape, const QTransform &t);
	void threadSafeDeleteLater(QObject *obj);
	void updateMachineManagerConnectionStatus();
	bool tryParseViewBoxRect(const QString &viewBox, QRectF &outRect);
	QImage loadImageFromHref(const QString &href);
	QString imageToPngDataUrl(const QImage &img);

	// Document operations
	void addShape(laserapp::SvgShape shape);
	void refreshPreview();
	void showStructuredDoc(const laserapp::SvgDocument &doc);
	QPainterPath shapeToScenePath(const laserapp::SvgShape &shape) const;
	QPainterPath documentCombinedScenePath(const laserapp::SvgDocument &doc) const;
	static bool deserializeShapesFromClipboard(const QByteArray &bytes, QVector<laserapp::SvgShape> &outShapes);
	void updateClipboardActionEnabled();
	void copySelectionToClipboard();
	void pasteFromClipboard(bool inPlace = false);
	QStringList loadRecentFiles() const;
	void saveRecentFiles(const QStringList &files);
	void addToRecentFiles(const QString &path);
	void updateRecentFilesMenu();
	void openRecentFile(const QString &path);

	// Shape operations
	void autoArrangeSelection();
	void updateArrangeActionsEnabled();
	void updateSelectionToolbarVisibility();
	void updateAlignDistributeActionsEnabled();
	void updateLayerStackActionsEnabled();
	void updateGroupActionsEnabled();
	void updateImageMaskActionsEnabled();
	void updateFlipPanelEnabled();
	void updateTilePanelEnabled();
	FlipMode currentFlipMode() const;
	void updateOutputEnabledUi(const QVector<int> &indices);
	void setOutputEnabledForSelection(const QVector<int> &indices, bool enabled);
	int selectedImageShapeIndex() const;
	void updateRasterSummaryStripFromUi();
	void updateImageRasterOverrideUi(const QVector<int> &indices);

	// Image operations
	static QRectF makeCenterCropRect01(int imgW, int imgH, double desiredAspect);
	void setImageCropPresetForSelectedImage(int preset);
	void applyCropToSelectedImage();
	void aiRemoveBackgroundFromSelectedImage();
	void aiRemoveBackgroundFromSelectedImage(const laserapp::ai::BackgroundRemovalParams &params);
	void aiUpscaleSelectedImage2x();
	void aiRemoveBackgroundWithPanelSettings();
	void aiUpscaleWithPanelSettings();
	void aiGenerateLivePreview(laserapp::ai::AiToolsPanel::Operation op);
	void aiGeneratePreviewForPanel(laserapp::ai::AiToolsPanel::Operation op);
	void aiStartPreviewWatcher(const QFuture<QImage> &future, int idx, laserapp::ai::AiToolsPanel::Operation op);
	void aiApplyPreviewToCanvas(int idx, const QImage &result);
	void aiRefreshStructuredDoc();
	void aiShowLoadingOverlay(bool show);
	void aiCancelPreview();
	QImage applyImageCropIfEnabled(QImage &&src, laserapp::SvgShape &shape);
	void maskSelectedImageWithSelection();
	void maskSelectedImageWithSelection(Qt::FillRule fillRule);
	void clearMaskForSelectedImage();
	template<typename Fn> void setHueBandFieldForSelectedImage(const QString &label, Fn mutator) {
		const int idx = selectedImageShapeIndex();
		if (idx < 0 || !structuredDoc_.has_value()) return;
		laserapp::SvgDocument before = *structuredDoc_;
		laserapp::SvgDocument after = *structuredDoc_;
		if (idx < 0 || idx >= after.shapes.size()) return;
		auto &s = after.shapes[idx];
		if (s.type != laserapp::SvgShapeType::Image) return;
		if (!s.hueBandEnabled) return;
		mutator(s);
		pendingReselectIndices_ = QVector<int>{idx};
		undoStack_.push(new ReplaceDocumentCommand(this, label, before, after));
	}
	void setHueBandEnabledForSelectedImage(bool enabled);
	void splitSelectedImageIntoHueLayers();
	void showImagePropertiesDialog();
	void autoSplitSelectedImagePreview();
	template<typename Fn> void setRasterOverrideFieldForSelectedImage(const QString &label, Fn mutator) {
		const int idx = selectedImageShapeIndex();
		if (idx < 0 || !structuredDoc_.has_value()) return;
		laserapp::SvgDocument before = *structuredDoc_;
		laserapp::SvgDocument after = *structuredDoc_;
		if (idx < 0 || idx >= after.shapes.size()) return;
		auto &s = after.shapes[idx];
		if (!s.rasterOverridesEnabled) return;
		mutator(s);
		pendingReselectIndices_ = QVector<int>{idx};
		undoStack_.push(new ReplaceDocumentCommand(this, label, before, after));
	}
	void setRasterOverridesEnabledForSelectedImage(bool enabled);
	PivotPoint currentFlipPivot() const;

	// Selection operations
	void groupSelection();
	void ungroupSelection();
	void arrangeSelection(ArrangeOp op);
	void updateBooleanPanelVisibility(const QVector<int> &indices);
	void updateCenterPanelVisibility(const QVector<int> &indices);
	void centerTwoSelected(CenterAxis axis);
	void alignSelection(AlignOp op);
	void distributeSelection(DistributeOp op);
	void updateBooleanPreview(BooleanOp op);

	// Document helpers
	static QString defaultSvgTemplate();
	QRectF workAreaRect() const;
	void applyCompactValueInputs(QWidget *root);
	QRectF documentBoundsInScene(const laserapp::SvgDocument &doc) const;
	static void splitToTranslateAndAffine(const QTransform &m, QPointF &outTranslate, QTransform &outAffine);
	void applyGlobalTransformToDocument(laserapp::SvgDocument &doc, const QTransform &t) const;
	bool maybePromptScaleToFitWorkspace(laserapp::SvgDocument &doc, const QString &title);
	QPointF clampTranslateToWorkspace(int shapeIndex, const QPointF &desired) const;

	// Machine operations
	void applyMachinePreset(laserapp::MachineType t);
	void updateMachineUi();
	void saveMachineType();
	void loadMachineType();
	void selectMachineType(bool forceDialog);
	void connectRuidaController();
	void connectSmoothieController();
	void connectGalvoController();
	void connectIndustrialController();
	void connectGweikeController();
	bool promptGcodeSettings(laserapp::GcodeSettings &settings);

	// Transform operations
	void resizeSelection(const QVector<int> &indices, double newW, double newH);
	void commitSelectionTransform(const QVector<int> &indices, const QTransform &t, const QString &label);
	void commitTextBend(int shapeIndex, QPointF baseline, bool hasCenter, QPointF center, double arcRadius, const QString &label);
	void deleteSelection();
	bool selectionBounds(const QVector<int> &selected, QRectF &outBounds) const;
	void resizeSelection();
	void resizeDocument();
	void rotateSelection();
	void rotateSelectionByDegrees(double degrees, const QString &label);
	void flipSelection(bool horizontal, const QString &label);
	void tileAndRepeatSelection();
	void createTestGridSelection();

	// Variable text and data merge
	struct CsvFilterCondition {
		QString field;
		QString op;
		QString value;
	};
	QString resolveVariableTextForExport(const laserapp::SvgShape &shape, int assignedSerial, const QString &layerName) const;
	laserapp::SvgDocument buildExportDocWithVariableText(int *serialUsedOut);
	void editVariableTextForSelection();
	QString applyCommonPlaceholders(QString templ, const laserapp::SvgShape &shape, const laserapp::SvgDocument &doc, const QHash<QString, QString> *rowMap) const;
	void dataMergeCsv();
	QVector<CsvFilterCondition> loadVariableTextFilters(bool *matchAnyOut = nullptr) const;
	void saveVariableTextFilters(const QVector<CsvFilterCondition> &filters, bool matchAny) const;
	bool csvRowMatchesFilters(const QHash<QString, QString> &row, const QVector<CsvFilterCondition> &filters, bool matchAny) const;
	QVector<int> filterCsvRowIndices(const QVector<QHash<QString, QString>> &rows, const QVector<CsvFilterCondition> &filters, bool matchAny) const;

	// Path operations
	void weldJoinSelection();
	void weldMergeOverlapsSelection();
	void weldCloseOpenPathsSelection();
	void weldUnionCloseGaps();

	// G-code generation and sending
	QString generateGcodeOrWarn(QString *warningsOut = nullptr, laserapp::PathOptimizationStats *statsOut = nullptr);
	void frameXtoolWifi();
	bool frameXtoolWifiBounds(const QRectF &bounds);
	void sendGcodeToXtoolWifi(const QString &gcode, const QString &warnings);
	void sendToXtoolWifi();

	// Path conversion
	QPainterPath shapeToLocalPath(const laserapp::SvgShape &shape) const;
	bool computeAutomaticPartAlignment(const laserapp::SvgDocument &doc, struct AutomaticPartAlignmentState &outState, QString *errorOut) const;
	bool computeAutomaticPartAlignment(const laserapp::SvgDocument &doc, struct AutomaticPartAlignmentState &outState, QString *errorOut, const QString &cameraSourceIdOverride) const;
	bool computeAlignmentForMachine(const laserapp::SvgDocument &subDoc, const QString &cameraSourceId, struct AutomaticPartAlignmentState &outState, QString *errorOut) const;
	void refreshAutomaticPartAlignmentCanvasPreview();

	// Document management
	void doBoolean(BooleanOp op);
	void cropToShape();
	void releaseSelection();
	void reverseSelectedPaths();

	// Text operations
	QPainterPath textToPathOnScenePath(const laserapp::SvgShape &textShape, const QPainterPath &guideScenePath) const;
	void textOnPath();
	QPainterPath textShapeToOutlineLocalPath(const laserapp::SvgShape &shape) const;
	laserapp::SvgDocument bakeAllTextToOutlines(const laserapp::SvgDocument &doc, int *converted, int *skipped) const;
	void textToOutline();

	// UI creation
	void createActions();
	void createMenus();

	// Material operations
	static laserapp::MaterialType guessMaterialTypeFromName(const QString &name);
	static QString guessMaterialCategoryFromName(const QString &name);
	static QStringList defaultMaterialCategories();
	static QString findTextureByTokens(const QDir &dir, const QStringList &tokens);
	static QImage loadAmbientCgBaseImage(const QString &folder, QString *outName);
	static QString materialLibraryRoot();
	static bool isMaterialLibraryPath(const QString &path);
	static QString sanitizeFileName(QString name);
	static QString makeUniqueMaterialName(const QString &baseName);
	static bool extractZipToDir(const QString &zipPath, const QString &dstDir, QString *outError);
	void rebuildCustomMaterialsFromProfiles();
	void rebuildMain3dMaterialLibraryEntries();
	static QString saveTextureToLibrary(const QString &nameHint, const QImage &img);
	static QString importTextureToLibrary(const QString &srcPath, const QString &nameHint);
	QString addImportedMaterialFromImage(const QString &name, const QImage &img, bool setActive = true);
	bool applyLibraryMaterialSelection(const QString &name);
	bool importPbrFromFolder(const QString &folder, QString *outName, const QString &nameOverride = QString());
	bool importPbrFromZip(const QString &zipPath, QString *outName, QString *outError, const QString &nameOverride = QString());
	static QImage applyTint(QImage img, const QColor &tint, double strength);
	static QImage applyGrayscale(QImage img, double mix);
	static QImage generateMaterialPresetTexture(const QString &presetId, int size);

	// Layer UI helpers
	static QString opTypeToDisplayName(laserapp::LayerOperationType t);
	static QString engraveModeToDisplayName(laserapp::EngraveMode m);

	// 3D preview operations
	static laserapp::TriangleMesh buildExtrudedWorkpieceMesh(const QPainterPath &shapePath, const QRectF &fallbackRect, double thickness);
	bool setWorkpieceFromSelection(const QVector<int> &indices);
	void updateMain3DViewFrom2D();

	// Material profile operations
	static QString materialSetKindKey(EasySetOpKind kind);
	static bool materialSetLookup(const ProfilesManager::MaterialProfile &m, EasySetOpKind kind, double *outSpeedMmPerMin, int *outPowerPercent);
	static QJsonObject buildMaterialSetFromDocLayers(const laserapp::SvgDocument &doc);
	void applyMachineProfileToCurrentSettings(const QString &profileName);
	laserapp::SvgDocument makeQuickStartTestCardDoc() const;
	void applyMaterialProfileToAllLayers(laserapp::SvgDocument &doc, const ProfilesManager::MaterialProfile &mat) const;
	int autoAssignLayerOpsFromShapes(laserapp::SvgDocument &doc, QStringList *outNotes, QStringList *outWarnings) const;
	void applyDarkThemeToWizard(QWizard &wiz) const;
	void showQuickStartWizard();

	// Image tracing
	void traceSelectedImageBitmapQuick();
	void traceSelectedImage();
	void traceSelectedImageAlphaOutline();

	// Path offset and tabs
	void offsetSelection();
	void addTabsToSelection();

	// Shape generation
	void addPolygon();

	// Generator UI helpers
	QColor generatorAccent(int hueOffsetDeg = 0, double neutralMix = 0.15) const;
	QColor generatorNeutral(double mix = 0.5) const;
	QColor generatorBestInkOnWindow(std::initializer_list<QColor> options) const;
	QWidget *createSliderSpinBox(QDoubleSpinBox *spin, double min, double max, double initial);
	bool encodeBarcodeBits(int symbology, const QString &text, QString &outBits, QString &outHuman, QString &outError);
	static bool generateQrMatrix(const QString &text, QrEccLevel ecc, int minVersion, int maxVersion, bool boostEcl,
	                               QVector<QVector<bool>> &outMatrix, QVector<QVector<bool>> *outFunctionMask,
	                               int *outVersion, int *outMask, QString *outEccUsed, QString &outError);

	// Icon generation helpers
	static QIcon makeAlignIcon(AlignOp op, const QColor &accent, const QColor &stroke);
	static QIcon makeDistributeIcon(DistributeOp op, const QColor &accent, const QColor &stroke);
	static QIcon makeCenterIcon(CenterAxis axis, const QColor &accent, const QColor &stroke);
	static QIcon makeGroupIcon(bool ungroup, const QColor &accent, const QColor &stroke);
	static QPointF pivotPointForRect(const QRectF &r, PivotPoint p);
	static QIcon makeFlipIcon(bool horizontal, const QColor &accent, const QColor &stroke);
	static QIcon makeArrangeIcon(ArrangeOp op, const QColor &accent, const QColor &stroke);
	static QIcon makeBooleanIcon(BooleanOp op, const QColor &accent, const QColor &stroke);

	// Constants
	static constexpr int kGrblMaxReconnectAttempts = 5;
	static constexpr int kAutoSaveIntervalMs = 60000;

	// Private member variables
	Main3DContentMode main3dMode_ = Main3DContentMode::None;
	int varTextGlobalSerialNext_ = 1;

	// UI widgets - Core
	QTextEdit *editor_ = nullptr;
	QStackedWidget *centralStack_ = nullptr;
	SvgView *preview_ = nullptr;
	QWidget *canvasContainer_ = nullptr;
	QWidget *glMainContainer_ = nullptr;
	laserapp::Gl3DPreviewWindow *glMainWindow_ = nullptr;

	// UI widgets - 3D design canvas
	QWidget *designCanvas3dContainer_ = nullptr;      ///< Container for 3D design viewport
	laserapp::Canvas3dWidget *designCanvas3d_ = nullptr; ///< 3D design viewport widget
	QVector<laserapp::Canvas3dWidget*> design3dCanvasPool_; ///< Phase 2: pooled canvases for 3D tabs
	QVector<QSharedPointer<QUndoStack>> design3dUndoStackPool_; ///< Phase 2: per-tab-key 3D undo stacks
	int activeDesign3dCanvasSlot_ = -1;
	int nextDesign3dUndoSlot_ = 0;
	QWidget *design3dToolsCompartment_ = nullptr;      ///< Floating compartment wrapper for 3D tools
	laserapp::Design3dDock *design3dToolsDock_ = nullptr; ///< 3D tools panel content
	bool design3dSceneCompartmentOpen_ = false;        ///< Whether scene compartment is currently toggled open
	QWidget *design3dManufactureCompartment_ = nullptr; ///< Floating compartment for manufacturing actions
	laserapp::Design3dManufactureWidget *design3dManufactureWidget_ = nullptr; ///< Manufacture panel content
	QToolButton *workspaceMode2dButton_ = nullptr;      ///< Unified workspace mode button: Cutter/2D
	QToolButton *workspaceMode3dButton_ = nullptr;      ///< Unified workspace mode button: 3D Design
	QToolButton *workspaceModeManufactureButton_ = nullptr; ///< Unified workspace mode button: Manufacture
	UnifiedWorkspaceMode unifiedWorkspaceMode_ = UnifiedWorkspaceMode::Laser2D;
	UnifiedWorkspaceMode lastGatedWorkspaceMode_ = UnifiedWorkspaceMode::Laser2D;
	QTreeWidget *design3dObjectTree_ = nullptr;        ///< Object tree in tools dock
	std::optional<laserapp::Scene3dDocument> scene3dDoc_; ///< Current 3D scene (active 3D tab)
	QByteArray lastScene3dSnapshot_;                   ///< Baseline snapshot for 3D undo command creation
	bool scene3dUndoApplying_ = false;                 ///< Guards against recursive command capture during undo/redo
	int design3dNameCounter_ = 0;                      ///< Counter for naming objects

	// UI widgets - 3D controls
	QCheckBox *main3dShowMaterialCheck_ = nullptr;
	QCheckBox *main3dUseProfileCheck_ = nullptr;
	QCheckBox *main3dUseDocumentSizeCheck_ = nullptr;
	QDoubleSpinBox *main3dWorkpieceWidthSpin_ = nullptr;
	QDoubleSpinBox *main3dWorkpieceHeightSpin_ = nullptr;
	QPushButton *main3dBaseImageButton_ = nullptr;
	QPushButton *main3dClearBaseImageButton_ = nullptr;
	QPushButton *main3dImportPbrButton_ = nullptr;
	QImage main3dBaseImage_;
	QString main3dBaseImageName_;
	QCheckBox *main3dUseWorkpieceShapeCheck_ = nullptr;
	QPushButton *main3dUseSelectionButton_ = nullptr;
	QPushButton *main3dClearWorkpieceButton_ = nullptr;
	bool main3dHasWorkpieceShape_ = false;
	QRectF main3dWorkpieceRect_;
	QPainterPath main3dWorkpiecePath_;
	QComboBox *main3dMaterialTypeCombo_ = nullptr;
	QDoubleSpinBox *main3dThicknessSpin_ = nullptr;
	QCheckBox *main3dShowThicknessCheck_ = nullptr;
	QSlider *main3dBurnSlider_ = nullptr;
	QPushButton *main3dRefreshButton_ = nullptr;
	QPushButton *main3dResetViewButton_ = nullptr;
	QCheckBox *main3dShowGcodePreviewCheck_ = nullptr;
	QVector<CustomMaterialEntry> customMaterials_;

	// Project tabs
	QTabBar *projectTabsBar_ = nullptr;
	QVector<ProjectTabState> projectTabs_;
	int currentTabIndex_ = -1;
	int lastLaser2dTabIndex_ = -1;
	int lastDesign3dTabIndex_ = -1;
	int liveLaser2dTabIndex_ = -1;
	int liveDesign3dTabIndex_ = -1;
	int untitledCounter_ = 0;
	bool switchingTabs_ = false;

	// Document state
	QString currentPath_;
	bool dirty_ = false;
	bool promptFitOnNextPreview_ = false;
	bool fitSelectionOnNextStructuredShow_ = false;

	// Framing mode state
	bool framingModeActive_ = false;
	int framingModeCount_ = 0;

	// Actions - File
	QAction *openAction_ = nullptr;
	QAction *openGcodeProcessAction_ = nullptr;
	QAction *newAction_ = nullptr;
	QAction *newFromTemplateAction_ = nullptr;
	QAction *importIntoLayerAction_ = nullptr;
	QAction *importImageIntoLayerAction_ = nullptr;
	QAction *saveAction_ = nullptr;
	QAction *saveAsAction_ = nullptr;
	QAction *saveCloudProjectAction_ = nullptr;
	QAction *openCloudProjectAction_ = nullptr;
	QAction *renameCloudProjectAction_ = nullptr;
	QAction *duplicateCloudProjectAction_ = nullptr;
	QAction *deleteCloudProjectAction_ = nullptr;
	QAction *exportSvgAction_ = nullptr;
	QAction *exportSelectionToSvgAction_ = nullptr;
	QAction *exportSvgTextOutlinedAction_ = nullptr;
	QAction *exportDspInterchangeAction_ = nullptr;
	QAction *uploadDspAction_ = nullptr;
	QAction *exportGcodeAction_ = nullptr;
	QAction *exportBatchGcodeCsvAction_ = nullptr;
	QAction *exportListingPackAction_ = nullptr;
	QAction *orderCuttingAction_ = nullptr;
	QAction *processJobAction_ = nullptr;
	QAction *runQfdAnalysisAction_ = nullptr;
	QAction *printDesignAction_ = nullptr;
	QAction *printPreviewDesignAction_ = nullptr;
	QAction *exitAction_ = nullptr;
	QAction *keyboardShortcutsAction_ = nullptr;
	QAction *runScriptAction_ = nullptr;
	QAction *frameXtoolWifiAction_ = nullptr;
	QAction *emergencyStopAction_ = nullptr;    // Escape (global E-Stop)
	QAction *frameSelectionAction_ = nullptr;  // F7
	QAction *frameAllAction_ = nullptr;        // F8
	QAction *frameOutlineAction_ = nullptr;    // F9

	QAction *selectMachineAction_ = nullptr;
	QAction *manageMachinesAction_ = nullptr;
	QAction *firmwareUpdateAction_ = nullptr;
	QAction *quickStartAction_ = nullptr;
	QAction *print3dAction_ = nullptr;
	QMenu *recentFilesMenu_ = nullptr;

	// Actions - Edit
	QAction *arrayCopyAction_ = nullptr;
	QAction *zoomInAction_ = nullptr;
	QAction *zoomOutAction_ = nullptr;
	QAction *zoomResetAction_ = nullptr;
	QAction *zoomFitAction_ = nullptr;
	QAction *toggle3dViewAction_ = nullptr;
	QAction *undoAction_ = nullptr;
	QAction *redoAction_ = nullptr;
	QAction *undoHistoryAction_ = nullptr;
	QAction *copyAction_ = nullptr;
	QAction *pasteAction_ = nullptr;
	QAction *pasteInPlaceAction_ = nullptr;
	QAction *selectAllAction_ = nullptr;
	QAction *groupAction_ = nullptr;
	QAction *ungroupAction_ = nullptr;
	QAction *deleteSelectionAction_ = nullptr;

	// Actions - Arrange
	QAction *bringForwardAction_ = nullptr;
	QAction *sendBackwardAction_ = nullptr;
	QAction *bringToFrontAction_ = nullptr;
	QAction *sendToBackAction_ = nullptr;
	QAction *moveSelectionUpLayerAction_ = nullptr;
	QAction *moveSelectionDownLayerAction_ = nullptr;
	QAction *moveSelectionNewLayerAction_ = nullptr;
	QAction *maskSelectionAction_ = nullptr;

	// Actions - Image
	QAction *traceImageAction_ = nullptr;
	QAction *alphaOutlineAction_ = nullptr;
	QAction *maskImageWithSelectionAction_ = nullptr;
	QAction *maskImageWithSelectionEvenOddAction_ = nullptr;
	QAction *clearImageMaskAction_ = nullptr;
	QAction *aiRemoveBackgroundAction_ = nullptr;
	QAction *aiUpscaleImage2xAction_ = nullptr;

	// Actions - Path
	QAction *offsetSelectionAction_ = nullptr;
	QAction *addPolygonAction_ = nullptr;
	QAction *addTabsAction_ = nullptr;

	// Actions - Generate
	QAction *generateGearAction_ = nullptr;
	QAction *generateGearPairAction_ = nullptr;
	QAction *generateRackPinionAction_ = nullptr;
	QAction *generateInternalGearPinionAction_ = nullptr;
	QAction *generateGearPairSolveAction_ = nullptr;
	QAction *generatePlanetaryGearAction_ = nullptr;
	QAction *showGearAnimatorAction_ = nullptr;
	QAction *generateHelicalGearPairAction_ = nullptr;
	QAction *generateBevelGearsAction_ = nullptr;
	QAction *generateWormGearsAction_ = nullptr;
	QAction *generateGearTrainSolverAction_ = nullptr;
	QAction *generateBearingAction_ = nullptr;
	QAction *generateShaftAction_ = nullptr;
	QAction *generateMountingPlateAction_ = nullptr;
	QAction *generateBoxAction_ = nullptr;
	QAction *generateCardboardBoxAction_ = nullptr;
	QAction *generateMapSignAction_ = nullptr;
	QAction *generateOrnamentAction_ = nullptr;
	QAction *generateKerfTestAction_ = nullptr;
	QAction *generate3dSlicesAction_ = nullptr;
	QAction *photogrammetryAction_   = nullptr;
	QAction *ssleLaserAction_ = nullptr;
	QAction *generateQrCodeAction_ = nullptr;
	QAction *generateBarcodeAction_ = nullptr;
	QAction *generateDataMatrixAction_ = nullptr;
	QAction *generateAztecAction_ = nullptr;
	QAction *generateMicroQrAction_ = nullptr;
	QAction *generatePuzzleAction_ = nullptr;
	QAction *generateMaterialTestAction_ = nullptr;
	QAction *generateLivingHingeAction_ = nullptr;
	QAction *generateSpirographAction_ = nullptr;
	QAction *generateHoneycombAction_ = nullptr;
	QAction *generateWaveLatticeAction_ = nullptr;
	QAction *generateVoronoiAction_ = nullptr;
	QAction *generateCelticKnotAction_ = nullptr;
	QAction *generateCoasterAction_ = nullptr;
	QAction *generateRulerScaleAction_ = nullptr;
	QAction *generateMazeAction_ = nullptr;
	QAction *generateFractalAction_ = nullptr;
	QAction *generateMandalaAction_ = nullptr;
	QAction *generateLayeredWallArtAction_ = nullptr;
	QAction *generateMandalaSilhouetteAction_ = nullptr;
	QAction *generateStencilTextAction_ = nullptr;
	QAction *generateDovetailJointAction_ = nullptr;
	QAction *generateSlotTabJointAction_ = nullptr;
	QAction *generatePhoneStandAction_ = nullptr;
	QAction *generateDividerTrayAction_ = nullptr;
	QAction *generateHingedLidBoxAction_ = nullptr;
	QAction *generateSlidingLidBoxAction_ = nullptr;
	QAction *generateElectronicsEnclosureAction_ = nullptr;
	QAction *generateShelfAction_ = nullptr;
	QAction *generateNameplateAction_ = nullptr;
	QAction *generatePictureFrameAction_ = nullptr;
	QAction *generateEaselAction_ = nullptr;
	QAction *generateLaptopStandAction_ = nullptr;
	QAction *generateClockFaceAction_ = nullptr;
	QAction *generateLampBoxAction_ = nullptr;
	QAction *generatePegboardAction_ = nullptr;
	QAction *generateStorageBinAction_ = nullptr;
	QAction *generateConsolePanelAction_ = nullptr;
	QAction *generateSpoolAction_ = nullptr;
	QAction *generateWallHookAction_ = nullptr;
	QAction *generateCamProfileAction_ = nullptr;
	QAction *generateFlexureSpringAction_ = nullptr;
	QAction *generateCrossLapJointAction_ = nullptr;
	QAction *generateGridfinityAction_ = nullptr;
	QAction *generateDiceTowerAction_ = nullptr;
	QAction *generatePulleyAction_ = nullptr;
	QAction *generateSquiggleCamAction_ = nullptr;
	QAction *generateSoundwaveAction_ = nullptr;
	QAction *generateSnowflakeAction_ = nullptr;
	QAction *generateInterlockingBaubleAction_ = nullptr;
	QAction *generateShadowBoxOrnamentAction_ = nullptr;
	QAction *generateNameOrnamentAction_ = nullptr;
	QAction *generateGeometricStarAction_ = nullptr;
	QAction *generateChristmasTree3dAction_ = nullptr;
	QAction *generateArticulatedFigureAction_ = nullptr;
	QAction *generateWreathAction_ = nullptr;
	QAction *generateNestingOrnamentAction_ = nullptr;
	QAction *generateGeodesicOrnamentAction_ = nullptr;

	// Jewelry & Wearables
	QAction *generateEarringAction_ = nullptr;
	QAction *generatePendantAction_ = nullptr;
	QAction *generateRingAction_ = nullptr;
	QAction *generateBraceletAction_ = nullptr;
	QAction *generateBroochAction_ = nullptr;
	QAction *generateHairCombAction_ = nullptr;
	QAction *generateCharmSetAction_ = nullptr;
	QAction *generateTiaraAction_ = nullptr;
	QAction *generateBoloTieAction_ = nullptr;
	QAction *generateCollarNecklaceAction_ = nullptr;

	// Lighting & Lamps
	QAction *generateLampshadeAction_ = nullptr;
	QAction *generateTeaLightAction_ = nullptr;
	QAction *generateLanternAction_ = nullptr;
	QAction *generateLightBoxAction_ = nullptr;
	QAction *generateNightLightAction_ = nullptr;
	QAction *generateChandelierAction_ = nullptr;
	QAction *generateCandleWrapAction_ = nullptr;

	// Games & Educational
	QAction *generateChessSetAction_ = nullptr;
	QAction *generateTangramAction_ = nullptr;
	QAction *generateTicTacToeAction_ = nullptr;
	QAction *generateCardBoxAction_ = nullptr;
	QAction *generateFidgetSpinnerAction_ = nullptr;
	QAction *generateMathTilesAction_ = nullptr;
	QAction *generateBoardGameAction_ = nullptr;

	QAction *generatePcbPrototypeAction_ = nullptr;
	QAction *createBlueprintAction_ = nullptr;
#ifdef LASERAPP_USE_QT_QML
	QAction *jsGeneratorAction_ = nullptr;
	void onJsGenerator();
#endif
	QAction *toggleRuidaEmulatorAction_ = nullptr;

	// Actions - Tools
	QAction *rotarySetupWizardAction_ = nullptr;
	QAction *grblSettingsViewerAction_ = nullptr;
	QAction *unitsMmAction_ = nullptr;
	QAction *unitsInAction_ = nullptr;
	QAction *textOnPathAction_ = nullptr;
	QAction *textToOutlineAction_ = nullptr;
	QAction *variableTextAction_ = nullptr;
	QAction *dataMergeCsvAction_ = nullptr;
	QAction *weldJoinAction_ = nullptr;
	QAction *weldUnionCloseGapsAction_ = nullptr;
	QAction *weldMergeOverlapsAction_ = nullptr;
	QAction *weldCloseOpenPathsAction_ = nullptr;

	// Actions - View
	QAction *snapAction_ = nullptr;
	QAction *snapToObjectsAction_ = nullptr;
	QAction *useCairoRendererAction_ = nullptr;
	QAction *snapDistanceAction_ = nullptr;
	QAction *snapDiagnosticsAction_ = nullptr;
	QAction *showGridAction_ = nullptr;
	QAction *showRulersAction_ = nullptr;
	QAction *showGuidesAction_ = nullptr;
	QAction *clearGuidesAction_ = nullptr;
	QAction *showKerfPreviewAction_ = nullptr;
	QAction *showPathOrderAction_ = nullptr;
	QAction *lighterCanvasAction_ = nullptr;
	QAction *showExternalPreviewsAction_ = nullptr;
	QAction *clearExternalPreviewsAction_ = nullptr;
	QAction *gridSettingsAction_ = nullptr;
	QAction *toggleCrossTabViewerPaneAction_ = nullptr;
	QAction *preferencesAction_ = nullptr;
	QAction *aboutAction_ = nullptr;
	QAction *resetPanelsLayoutAction_ = nullptr;
	QAction *resetCanvasCompartmentsAction_ = nullptr;

	// Actions - Window toggles
	QAction *toggleToolsBarAction_ = nullptr;
	QAction *toggleLayersDockAction_ = nullptr;
	QAction *toggleOperationsDockAction_ = nullptr;
	QAction *toggleMaterialsDockAction_ = nullptr;
	QAction *togglePropertiesDockAction_ = nullptr;
	QAction *toggleGrblConnectionDockAction_ = nullptr;
	QAction *toggleGrblMovementDockAction_ = nullptr;
	QAction *toggleGrblQueueDockAction_ = nullptr;
	QAction *toggleGrblConsoleDockAction_ = nullptr;

	QAction *toggleCameraDockAction_ = nullptr;
	QAction *toggle3dControlsDockAction_ = nullptr;
	QAction *toggleMaterialPreviewDockAction_ = nullptr;
	QAction *toggleSchematicDockAction_ = nullptr;
	QAction *toggleShapeLibraryDockAction_ = nullptr;
	QAction *toggleAssetLibraryDockAction_ = nullptr;
	QAction *toggleAuxiliaryDockAction_ = nullptr;

	QDockWidget *shapeLibraryDock_ = nullptr;
	QDockWidget *assetLibraryDock_ = nullptr;
	laserapp::AssetLibraryPanel *assetLibraryPanel_ = nullptr;
	laserapp::CloudLibraryClient *cloudLibraryClient_ = nullptr;
	laserapp::BuiltinAssetBrowser *builtinAssetBrowser_ = nullptr;
	QAction *showStartScreenAction_ = nullptr;
	QAction *openExamplesFolderAction_ = nullptr;
	QAction *defaultNewDocOnStartupAction_ = nullptr;

	// Actions - Boolean operations
	QAction *boolUnionAction_ = nullptr;
	QAction *boolSubtractAction_ = nullptr;
	QAction *boolIntersectAction_ = nullptr;
	QAction *cropToShapeAction_ = nullptr;

	// Actions - Center operations
	QAction *centerXAction_ = nullptr;
	QAction *centerYAction_ = nullptr;
	QAction *centerBothAction_ = nullptr;

	// Actions - Layer operations
	QAction *layerUpAction_ = nullptr;
	QAction *layerDownAction_ = nullptr;
	QAction *layerNewAction_ = nullptr;
	QAction *layerMaskAction_ = nullptr;

	// Actions - Array and arrange
	QAction *arrayAction_ = nullptr;
	QAction *autoArrangeAction_ = nullptr;
	QAction *releasePathAction_ = nullptr;
	QAction *breakApartPathAction_ = nullptr;
	QAction *reversePathAction_ = nullptr;
	QAction *joinPathsAction_ = nullptr;

	// Actions - Align
	QAction *alignLeftAction_ = nullptr;
	QAction *alignHCenterAction_ = nullptr;
	QAction *alignRightAction_ = nullptr;
	QAction *alignTopAction_ = nullptr;
	QAction *alignVCenterAction_ = nullptr;
	QAction *alignBottomAction_ = nullptr;

	// Actions - Distribute
	QAction *distributeHCentersAction_ = nullptr;
	QAction *distributeVCentersAction_ = nullptr;
	QAction *distributeHGapsAction_ = nullptr;
	QAction *distributeVGapsAction_ = nullptr;
	QAction *distributeHGapsAllAction_ = nullptr;
	QAction *distributeVGapsAllAction_ = nullptr;

	// Actions - Transform
	QAction *resizeSelectionAction_ = nullptr;
	QAction *resizeDocumentAction_ = nullptr;
	QAction *rotateSelectionAction_ = nullptr;
	QAction *rotate90CwAction_ = nullptr;
	QAction *rotate90CcwAction_ = nullptr;
	QAction *flipHorizontalAction_ = nullptr;
	QAction *flipVerticalAction_ = nullptr;

	// Actions - Tools
	QAction *toolSelectAction_ = nullptr;
	QAction *toolEditNodesAction_ = nullptr;
	QAction *toolCropAction_ = nullptr;
	QAction *toolMeasureAction_ = nullptr;
	QAction *toolRectAction_ = nullptr;
	QAction *toolCircleAction_ = nullptr;
	QAction *toolLineAction_ = nullptr;
	QAction *toolPencilAction_ = nullptr;
	QAction *toolBezierPenAction_ = nullptr;
	QAction *toolTextAction_ = nullptr;
	QAction *toolOffsetAction_ = nullptr;
	QAction *toolTraceAction_ = nullptr;
	QAction *toolImageToolsAction_ = nullptr;

	// Frameless window drag state (desktop only)
	bool framelessDragging_ = false;
	QPoint framelessDragStartPos_;

	// Toolbars
	QToolBar *mainToolbar_ = nullptr;
	QToolBar *machineToolbar_ = nullptr;
	ThemedOverlayWidget *projectTabsOverlay_ = nullptr;
	QToolButton *workspaceOverlay2dButton_ = nullptr;
	QToolButton *workspaceOverlay3dButton_ = nullptr;
	QToolButton *workspaceOverlayManufactureButton_ = nullptr;
	QToolBar *editToolbar_ = nullptr;
	QToolBar *viewToolbar_ = nullptr;
	QToolButton *materialProfileButton_ = nullptr;
	QToolButton *machineProfileButton_ = nullptr;
	QToolBar *leftToolsBar_ = nullptr;
	ToolPaletteWidget *toolPalette_ = nullptr;
	QTimer *windowGeometryWatchdogTimer_ = nullptr;
	QVector<QMetaObject::Connection> screenGeometryWatchConnections_;
	bool windowGeometryWatchdogInstalled_ = false;

	// Status labels
	QLabel *machineStatusLabel_ = nullptr;
	QLabel *materialLibraryStatusLabel_ = nullptr;
	QLabel *rasterToolsStatusLabel_ = nullptr;
	QLabel *cameraStatusChip_ = nullptr;

	// Tool compartment system
	ThemedOverlayWidget *leftToolCompartmentContainer_ = nullptr;
	QStackedWidget *leftToolCompartmentStack_ = nullptr;
	QWidget *defaultCompartment_ = nullptr;
	QWidget *rasterCompartment_ = nullptr;
	QPropertyAnimation *compartmentSlideAnim_ = nullptr;
	int currentCompartmentIndex_ = 0;
	QVector<CompartmentToolBtn> compartmentToolButtons_;
	QLabel *compartmentOutputPill_ = nullptr;
	bool compartmentOutputState_ = true;
	QStackedLayout *toolGroupStack_ = nullptr;
	QWidget *mainToolsGroup_ = nullptr;
	QWidget *shapeToolsGroup_ = nullptr;
	QWidget *imageToolsGroup_ = nullptr;

	// Tool buttons
	QToolButton *boolUnionBtn_ = nullptr;
	QToolButton *boolSubtractBtn_ = nullptr;
	QToolButton *boolIntersectBtn_ = nullptr;
	QToolButton *reversePathBtn_ = nullptr;
	QToolButton *releasePathBtn_ = nullptr;
	QToolButton *rasterSettingsBtn_ = nullptr;
	QToolButton *cropBtn_ = nullptr;
	QToolButton *traceBtn_ = nullptr;
	QToolButton *maskBtn_ = nullptr;
	QToolButton *aiToolsBtn_ = nullptr;
	QToolButton *snapToggleBtn_ = nullptr;
	QToolButton *gridToggleBtn_ = nullptr;
	QToolButton *bgToggleBtn_ = nullptr;
	QToolButton *appThemeToggleBtn_ = nullptr;
	QToolButton *machineToggleBtn_ = nullptr;
	QToolButton *materialToggleBtn_ = nullptr;

	// Canvas compartment management
	CanvasCompartmentManager *compartmentManager_ = nullptr;
	AdvancedLayerPropertiesCompartment *advancedLayerPropertiesCompartment_ = nullptr;
	MachineManagerCompartment *machineManagerCompartment_ = nullptr;
	MachineLIbraryCompartment *machineLibraryCompartment_ = nullptr;
	DiscoveredMachinesCompartment *discoveredMachinesCompartment_ = nullptr;
	MachineEditorCompartment *machineEditorCompartment_ = nullptr;
	AiToolsCompartment *aiToolsCompartment_ = nullptr;
	RightRailCompartment *rightRailCompartment_ = nullptr;
	RightRailAiPanel *rightRailAiPanel_ = nullptr;
	GeneratorPanelWidget *generatorPanel_ = nullptr;
	BlueprintEditorOverlay *blueprintEditorOverlay_ = nullptr;
	MenuCompartment *menuCompartment_ = nullptr;
	QToolButton *menuHamburgerBtn_ = nullptr;
	class ScriptEditorDialog *scriptEditorDialog_ = nullptr;
	struct AutomaticPartAlignmentState {
		bool active = false;
		QString cameraSourceId;
		QString cameraDisplayName;
		QImage frame;
		QTransform imageToScene;
		QTransform jobTransform;
		QPainterPath detectedPartPath;
		QPainterPath sourceJobPath;
		QPainterPath alignedJobPath;
		QRectF alignedBounds;
		QPointF translationMm;
		double rotationDeg = 0.0;
		double confidence = 0.0;
		qint64 frameAgeMs = -1;
		qint64 registrationAgeMs = -1;
		bool reviewRequired = false;
		bool accepted = false;
		QString reviewReason;
		QString summary;
	};

	// Camera & sensor management
	laserapp::CameraManager *cameraManager_ = nullptr;
	AutomaticPartAlignmentState automaticPartAlignment_;
	laserapp::SensorManager *sensorManager_ = nullptr;

	// Height map & scanner
	laserapp::HeightMap *activeHeightMap_ = nullptr;
	laserapp::HeightMapScanner *heightMapScanner_ = nullptr;
	HeightMapCompartment *heightMapCompartment_ = nullptr;
	QAction *toggleHeightMapAction_ = nullptr;
	QAction *toggleMachineControlPanelAction_ = nullptr;
	QAction *toggleCamOperationsAction_ = nullptr;
	QAction *toggleMonitoringDashboardAction_ = nullptr;
	QAction *toggleRemoteMonitorAction_ = nullptr;
	QAction *toggleFleetDashboardAction_ = nullptr;
	QAction *toggleProductionAction_ = nullptr;
	QAction *toggleFleetJobRouterAction_ = nullptr;
	QAction *toggleAutomationAction_ = nullptr;
	QAction *toggleProbeAction_ = nullptr;
	QAction *toggleToolLibraryAction_ = nullptr;
	QAction *toggleWorkOffsetsAction_ = nullptr;

	// Selection toolbar
	QToolBar *selectionToolbar_ = nullptr;
	QCheckBox *selectionOutputCheck_ = nullptr;
	QDoubleSpinBox *selectionWidthSpin_ = nullptr;
	QDoubleSpinBox *selectionHeightSpin_ = nullptr;
	QCheckBox *selectionLockAspectCheck_ = nullptr;
	QToolButton *imageToolsButton_ = nullptr;
	bool syncingSelectionSizeUi_ = false;
	double selectionAspectRatio_ = 0.0;

	// Image properties toolbar
	QToolBar *imagePropsToolbar_ = nullptr;
	QComboBox *imagePropsToolbarMode_ = nullptr;
	QSpinBox *imagePropsToolbarBrightness_ = nullptr;
	QSpinBox *imagePropsToolbarContrast_ = nullptr;
	QSpinBox *imagePropsToolbarSharpen_ = nullptr;
	QSpinBox *imagePropsToolbarDpi_ = nullptr;
	QSpinBox *imagePropsToolbarLevels_ = nullptr;
	QCheckBox *imagePropsToolbarInvert_ = nullptr;
	QCheckBox *imagePropsToolbarBidir_ = nullptr;

	// Status labels
	QLabel *measureStatusLabel_ = nullptr;
	QLabel *editNodesStatusLabel_ = nullptr;
	QLabel *filletRadiusLabel_ = nullptr;
	QDoubleSpinBox *filletRadiusSpin_ = nullptr;
	QLabel *xtoolWifiStatusLabel_ = nullptr;

	// xTool Wi-Fi
	QNetworkAccessManager *xtoolWifiStatusNam_ = nullptr;
	QTimer *xtoolWifiStatusTimer_ = nullptr;
	QTimer *xtoolWifiHealthCheckTimer_ = nullptr;
	bool xtoolWifiStatusRequestInFlight_ = false;
	qint64 xtoolWifiLastProgressLine_ = -1;
	qint64 xtoolWifiLastProgressWorking_ = -1;
	double xtoolWifiLastProgressValue_ = -1.0;
	QElapsedTimer xtoolWifiProgressLastChange_;
	bool xtoolWifiStallProbeInFlight_ = false;
	bool xtoolWifiStallDialogShown_ = false;
	bool xtoolWifiConnected_ = false;
	int xtoolWifiConsecutivePollFailures_ = 0;
	// Set while an SD-card job (M23/M24) is playing. While true, position
	// polling and stall probes avoid sending commands to /cmd because some
	// xTool firmwares restart the file when /cmd is hit during playback.
	bool xtoolWifiJobActive_ = false;

	// Properties panels
	QDockWidget *transformDock_ = nullptr;
	QWidget *rasterSettingsDock_ = nullptr;
	QWidget *selectionOverlay_ = nullptr;
	QWidget *rasterOverridesOverlay_ = nullptr;

	// Text tool overlay
	QWidget *textToolOverlay_ = nullptr;
	QLineEdit *textToolEdit_ = nullptr;
	QFontComboBox *textToolFontBox_ = nullptr;
	QDoubleSpinBox *textToolSizeSpin_ = nullptr;
	QCheckBox *textToolBoldCheck_ = nullptr;
	QCheckBox *textToolItalicCheck_ = nullptr;
	QComboBox *textToolAlignCombo_ = nullptr;
	QDoubleSpinBox *textToolLetterSpacingSpin_ = nullptr;
	QDoubleSpinBox *textToolLineHeightSpin_ = nullptr;
	QCheckBox *textToolVerticalCheck_ = nullptr;
	QCheckBox *textToolWeldCheck_ = nullptr;
	QPointF textToolPlacementPos_;
	bool textToolActive_ = false;

	// Polygon tool overlay
	QWidget *polygonToolOverlay_ = nullptr;
	QSpinBox *polygonSidesSpin_ = nullptr;
	QDoubleSpinBox *polygonRadiusSpin_ = nullptr;
	QDoubleSpinBox *polygonRotationSpin_ = nullptr;
	bool polygonToolActive_ = false;

	// Generator overlay system
	GeneratorOverlay *activeGeneratorOverlay_ = nullptr;
	QHash<QString, GeneratorOverlay*> generatorOverlays_;
	GeneratorOverlay *createGeneratorOverlay(const QString &id);

	QLabel *selectionInfoLabel_ = nullptr;
	QCheckBox *outputEnabledCheck_ = nullptr;
	QWidget *objectPropsHeaderRow_ = nullptr;
	QWidget *objectSizePanel_ = nullptr;
	QToolButton *objectAdvancedToggle_ = nullptr;
	QWidget *objectAdvancedPanel_ = nullptr;

	// Raster quick settings
	QComboBox *rasterQuickModeCombo_ = nullptr;
	QSpinBox *rasterQuickDpiSpin_ = nullptr;
	QSpinBox *rasterQuickLevelsSpin_ = nullptr;
	QCheckBox *rasterQuickInvertCheck_ = nullptr;
	QCheckBox *rasterQuickBidirCheck_ = nullptr;
	QComboBox *rasterQuickScanStrategyCombo_ = nullptr;
	QDoubleSpinBox *rasterQuickSkipBlankGapSpin_ = nullptr;
	QWidget *rasterQuickModeBox_ = nullptr;
	QGroupBox *rasterQuickModeGroup_ = nullptr;
	QLabel *rasterQuickThresholdLabel_ = nullptr;
	QLabel *rasterQuickMinPowerLabel_ = nullptr;
	QLabel *rasterQuickHeightMapLabel_ = nullptr;
	QCheckBox *rasterQuickThresholdAutoCheck_ = nullptr;
	QSlider *rasterQuickThresholdSlider_ = nullptr;
	QSpinBox *rasterQuickThresholdSpin_ = nullptr;
	QSpinBox *rasterQuickMinPowerSpin_ = nullptr;
	QSpinBox *rasterQuickHeightMapStepsSpin_ = nullptr;

	// Operation panels
	QWidget *booleanPanel_ = nullptr;
	QToolButton *boolUnionButton_ = nullptr;
	QToolButton *boolSubtractButton_ = nullptr;
	QToolButton *boolIntersectButton_ = nullptr;

	QWidget *centerPanel_ = nullptr;
	QToolButton *centerXButton_ = nullptr;
	QToolButton *centerYButton_ = nullptr;
	QToolButton *centerBothButton_ = nullptr;

	QWidget *alignPanel_ = nullptr;
	QToolButton *alignLeftButton_ = nullptr;
	QToolButton *alignHCenterButton_ = nullptr;
	QToolButton *alignRightButton_ = nullptr;
	QToolButton *alignTopButton_ = nullptr;
	QToolButton *alignVCenterButton_ = nullptr;
	QToolButton *alignBottomButton_ = nullptr;

	QWidget *distributePanel_ = nullptr;
	QToolButton *distributeHCentersButton_ = nullptr;
	QToolButton *distributeVCentersButton_ = nullptr;
	QToolButton *distributeHGapsButton_ = nullptr;
	QToolButton *distributeVGapsButton_ = nullptr;
	QToolButton *distributeHGapsAllButton_ = nullptr;
	QToolButton *distributeVGapsAllButton_ = nullptr;

	QWidget *groupPanel_ = nullptr;
	QToolButton *groupButton_ = nullptr;
	QToolButton *ungroupButton_ = nullptr;

	QWidget *flipPanel_ = nullptr;
	QComboBox *flipModeCombo_ = nullptr;
	QComboBox *flipPivotCombo_ = nullptr;
	QToolButton *flipHButton_ = nullptr;
	QToolButton *flipVButton_ = nullptr;

	QWidget *tilePanel_ = nullptr;
	QToolButton *tileRepeatButton_ = nullptr;
	QToolButton *testGridButton_ = nullptr;

	QWidget *arrangePanel_ = nullptr;
	QToolButton *arrangeForwardButton_ = nullptr;
	QToolButton *arrangeBackwardButton_ = nullptr;
	QToolButton *arrangeToFrontButton_ = nullptr;
	QToolButton *arrangeToBackButton_ = nullptr;

	QWidget *layerStackPanel_ = nullptr;
	QToolButton *layerUpButton_ = nullptr;
	QToolButton *layerDownButton_ = nullptr;
	QToolButton *layerNewButton_ = nullptr;
	QToolButton *layerMaskButton_ = nullptr;

	QPushButton *traceSelectedImageButton_ = nullptr;

	// Raster override panels
	QWidget *rasterOverridesPanel_ = nullptr;
	QWidget *rasterOverridesBox_ = nullptr;
	QTabWidget *rasterOverridesTabs_ = nullptr;
	QWidget *rasterBasicTab_ = nullptr;
	QWidget *rasterAdjustTab_ = nullptr;
	QWidget *rasterAdvancedTab_ = nullptr;
	QWidget *rasterToolsTab_ = nullptr;
	QLabel *rasterSummaryModeLabel_ = nullptr;
	QLabel *rasterSummaryDpiLabel_ = nullptr;
	QLabel *rasterSummaryLevelsLabel_ = nullptr;
	QLabel *rasterSummaryInvertLabel_ = nullptr;
	QToolButton *rasterAdvancedToggle_ = nullptr;
	QWidget *rasterAdvancedPanel_ = nullptr;

	// Raster settings
	QComboBox *rasterModeCombo_ = nullptr;
	QComboBox *rasterBarModeCombo_ = nullptr;
	QComboBox *rasterDpiPresetCombo_ = nullptr;
	QSpinBox *rasterDpiSpin_ = nullptr;
	QSpinBox *rasterLevelsSpin_ = nullptr;
	QSpinBox *rasterMinPowerSpin_ = nullptr;
	QCheckBox *rasterInvertCheck_ = nullptr;
	QCheckBox *rasterThresholdEnabledCheck_ = nullptr;
	QCheckBox *rasterThresholdAutoCheck_ = nullptr;
	QSlider *rasterThresholdSlider_ = nullptr;
	QSpinBox *rasterThresholdSpin_ = nullptr;
	QCheckBox *rasterToneEnabledCheck_ = nullptr;
	QSpinBox *rasterToneBlackSpin_ = nullptr;
	QSpinBox *rasterToneWhiteSpin_ = nullptr;
	QDoubleSpinBox *rasterToneGammaSpin_ = nullptr;
	QCheckBox *rasterAutoLevelCheck_ = nullptr;
	QSpinBox *rasterContrastSpin_ = nullptr;
	QSlider *rasterContrastSlider_ = nullptr;
	QSpinBox *rasterBrightnessSpin_ = nullptr;
	QSlider *rasterBrightnessSlider_ = nullptr;
	QSpinBox *rasterSharpenSpin_ = nullptr;
	QSlider *rasterSharpenSlider_ = nullptr;
	QSpinBox *rasterDespeckleSpin_ = nullptr;
	QCheckBox *rasterBidirCheck_ = nullptr;
	QComboBox *rasterScanStrategyCombo_ = nullptr;
	QDoubleSpinBox *rasterSkipBlankGapSpin_ = nullptr;
	QPushButton *rasterResetButton_ = nullptr;
	QGroupBox *rasterAdvancedGroup_ = nullptr;

	// Image crop
	QComboBox *imageCropCombo_ = nullptr;
	QToolButton *applyCropButton_ = nullptr;

	// Hue band
	QWidget *hueBandPanel_ = nullptr;
	QCheckBox *hueBandEnabledCheck_ = nullptr;
	QSlider *hueStartSlider_ = nullptr;
	QSpinBox *hueStartSpin_ = nullptr;
	QSlider *hueEndSlider_ = nullptr;
	QSpinBox *hueEndSpin_ = nullptr;
	QSlider *hueOverlapSlider_ = nullptr;
	QSpinBox *hueOverlapSpin_ = nullptr;
	QSlider *hueNeutralAlphaSlider_ = nullptr;
	QSpinBox *hueNeutralAlphaSpin_ = nullptr;
	QSpinBox *hueSplitLayersSpin_ = nullptr;
	QComboBox *hueSplitModeCombo_ = nullptr;
	QPushButton *hueSplitApplyButton_ = nullptr;

	bool showPropertiesPanel_ = true;
	QDoubleSpinBox *selXSpin_ = nullptr;
	QDoubleSpinBox *selYSpin_ = nullptr;
	QDoubleSpinBox *selWidthSpin_ = nullptr;
	QDoubleSpinBox *selHeightSpin_ = nullptr;
	QDoubleSpinBox *selRotationSpin_ = nullptr;
	QCheckBox *lockAspectCheck_ = nullptr;
	QToolButton *lockAspectRatioBtn_ = nullptr;

	bool syncingTransformUi_ = false;
	bool syncingRasterUi_ = false;
	bool syncingHueUi_ = false;
	bool syncingCropUi_ = false;

	QVector<int> lastSelectionIndices_;
	QRectF lastSelectionBounds_;

	// Layers dock
	QWidget *layersDock_ = nullptr;

	QListWidget *layersList_ = nullptr;
	ReorderableOperationsTable *layersTable_ = nullptr;
	QAbstractButton *addLayerButton_ = nullptr;
	QAbstractButton *deleteLayerButton_ = nullptr;
	QAbstractButton *moveToLayerButton_ = nullptr;
	QAbstractButton *moveToNextLayerButton_ = nullptr;
	QAbstractButton *smooshLayersButton_ = nullptr;
	int activeLayerIndex_ = 0;
	int layerPropsCompartmentLayerIndex_ = -1;
	bool layerPropsCompartmentVisible_ = false;

	// Operations dock
	QDockWidget *operationsDock_ = nullptr;
	QTableWidget *operationsTable_ = nullptr;

	// Layer basic properties
	QLineEdit *layerBasicNameEdit_ = nullptr;
	QComboBox *layerBasicTypeCombo_ = nullptr;
	QComboBox *layerBasicModeCombo_ = nullptr;
	QDoubleSpinBox *layerBasicSpeedSpin_ = nullptr;
	QDoubleSpinBox *layerBasicPowerSpin_ = nullptr;
	QSpinBox *layerBasicPassesSpin_ = nullptr;

	// Layer advanced properties
	QDoubleSpinBox *layerAdvancedIntervalSpin_ = nullptr;
	QDoubleSpinBox *layerAdvancedLeadInSpin_ = nullptr;
	QDoubleSpinBox *layerAdvancedLeadOutSpin_ = nullptr;
	QDoubleSpinBox *layerAdvancedDashOnSpin_ = nullptr;
	QDoubleSpinBox *layerAdvancedDashOffSpin_ = nullptr;
	QDoubleSpinBox *layerAdvancedPassOffsetSpin_ = nullptr;
	QDoubleSpinBox *layerAdvancedZOffsetSpin_ = nullptr;
	QSpinBox *layerAdvancedMinPowerSpin_ = nullptr;
	QSpinBox *layerAdvancedMaxPowerSpin_ = nullptr;
	QCheckBox *layerAdvancedGradientCheck_ = nullptr;
	QSpinBox *layerAdvancedGradientStartSpin_ = nullptr;
	QSpinBox *layerAdvancedGradientEndSpin_ = nullptr;
	QDoubleSpinBox *layerAdvancedCornerRampSpin_ = nullptr;
	QSpinBox *layerAdvancedCornerPowerSpin_ = nullptr;
	QDoubleSpinBox *layerAdvancedCornerFeedSpin_ = nullptr;

	// Layer properties panel
	QLabel *layerPropsInfoLabel_ = nullptr;
	QCheckBox *layerPropsVisibleCheck_ = nullptr;
	QCheckBox *layerPropsLockedCheck_ = nullptr;
	QLabel *layerPropsActiveBadge_ = nullptr;
	QWidget *layerPropsHeaderRow_ = nullptr;
	QWidget *layerPropsBasicPanel_ = nullptr;
	QWidget *layerPropsAdvancedPanel_ = nullptr;
	QToolButton *layerPropsAdvancedToggle_ = nullptr;
	bool layerPropsVisible_ = false;
	bool keepLayerPropsOnSelectionChange_ = false;

	// Layer palette
	QLabel *layerPaletteHintLabel_ = nullptr;
	QLabel *layerPaletteCountLabel_ = nullptr;
	QLabel *layerPaletteLegendLabel_ = nullptr;
	QHash<QObject*, int> layerSwatchHoverMap_;
	QHash<QObject*, QTimer*> layerSwatchLongPressTimers_;
	QSet<QObject*> layerSwatchLongPressTriggered_;
	int layerSwatchDragIndex_ = -1;
	QPoint layerSwatchDragStartPos_;
	bool layerSwatchDragging_ = false;
	QLabel *layerSwatchDragHint_ = nullptr;
	QWidget *layerSwatchDropIndicator_ = nullptr;
	int hoverPreviewLayerIndex_ = -1;
	int lastActiveLayerIndex_ = -1;
	laserapp::LayerOperationType defaultLayerOpType_;
	laserapp::EngraveMode defaultLayerEngraveMode_;
	bool layerHoverPreviewEnabled_ = true;
	bool layerPaletteCompactMode_ = false;
	bool syncingOperationsUi_ = false;
	bool syncingLayerBasicUi_ = false;

	// Materials library
	MaterialsLibraryCompartment *materialsLibraryCompartment_ = nullptr;
	QDockWidget *materialsDock_ = nullptr;
	QListWidget *materialsList_ = nullptr;
	QLineEdit *materialsSearchEdit_ = nullptr;
	QComboBox *materialsCategoryCombo_ = nullptr;
	QToolButton *materialsClearFilterButton_ = nullptr;
	QAbstractButton *addMaterialButton_ = nullptr;
	QAbstractButton *editMaterialButton_ = nullptr;
	QAbstractButton *deleteMaterialButton_ = nullptr;
	QAbstractButton *importEasySetButton_ = nullptr;
	QAbstractButton *applyMaterialButton_ = nullptr;
	QAbstractButton *applyMaterialToAllLayersButton_ = nullptr;
	QAbstractButton *autoMapAndApplyMaterialButton_ = nullptr;
	QAbstractButton *autoMapSettingsButton_ = nullptr;
	QToolBar *layerPaletteBar_ = nullptr;
	ThemedOverlayWidget *layerPaletteOverlay_ = nullptr;
	QActionGroup *layerPaletteGroup_ = nullptr;
	QVector<QAction *> layerPaletteActions_;
	QAction *layerPaletteSpacerAction_ = nullptr;
	QWidget *materialsPanelWidget_ = nullptr;
	bool syncingLayerPaletteUi_ = false;

	// GRBL docks
	QDockWidget *grblConnectionDock_ = nullptr;
	QDockWidget *grblMovementDock_ = nullptr;
	QDockWidget *grblQueueDock_ = nullptr;
	QDockWidget *grblConsoleDock_ = nullptr;

	QWidget *cameraDock_ = nullptr;
	CameraDockWidget *cameraDockWidget_ = nullptr;
	QDockWidget *main3dControlsDock_ = nullptr;
	QDockWidget *materialPreviewDock_ = nullptr;
	QDockWidget *aiToolsDock_ = nullptr;
	QDockWidget *qfdReportsDock_ = nullptr;
	QDockWidget *crossTabViewerDock_ = nullptr;
	QComboBox *crossTabViewerPrimaryCombo_ = nullptr;
	QComboBox *crossTabViewerSecondaryCombo_ = nullptr;
	QLabel *crossTabViewerHintLabel_ = nullptr;
	QWidget *crossTabViewerRenderHost_ = nullptr;
	SvgView *crossTabViewer2dView_ = nullptr;
	laserapp::Canvas3dWidget *crossTabViewer3dView_ = nullptr;
	std::optional<laserapp::Scene3dDocument> crossTabViewerScene3dDoc_;
	QSplitter *centralWorkspaceSplitter_ = nullptr;
	QWidget *centralWorkspaceCompanionPane_ = nullptr;
	SvgView *centralWorkspaceCompanion2dView_ = nullptr;
	laserapp::Canvas3dWidget *centralWorkspaceCompanion3dView_ = nullptr;
	std::optional<laserapp::Scene3dDocument> centralWorkspaceCompanionScene3dDoc_;
	double centralWorkspaceCompanionRatio_ = 0.32;
	int crossTabViewer3dSourceTabIndex_ = -1;
	int centralWorkspaceCompanion3dSourceTabIndex_ = -1;

	// Transport system
	QDockWidget *transportDock_ = nullptr;

	// Assembly / Collaboration / PCB advanced
	QDockWidget *assemblyDock_ = nullptr;
	QDockWidget *collaborationDock_ = nullptr;
	QDockWidget *pcbAdvancedDock_ = nullptr;
	QDockWidget *schematicDock_ = nullptr;
	laserapp::CollaborationEngine *collaborationEngine_ = nullptr;
	laserapp::AssemblyDocument *activeAssemblyDoc_ = nullptr;
	laserapp::ParametricFeatureEngine *parametricEngine_ = nullptr;
	laserapp::SchematicModel *schematicModel_ = nullptr;
	laserapp::SchematicCanvas *schematicCanvas_ = nullptr;
	laserapp::PcbLayoutCanvas *pcbLayoutCanvas_ = nullptr;
	laserapp::PcbBoard *livePcbBoard_ = nullptr;
	laserapp::GlobalParameterTable *globalParams_ = nullptr;
	laserapp::DesignConfigurationManager *configManager_ = nullptr;
	laserapp::DesignTemplateLibrary *templateLibrary_ = nullptr;
	laserapp::SnapEngine *snapEngine_ = nullptr;
	laserapp::OfflineSyncManager *offlineSyncManager_ = nullptr;
	laserapp::MotionStudy *motionStudy_ = nullptr;

	// 2D advanced ops actions
	QAction *filletAction_ = nullptr;
	QAction *chamferAction_ = nullptr;
	QAction *offsetAction_ = nullptr;
	QAction *trimAction_ = nullptr;
	QAction *extendAction_ = nullptr;

	// Auxiliary I/O
	AuxiliaryCompartment *auxiliaryCompartment_ = nullptr;
	laserapp::AuxiliaryManager *auxiliaryManager_ = nullptr;

	// Phase 6-9 compartments
	laserapp::MachineControlCompartment *machineControlCompartment_ = nullptr;
	laserapp::CamCompartment *camCompartment_ = nullptr;
	laserapp::MonitoringDashboard *monitoringDashboard_ = nullptr;
	laserapp::RemoteMonitorCompartment *remoteMonitorCompartment_ = nullptr;
	laserapp::RemoteMonitorServer *remoteMonitorServer_ = nullptr;
	QString activeMonitorJobId_;

	// Fleet management
	laserapp::FleetManager *fleetManager_ = nullptr;
	laserapp::FleetDashboardCompartment *fleetDashboardCompartment_ = nullptr;
	laserapp::ProductionCompartment *productionCompartment_ = nullptr;
	laserapp::ProductionManager *productionManager_ = nullptr;
	laserapp::BarcodeScanner *barcodeScanner_ = nullptr;
	laserapp::FleetJobRouter *fleetJobRouter_ = nullptr;
	laserapp::FleetJobRouterCompartment *fleetJobRouterCompartment_ = nullptr;
	laserapp::AutomationPipeline *automationPipeline_ = nullptr;
	laserapp::AutomationCompartment *automationCompartment_ = nullptr;

	// CNC compartments
	laserapp::ProbeCompartment *probeCompartment_ = nullptr;
	laserapp::ToolLibraryCompartment *toolLibraryCompartment_ = nullptr;
	laserapp::WorkOffsetCompartment *workOffsetCompartment_ = nullptr;

	// Rulers
	RulerWidget *hRuler_ = nullptr;
	RulerWidget *vRuler_ = nullptr;

	// 3D preview widgets
	laserapp::MaterialPreview3DWidget *materialPreviewWidget_ = nullptr;
	laserapp::ai::AiToolsPanel *aiToolsPanel_ = nullptr;

	// AI preview state
	int aiPreviewShapeIndex_ = -1;
	QString aiPreviewOriginalHref_;
	QRectF aiPreviewOriginalRect_;
	bool aiPreviewActive_ = false;
	bool aiProcessingInProgress_ = false;
	QLabel *aiLoadingOverlay_ = nullptr;
	QMovie *aiLoadingSpinner_ = nullptr;

	// Material preview
	QComboBox *materialPreviewTypeCombo_ = nullptr;
	QSlider *materialPreviewBurnSlider_ = nullptr;

	// Job computation state (used by framing ops, export, etc.)
	QString runJobLastGcode_;
	QString runJobLastWarnings_;
	QString externalProcessGcode_;
	QString externalProcessWarnings_;
	bool runJobLastHasEstimate_ = false;
	bool runJobLastHasBounds_ = false;
	GcodeEstimate runJobLastEstimate_;
	QRectF runJobLastBounds_;
	bool showToolpathPreview_ = false;

	// GRBL connection panel
	QComboBox *grblPortCombo_ = nullptr;
	QComboBox *grblBaudCombo_ = nullptr;
	QComboBox *grblFirmwareCombo_ = nullptr;
	QCheckBox *grblAssertDtrCheck_ = nullptr;
	QCheckBox *grblUseJJogCheck_ = nullptr;
	QCheckBox *grblFileLogCheck_ = nullptr;
	QLineEdit *grblFileLogPathEdit_ = nullptr;
	QPushButton *grblFileLogBrowseButton_ = nullptr;
	QLabel *grblFileLogHint_ = nullptr;
	QCheckBox *grblAutoUnlockRelativeCheck_ = nullptr;
	QCheckBox *grblAirAssistCheck_ = nullptr;
	QPushButton *grblRefreshPortsButton_ = nullptr;
	QPushButton *grblAutoDetectButton_ = nullptr;
	QPushButton *grblStopDetectButton_ = nullptr;
	QPushButton *grblConnectButton_ = nullptr;
	QPushButton *grblDisconnectButton_ = nullptr;
	QPushButton *grblUnlockButton_ = nullptr;
	QPushButton *grblHomeButton_ = nullptr;
	QPushButton *grblInfoButton_ = nullptr;
	QPushButton *grblSendDocButton_ = nullptr;
	QPushButton *grblQueueCurrentButton_ = nullptr;
	QPushButton *grblStartQueueButton_ = nullptr;
	QPushButton *grblPauseButton_ = nullptr;
	QPushButton *grblResumeButton_ = nullptr;
	QPushButton *grblFrameSelectionButton_ = nullptr;
	QPushButton *grblFrameRectButton_ = nullptr;
	QPushButton *frameAgainButton_ = nullptr;  // Appears during framing mode
	QPushButton *grblCancelSendButton_ = nullptr;

	// GRBL jog panel
	QComboBox *grblJogStepCombo_ = nullptr;
	QSpinBox *grblJogFeedSpin_ = nullptr;
	QPushButton *grblJogXNegButton_ = nullptr;
	QPushButton *grblJogXPosButton_ = nullptr;
	QPushButton *grblJogYNegButton_ = nullptr;
	QPushButton *grblJogYPosButton_ = nullptr;
	QPushButton *grblJogZNegButton_ = nullptr;
	QPushButton *grblJogZPosButton_ = nullptr;

	// GRBL status and log
	QLabel *grblProgressLabel_ = nullptr;
	QProgressBar *grblQueueProgressBar_ = nullptr;
	QLabel *grblQueueEtaLabel_ = nullptr;
	QPushButton *grblRunAgainButton_ = nullptr;
	QElapsedTimer grblJobElapsed_;
	QWidget *grblOverrideWidget_ = nullptr;
	QSlider *grblFeedOverrideSlider_ = nullptr;
	QLabel *grblFeedOverrideLabel_ = nullptr;
	QSlider *grblPowerOverrideSlider_ = nullptr;
	QLabel *grblPowerOverrideLabel_ = nullptr;
	QLabel *grblDetectStatusLabel_ = nullptr;
	QTextBrowser *grblLog_ = nullptr;
	QTextBrowser *grblConsoleLogMini_ = nullptr;
	QTextBrowser *qfdReportsView_ = nullptr;
	QLineEdit *grblConsoleInput_ = nullptr;

	// GRBL queue
	QListWidget *grblQueueList_ = nullptr;
	QComboBox *grblControllerCombo_ = nullptr;
	QPushButton *grblNewControllerButton_ = nullptr;
	QPushButton *grblCloneControllerButton_ = nullptr;
	QLabel *grblQueueControllerLabel_ = nullptr;
	QGroupBox *grblQueueGroup_ = nullptr;
	GrblAutoDetector *grblAutoDetector_ = nullptr;
	QPushButton *grblSettingsButton_ = nullptr;
	QTimer *grblCheckpointTimer_ = nullptr;

	// GRBL sessions
	QVector<QSharedPointer<GrblSession>> grblSessions_;
	int grblActiveIndex_ = -1;
	int grblNextId_ = 1;
	std::function<void()> bindActiveGrblCallbacks_;
	QString grblLastPortName_;
	int grblLastBaudRate_ = 115200;
	int grblAutoReconnectAttempts_ = 0;
	bool grblAutoReconnectEnabled_ = false;
	QTimer *grblAutoReconnectTimer_ = nullptr;
	QTimer *silentAutoConnectTimer_ = nullptr;
	QElapsedTimer grblLastResponseElapsed_;
	bool grblHasResponseEvidence_ = false;

#if defined(LASERAPP_USE_QT_MULTIMEDIA)
	// Camera widgets
	QComboBox *cameraDeviceCombo_ = nullptr;
	QPushButton *cameraStartButton_ = nullptr;
	QPushButton *cameraStopButton_ = nullptr;
	QPushButton *cameraCaptureButton_ = nullptr;
	QPushButton *cameraDetectButton_ = nullptr;
	QPushButton *cameraDetectMaterialButton_ = nullptr;
	QPushButton *cameraRegisterButton_ = nullptr;
	QPushButton *cameraClearOverlayButton_ = nullptr;
	QPushButton *cameraClearRegistrationButton_ = nullptr;
	QPushButton *cameraCalibrationWizardButton_ = nullptr;
	QPushButton *cameraMoveToClickButton_ = nullptr;
	QCheckBox *cameraOverlayCheck_ = nullptr;
	QCheckBox *cameraOverlayEditCheck_ = nullptr;
	QCheckBox *cameraMoveToClickCheck_ = nullptr;
	QSlider *cameraOpacitySlider_ = nullptr;
	QLabel *cameraStatusLabel_ = nullptr;
	QLabel *cameraViewLabel_ = nullptr;
	QCamera *camera_ = nullptr;
	QMediaCaptureSession *cameraCaptureSession_ = nullptr;
	QVideoSink *cameraVideoSink_ = nullptr;
	QImage cameraLastFrame_;
	QImage cameraFrozenFrame_;
	QVector<LaserAppDetectedFiducial> cameraDetectedFiducials_;
	QTransform cameraImageToScene_;
	bool cameraHasRegistration_ = false;
	bool cameraMoveToClickMode_ = false;
#endif

	// Machine configuration
	laserapp::MachineType machineType_;
	bool machineTypeWasLoaded_ = true;
	int machineLaserWatts_ = 10;
	QString controllerType_;

	// Controller instances
	laserapp::RuidaController *ruidaController_ = nullptr;
	laserapp::SmoothieController *smoothieController_ = nullptr;
	laserapp::GalvoController *galvoController_ = nullptr;
	laserapp::IndustrialController *industrialController_ = nullptr;
	laserapp::GweikeController *gweikeController_ = nullptr;
	laserapp::SleepGuard sleepGuard_;
	laserapp::RuidaEmulator *ruidaEmulator_ = nullptr;

	// Machine surface mode
	MachineSurfaceMode machineSurfaceMode_;

	// Rotary axis settings
	double rotaryRollerDiameterMm_ = 17.0;
	double rotaryObjectDiameterMm_ = 50.0;
	double rotaryStepsPerRev_ = 360.0;
	bool rotaryIsChuck_ = false;
	bool rotaryMirrorOutput_ = false;
	int rotaryAxis_ = 1;

	// Cylinder correction
	bool cylinderCorrectionEnabled_ = false;
	double cylinderCorrectionDiameterMm_ = 50.0;
	bool cylinderCorrectionXAxis_ = true;

	// Frame settings
	bool frameLaserOn_ = true;
	int frameLaserPercent_ = 1;
	double grblFrameSpeedMmPerMin_ = 6000.0;
	int grblFramePowerS_ = 50;

	// GRBL settings
	bool grblAutoHomeInAbsolute_ = true;
	bool grblAutoUnlockAfterHome_ = true;
	bool grblAutoUnlockInRelative_ = false;
	bool grblReturnHomeAfterJob_ = false;
	bool grblAirAssistM8_ = false;

	// xTool Wi-Fi settings
	QString xtoolWifiHost_;
	bool xtoolWifiHostConfigured_ = false;
	int xtoolWifiPort_ = 8080;
	bool xtoolWifiAutoHomeInAbsolute_ = true;
	bool xtoolWifiG92RemapAfterHome_ = false;
	int xtoolWifiStartMode_ = 0;

	// xTool Wi-Fi position polling
	QTimer *xtoolWifiPositionTimer_ = nullptr;
	bool xtoolWifiPositionRequestInFlight_ = false;
	double xtoolWifiLastPosX_ = 0.0;
	double xtoolWifiLastPosY_ = 0.0;
	double xtoolWifiLastPosZ_ = 0.0;
	QElapsedTimer xtoolWifiLastResponseElapsed_;
	bool xtoolWifiHasResponseEvidence_ = false;

	// G-code settings
	laserapp::GcodeSettings lastGcodeSettings_;

	// G-code preview
	GcodePreviewView *currentGcodePreviewView_ = nullptr;
	bool suppressJobBoundsOverlay_ = true;  // No Run Job panel; overlay only during explicit framing

	// Undo/redo
	QUndoStack undoStack_;
	QUndoGroup *undoGroup_ = nullptr;
	std::optional<laserapp::SvgDocument> structuredDoc_;
	bool applyingText_ = false;

	// Snap settings
	bool snapEnabled_ = false;
	bool snapToObjectsEnabled_ = false;
	qreal snapDistanceMm_ = 0.5;
	bool snapDiagnosticsEnabled_ = false;

	// Auto-save
	QTimer *autoSaveTimer_ = nullptr;
	int autoSaveUndoIndex_ = 0;

	// Initial view settings
	bool initialGridVisible_ = true;
	qreal initialGridStep_ = 1.0;
	int initialGridStyle_ = 0;
	int initialGridOpacity_ = 40;
	int initialGridGlow_ = 0;
	QColor initialGridColor_;
	bool initialKerfPreview_ = false;
	bool initialPathOrderVisible_ = false;
	bool initialGuidesEnabled_ = true;
	bool initialRulersVisible_ = true;
	bool initialFullPixmapOnDemand_ = true;
	bool initialExternalPreviewsVisible_ = true;
	bool initialLockAspectEnabled_ = true;

	// Clipboard
	QByteArray lastClipboardPayload_;
	int pasteSerial_ = 0;
	QVector<int> pendingReselectIndices_;

	// Document units
	DocumentUnits documentUnits_;
};

// Active controller accessor macro (maps grbl_ usages to the active controller instance).
// This must be defined after the class to avoid conflicts with other classes that
// have grbl_ member variables (like GrblAutoDetector).
#define grbl_ (*activeGrbl())
#define grblQueue_ (activeGrblSession().queue)
#define grblActiveJobIndex_ (activeGrblSession().activeJobIndex)
#define grblIsQueueRunning_ (activeGrblSession().isQueueRunning)
#define grblCheckModeRetries_ (activeGrblSession().checkModeDisableRetries)

#endif // MAINWINDOW_H
