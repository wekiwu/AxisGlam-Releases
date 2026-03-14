// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once
// print_3d_dialog.h — Slice & Print dialog for FDM 3D printers.
//
// Provides UI to load an STL/OBJ, slice with built-in engine or external
// slicer, configure print parameters, connect to Marlin printer, preheat,
// home, bed-level, send G-code, and monitor temperature.
// Includes an embedded 3D preview of the loaded mesh.

#include "slicer_bridge.h"
#include "builtin_slicer.h"
#include "marlin_controller.h"
#include "mesh_import.h"

#include <QDialog>

class QLineEdit;
class QComboBox;
class QDoubleSpinBox;
class QSpinBox;
class QProgressBar;
class QPlainTextEdit;
class QPushButton;
class QLabel;
class QGroupBox;
class QTabWidget;
class QStackedWidget;
class QSplitter;
class QCheckBox;
class QSlider;

namespace laserapp {

class Gl3DPreviewWidget;

// ---------------------------------------------------------------------------
// Filament presets shared by UI and slicer logic
// ---------------------------------------------------------------------------
struct FilamentPreset {
	const char *name;
	double extruderTemp;
	double firstLayerTemp;
	double bedTemp;
	double printSpeed;
	double firstLayerSpeed;
	int    fanPercent;
	int    fanDisableFirstLayers;
};

inline constexpr FilamentPreset kFilamentPresets[] = {
	// name,      ext,  first, bed,  spd, 1stSpd, fan, fanSkip
	{"PLA",       200,  205,   60,   50,   25,    100, 2},
	{"PETG",      235,  240,   80,   45,   20,     50, 3},
	{"ABS",       240,  245,  100,   40,   20,      0, 0},
	{"TPU",       220,  225,   50,   25,   15,    100, 2},
	{"PLA+",      210,  215,   60,   50,   25,    100, 2},
	{"ASA",       250,  255,  100,   40,   20,      0, 0},
};
inline constexpr int kFilamentPresetCount = sizeof(kFilamentPresets) / sizeof(kFilamentPresets[0]);

// ---------------------------------------------------------------------------
// Print3dDialog
// ---------------------------------------------------------------------------
class Print3dDialog : public QDialog {
	Q_OBJECT

public:
	explicit Print3dDialog(QWidget *parent = nullptr);
	~Print3dDialog() override;

	/// Load a model file path into the dialog, update preview, and prepare slicing.
	bool loadModelPath(const QString &path);

private slots:
	void browseModelFile();
	void browseGcodeFile();
	void browseSlicerPath();
	void browseProfilePath();
	void detectSlicers();
	void sliceModel();
	void onSlicingFinished(const SlicerResult &result);
	void connectPrinter();
	void disconnectPrinter();
	void sendToPrinter();
	void cancelPrint();
	void onBackendChanged(int index);
	void onFilamentPresetChanged(int index);
	void preheatPrinter();
	void cooldownPrinter();
	void sendManualCommand();

private:
	void buildUi();
	void loadSettings();
	void saveSettings();
	void updateConnectionUi();
	void updateSliceUi();
	void appendLog(const QString &msg);
	void applyFilamentPreset(int index);
	void showMeshInPreview();

	// --- Slicer ---
	SlicerBridge slicer_;
	SlicerConfig config_;
	QString lastGcode_;
	QString lastModelPath_;

	// --- Printer ---
	MarlinController printer_;

	// --- Cached mesh for 3D preview ---
	TriangleMesh loadedMesh_;

	// --- UI: 3D Preview ---
	Gl3DPreviewWidget *preview3d_ = nullptr;
	QLabel *meshInfoLabel_ = nullptr;
	QCheckBox *showMeshCheck_ = nullptr;

	// --- UI: Model ---
	QLineEdit *modelPathEdit_ = nullptr;
	QPushButton *browseModelBtn_ = nullptr;
	QPushButton *loadGcodeBtn_ = nullptr;

	// --- UI: Slicer setup ---
	QComboBox *backendCombo_ = nullptr;
	QStackedWidget *slicerConfigStack_ = nullptr;
	QLineEdit *slicerPathEdit_ = nullptr;
	QPushButton *browseSlicerBtn_ = nullptr;
	QPushButton *detectSlicerBtn_ = nullptr;
	QLineEdit *profilePathEdit_ = nullptr;
	QPushButton *browseProfileBtn_ = nullptr;

	// --- UI: Filament preset ---
	QComboBox *filamentPresetCombo_ = nullptr;

	// --- UI: Print parameters ---
	QDoubleSpinBox *layerHeightSpin_ = nullptr;
	QDoubleSpinBox *firstLayerHeightSpin_ = nullptr;
	QDoubleSpinBox *infillSpin_ = nullptr;
	QSpinBox *wallsSpin_ = nullptr;
	QDoubleSpinBox *extruderTempSpin_ = nullptr;
	QDoubleSpinBox *bedTempSpin_ = nullptr;
	QDoubleSpinBox *printSpeedSpin_ = nullptr;
	QDoubleSpinBox *nozzleSpin_ = nullptr;

	// --- UI: Slice ---
	QPushButton *sliceBtn_ = nullptr;
	QProgressBar *sliceProgress_ = nullptr;
	QLabel *sliceStatusLabel_ = nullptr;

	// --- UI: Connection ---
	QComboBox *portCombo_ = nullptr;
	QComboBox *baudCombo_ = nullptr;
	QPushButton *connectBtn_ = nullptr;
	QPushButton *refreshPortsBtn_ = nullptr;
	QLabel *connectionLabel_ = nullptr;

	// --- UI: Printer controls ---
	QPushButton *homeBtn_ = nullptr;
	QPushButton *homeXBtn_ = nullptr;
	QPushButton *homeYBtn_ = nullptr;
	QPushButton *homeZBtn_ = nullptr;
	QPushButton *bedLevelBtn_ = nullptr;
	QPushButton *disableSteppersBtn_ = nullptr;
	QPushButton *preheatBtn_ = nullptr;
	QPushButton *cooldownBtn_ = nullptr;
	QLabel *tempLabel_ = nullptr;

	// --- UI: Manual command ---
	QLineEdit *manualCmdEdit_ = nullptr;
	QPushButton *sendCmdBtn_ = nullptr;

	// --- UI: Send ---
	QPushButton *sendBtn_ = nullptr;
	QPushButton *cancelBtn_ = nullptr;
	QProgressBar *printProgress_ = nullptr;
	QLabel *printStatusLabel_ = nullptr;

	// --- UI: Log ---
	QPlainTextEdit *logView_ = nullptr;

	// --- UI: Tabs ---
	QTabWidget *tabs_ = nullptr;
};

} // namespace laserapp
