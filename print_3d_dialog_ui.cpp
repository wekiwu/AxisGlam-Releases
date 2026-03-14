// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "print_3d_dialog.h"

#if !defined(__ANDROID__)
#include "gl_3d_preview.h"
#endif

#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QFormLayout>
#include <QGroupBox>
#include <QTabWidget>
#include <QStackedWidget>
#include <QSplitter>
#include <QScrollArea>
#include <QLineEdit>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QSpinBox>
#include <QProgressBar>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QLabel>
#include <QCheckBox>
#include <QTimer>
#include <QStyle>

namespace laserapp {

// ---------------------------------------------------------------------------
// Dark theme stylesheet
// ---------------------------------------------------------------------------
static const char *kDialogStyle =
	"QDialog { background: #0e1320; color: #d0dae8; }"
	"QGroupBox { border: 1px solid rgba(64,180,255,0.18); border-radius: 6px;"
	"  margin-top: 12px; padding-top: 16px; color: #8090a8; font-weight: 600; }"
	"QGroupBox::title { subcontrol-origin: margin; left: 12px; padding: 0 4px; }"
	"QLabel { color: #b0bcc8; }"
	"QLineEdit, QComboBox, QSpinBox, QDoubleSpinBox {"
	"  background: rgba(20,28,44,0.95); color: #d0dae8; border: 1px solid rgba(64,180,255,0.20);"
	"  border-radius: 4px; padding: 4px 6px; }"
	"QPlainTextEdit { background: rgba(10,14,24,0.97); color: #78a8c0;"
	"  border: 1px solid rgba(64,180,255,0.12); border-radius: 4px;"
	"  font-family: 'Consolas','Courier New',monospace; font-size: 11px; }"
	"QPushButton { background: rgba(64,180,255,0.12); color: #b0d4f0;"
	"  border: 1px solid rgba(64,180,255,0.25); border-radius: 5px;"
	"  padding: 6px 14px; font-weight: 600; }"
	"QPushButton:hover { background: rgba(64,180,255,0.22);"
	"  border: 1px solid rgba(64,180,255,0.45); }"
	"QPushButton:pressed { background: rgba(64,180,255,0.30); }"
	"QPushButton:disabled { color: rgba(160,170,190,0.4);"
	"  border-color: rgba(64,180,255,0.08); }"
	"QPushButton[primary=\"true\"] { background: rgba(40,170,80,0.18);"
	"  color: rgba(100,240,140,0.95);"
	"  border: 1px solid rgba(40,200,90,0.35); }"
	"QPushButton[primary=\"true\"]:hover { background: rgba(40,200,90,0.28); }"
	"QPushButton[danger=\"true\"] { background: rgba(220,60,60,0.15);"
	"  color: rgba(255,120,120,0.95);"
	"  border: 1px solid rgba(220,60,60,0.30); }"
	"QPushButton[danger=\"true\"]:hover { background: rgba(220,60,60,0.25); }"
	"QProgressBar { background: rgba(20,28,44,0.8);"
	"  border: 1px solid rgba(64,180,255,0.15);"
	"  border-radius: 4px; text-align: center; color: #8090a8; height: 18px; }"
	"QProgressBar::chunk { background: rgba(64,180,255,0.45);"
	"  border-radius: 3px; }"
	"QTabWidget::pane { border: 1px solid rgba(64,180,255,0.15);"
	"  border-radius: 4px; }"
	"QTabBar::tab { background: rgba(20,28,44,0.6); color: #8090a8;"
	"  padding: 6px 14px;"
	"  border: 1px solid rgba(64,180,255,0.10); border-bottom: none;"
	"  border-top-left-radius: 4px; border-top-right-radius: 4px; }"
	"QTabBar::tab:selected { background: rgba(64,180,255,0.12);"
	"  color: #d0dae8; }"
	"QScrollArea { border: none; background: transparent; }"
	"QSplitter::handle { background: rgba(64,180,255,0.10); width: 3px; }"
	"QCheckBox { color: #b0bcc8; spacing: 6px; }"
	"QCheckBox::indicator { width: 14px; height: 14px;"
	"  border: 1px solid rgba(64,180,255,0.3); border-radius: 3px;"
	"  background: rgba(20,28,44,0.8); }"
	"QCheckBox::indicator:checked { background: rgba(64,180,255,0.5);"
	"  border-color: rgba(64,180,255,0.6); }";

// ---------------------------------------------------------------------------
// buildUi — Main layout: splitter with 3D preview (left) and tabs (right)
// ---------------------------------------------------------------------------
void Print3dDialog::buildUi()
{
	setStyleSheet(kDialogStyle);

	auto *rootLayout = new QHBoxLayout(this);
	rootLayout->setSpacing(0);
	rootLayout->setContentsMargins(0, 0, 0, 0);

	auto *splitter = new QSplitter(Qt::Horizontal, this);
	splitter->setChildrenCollapsible(false);
	rootLayout->addWidget(splitter);

	// =================================================================
	// LEFT PANEL — 3D Preview
	// =================================================================
	auto *previewPanel = new QWidget(splitter);
	previewPanel->setMinimumWidth(360);
	auto *previewLayout = new QVBoxLayout(previewPanel);
	previewLayout->setContentsMargins(8, 8, 4, 8);
	previewLayout->setSpacing(6);

#if !defined(__ANDROID__)
	preview3d_ = new Gl3DPreviewWidget(previewPanel);
	preview3d_->setMinimumSize(340, 300);
	preview3d_->setShowMesh(true);
	previewLayout->addWidget(preview3d_, 1);
#else
	auto *placeholder = new QLabel(QStringLiteral("3D Preview not available on this platform."));
	placeholder->setAlignment(Qt::AlignCenter);
	placeholder->setStyleSheet(QStringLiteral("color: #506070; font-size: 13px;"));
	previewLayout->addWidget(placeholder, 1);
#endif

	// Preview controls row
	auto *previewCtrlRow = new QHBoxLayout;
	previewCtrlRow->setSpacing(12);

	showMeshCheck_ = new QCheckBox(QStringLiteral("Show Mesh"), previewPanel);
	showMeshCheck_->setChecked(true);
	previewCtrlRow->addWidget(showMeshCheck_);

	meshInfoLabel_ = new QLabel(QStringLiteral("No model loaded"), previewPanel);
	meshInfoLabel_->setStyleSheet(QStringLiteral(
		"color: rgba(140,180,220,0.7); font-size: 11px;"));
	previewCtrlRow->addWidget(meshInfoLabel_, 1);
	previewLayout->addLayout(previewCtrlRow);

	// Hint label
	auto *hintLabel = new QLabel(QStringLiteral(
		"\xF0\x9F\x96\xB1 Drag to orbit  \xE2\x80\xA2  Scroll to zoom"),
		previewPanel);
	hintLabel->setAlignment(Qt::AlignCenter);
	hintLabel->setStyleSheet(QStringLiteral(
		"color: rgba(100,130,160,0.5); font-size: 10px; padding: 2px;"));
	previewLayout->addWidget(hintLabel);

	splitter->addWidget(previewPanel);

	// Connect preview controls
#if !defined(__ANDROID__)
	connect(showMeshCheck_, &QCheckBox::toggled, this, [this](bool on) {
		if (preview3d_) preview3d_->setShowMesh(on);
	});
#endif

	// =================================================================
	// RIGHT PANEL — Scrollable area with tabs
	// =================================================================
	auto *rightPanel = new QWidget(splitter);
	rightPanel->setMinimumWidth(340);
	rightPanel->setMaximumWidth(440);
	auto *rightLayout = new QVBoxLayout(rightPanel);
	rightLayout->setContentsMargins(4, 8, 8, 8);
	rightLayout->setSpacing(6);

	tabs_ = new QTabWidget(rightPanel);
	rightLayout->addWidget(tabs_, 1);

	// =================================================================
	// Tab 1: Model & Slicer settings (scrollable)
	// =================================================================
	auto *sliceScroll = new QScrollArea;
	sliceScroll->setWidgetResizable(true);
	sliceScroll->setFrameShape(QFrame::NoFrame);

	auto *sliceTab = new QWidget;
	auto *sliceLayout = new QVBoxLayout(sliceTab);
	sliceLayout->setSpacing(8);
	sliceLayout->setContentsMargins(6, 6, 6, 6);

	// --- Model file ---
	auto *modelGroup = new QGroupBox(QStringLiteral("3D Model / G-code"), sliceTab);
	auto *modelLayout = new QVBoxLayout(modelGroup);
	modelLayout->setSpacing(4);
	modelPathEdit_ = new QLineEdit(modelGroup);
	modelPathEdit_->setPlaceholderText(QStringLiteral("Select STL, OBJ, or G-code file\u2026"));
	modelPathEdit_->setReadOnly(true);
	modelLayout->addWidget(modelPathEdit_);

	auto *modelBtnRow = new QHBoxLayout;
	browseModelBtn_ = new QPushButton(QStringLiteral("\U0001F4C2 Browse STL/OBJ\u2026"), modelGroup);
	loadGcodeBtn_   = new QPushButton(QStringLiteral("\U0001F4C4 Load G-code\u2026"), modelGroup);
	loadGcodeBtn_->setToolTip(QStringLiteral("Load pre-sliced G-code file directly (skip slicing)"));
	modelBtnRow->addWidget(browseModelBtn_);
	modelBtnRow->addWidget(loadGcodeBtn_);
	modelLayout->addLayout(modelBtnRow);
	sliceLayout->addWidget(modelGroup);

	// --- Slicer engine ---
	auto *slicerGroup = new QGroupBox(QStringLiteral("Slicer Engine"), sliceTab);
	auto *slicerForm = new QFormLayout(slicerGroup);
	slicerForm->setSpacing(5);

	backendCombo_ = new QComboBox(slicerGroup);
	backendCombo_->addItem(QStringLiteral("AxisGlam Built-in"),
		static_cast<int>(SlicerBackend::BuiltIn));
	backendCombo_->addItem(QStringLiteral("PrusaSlicer"),
		static_cast<int>(SlicerBackend::PrusaSlicer));
	backendCombo_->addItem(QStringLiteral("OrcaSlicer"),
		static_cast<int>(SlicerBackend::OrcaSlicer));
	backendCombo_->addItem(QStringLiteral("CuraEngine"),
		static_cast<int>(SlicerBackend::CuraEngine));
	backendCombo_->addItem(QStringLiteral("Custom"),
		static_cast<int>(SlicerBackend::Custom));
	slicerForm->addRow(QStringLiteral("Backend:"), backendCombo_);

	slicerConfigStack_ = new QStackedWidget(slicerGroup);

	// Page 0: Built-in
	auto *builtinPage = new QWidget;
	auto *builtinLayout = new QVBoxLayout(builtinPage);
	builtinLayout->setContentsMargins(0, 0, 0, 0);
	auto *builtinLabel = new QLabel(QStringLiteral(
		"Built-in engine \u2014 no external software needed.\n"
		"Perimeters, rectilinear infill, retraction."));
	builtinLabel->setWordWrap(true);
	builtinLabel->setStyleSheet(QStringLiteral(
		"color: rgba(100,200,140,0.8); font-size: 11px;"));
	builtinLayout->addWidget(builtinLabel);
	slicerConfigStack_->addWidget(builtinPage);

	// Page 1: External slicer path
	auto *externalPage = new QWidget;
	auto *externalLayout = new QVBoxLayout(externalPage);
	externalLayout->setContentsMargins(0, 0, 0, 0);
	externalLayout->setSpacing(4);

	auto *pathRow = new QHBoxLayout;
	slicerPathEdit_ = new QLineEdit(externalPage);
	slicerPathEdit_->setPlaceholderText(QStringLiteral(
		"Path to slicer executable\u2026"));
	browseSlicerBtn_ = new QPushButton(QStringLiteral("\u2026"), externalPage);
	browseSlicerBtn_->setFixedWidth(32);
	detectSlicerBtn_ = new QPushButton(QStringLiteral("Auto-Detect"), externalPage);
	pathRow->addWidget(slicerPathEdit_, 1);
	pathRow->addWidget(browseSlicerBtn_);
	pathRow->addWidget(detectSlicerBtn_);
	externalLayout->addLayout(pathRow);

	auto *profileRow = new QHBoxLayout;
	profilePathEdit_ = new QLineEdit(externalPage);
	profilePathEdit_->setPlaceholderText(QStringLiteral(
		"(optional) slicer profile .ini / .json"));
	browseProfileBtn_ = new QPushButton(QStringLiteral("\u2026"), externalPage);
	browseProfileBtn_->setFixedWidth(32);
	profileRow->addWidget(profilePathEdit_, 1);
	profileRow->addWidget(browseProfileBtn_);
	externalLayout->addLayout(profileRow);

	slicerConfigStack_->addWidget(externalPage);
	slicerForm->addRow(QString(), slicerConfigStack_);
	sliceLayout->addWidget(slicerGroup);

	// --- Print parameters ---
	auto *paramGroup = new QGroupBox(QStringLiteral("Print Parameters"), sliceTab);
	auto *paramForm = new QFormLayout(paramGroup);
	paramForm->setSpacing(5);

	filamentPresetCombo_ = new QComboBox(paramGroup);
	for (int i = 0; i < kFilamentPresetCount; ++i)
		filamentPresetCombo_->addItem(
			QString::fromLatin1(kFilamentPresets[i].name));
	filamentPresetCombo_->addItem(QStringLiteral("Custom"));
	paramForm->addRow(QStringLiteral("Filament:"), filamentPresetCombo_);

	layerHeightSpin_ = new QDoubleSpinBox(paramGroup);
	layerHeightSpin_->setRange(0.05, 1.0);
	layerHeightSpin_->setSingleStep(0.05);
	layerHeightSpin_->setValue(0.2);
	layerHeightSpin_->setSuffix(QStringLiteral(" mm"));
	paramForm->addRow(QStringLiteral("Layer Height:"), layerHeightSpin_);

	firstLayerHeightSpin_ = new QDoubleSpinBox(paramGroup);
	firstLayerHeightSpin_->setRange(0.1, 1.0);
	firstLayerHeightSpin_->setSingleStep(0.05);
	firstLayerHeightSpin_->setValue(0.3);
	firstLayerHeightSpin_->setSuffix(QStringLiteral(" mm"));
	paramForm->addRow(QStringLiteral("First Layer:"), firstLayerHeightSpin_);

	nozzleSpin_ = new QDoubleSpinBox(paramGroup);
	nozzleSpin_->setRange(0.1, 1.5);
	nozzleSpin_->setSingleStep(0.1);
	nozzleSpin_->setValue(0.4);
	nozzleSpin_->setSuffix(QStringLiteral(" mm"));
	paramForm->addRow(QStringLiteral("Nozzle:"), nozzleSpin_);

	infillSpin_ = new QDoubleSpinBox(paramGroup);
	infillSpin_->setRange(0, 100);
	infillSpin_->setSingleStep(5);
	infillSpin_->setValue(20);
	infillSpin_->setSuffix(QStringLiteral(" %"));
	paramForm->addRow(QStringLiteral("Infill:"), infillSpin_);

	wallsSpin_ = new QSpinBox(paramGroup);
	wallsSpin_->setRange(1, 20);
	wallsSpin_->setValue(3);
	paramForm->addRow(QStringLiteral("Walls:"), wallsSpin_);

	extruderTempSpin_ = new QDoubleSpinBox(paramGroup);
	extruderTempSpin_->setRange(150, 300);
	extruderTempSpin_->setSingleStep(5);
	extruderTempSpin_->setValue(200);
	extruderTempSpin_->setSuffix(QStringLiteral(" \u00B0C"));
	paramForm->addRow(QStringLiteral("Extruder:"), extruderTempSpin_);

	bedTempSpin_ = new QDoubleSpinBox(paramGroup);
	bedTempSpin_->setRange(0, 120);
	bedTempSpin_->setSingleStep(5);
	bedTempSpin_->setValue(60);
	bedTempSpin_->setSuffix(QStringLiteral(" \u00B0C"));
	paramForm->addRow(QStringLiteral("Bed:"), bedTempSpin_);

	printSpeedSpin_ = new QDoubleSpinBox(paramGroup);
	printSpeedSpin_->setRange(10, 300);
	printSpeedSpin_->setSingleStep(10);
	printSpeedSpin_->setValue(50);
	printSpeedSpin_->setSuffix(QStringLiteral(" mm/s"));
	paramForm->addRow(QStringLiteral("Speed:"), printSpeedSpin_);

	sliceLayout->addWidget(paramGroup);

	// --- Slice button + progress ---
	auto *sliceRow = new QHBoxLayout;
	sliceBtn_ = new QPushButton(QStringLiteral("\u2699 Slice Model"), sliceTab);
	sliceBtn_->setProperty("primary", true);
	sliceBtn_->setMinimumHeight(34);
	sliceProgress_ = new QProgressBar(sliceTab);
	sliceProgress_->setRange(0, 100);
	sliceProgress_->setValue(0);
	sliceProgress_->setTextVisible(true);
	sliceRow->addWidget(sliceBtn_);
	sliceRow->addWidget(sliceProgress_, 1);
	sliceLayout->addLayout(sliceRow);

	sliceStatusLabel_ = new QLabel(QStringLiteral("No model loaded"), sliceTab);
	sliceStatusLabel_->setStyleSheet(QStringLiteral(
		"color: rgba(160,180,200,0.7); font-size: 11px;"));
	sliceStatusLabel_->setWordWrap(true);
	sliceLayout->addWidget(sliceStatusLabel_);
	sliceLayout->addStretch();

	sliceScroll->setWidget(sliceTab);
	tabs_->addTab(sliceScroll, QStringLiteral("\u2699 Slice"));

	// =================================================================
	// Tab 2: Connect & Print (scrollable)
	// =================================================================
	auto *printScroll = new QScrollArea;
	printScroll->setWidgetResizable(true);
	printScroll->setFrameShape(QFrame::NoFrame);

	auto *printTab = new QWidget;
	auto *printLayout = new QVBoxLayout(printTab);
	printLayout->setSpacing(8);
	printLayout->setContentsMargins(6, 6, 6, 6);

	// --- Serial connection ---
	auto *connGroup = new QGroupBox(QStringLiteral("Printer Connection"), printTab);
	auto *connForm = new QFormLayout(connGroup);
	connForm->setSpacing(5);

	auto *portRow2 = new QHBoxLayout;
	portCombo_ = new QComboBox(connGroup);
	portCombo_->setMinimumWidth(140);
	refreshPortsBtn_ = new QPushButton(QStringLiteral("\u21BB"), connGroup);
	refreshPortsBtn_->setFixedWidth(32);
	refreshPortsBtn_->setToolTip(QStringLiteral("Refresh serial ports"));
	portRow2->addWidget(portCombo_, 1);
	portRow2->addWidget(refreshPortsBtn_);
	connForm->addRow(QStringLiteral("Port:"), portRow2);

	baudCombo_ = new QComboBox(connGroup);
	baudCombo_->addItems({QStringLiteral("115200"), QStringLiteral("250000"),
	                      QStringLiteral("57600"), QStringLiteral("38400"),
	                      QStringLiteral("19200"), QStringLiteral("9600")});
	baudCombo_->setCurrentText(QStringLiteral("115200"));
	connForm->addRow(QStringLiteral("Baud:"), baudCombo_);

	auto *connBtnRow = new QHBoxLayout;
	connectBtn_ = new QPushButton(QStringLiteral("Connect"), connGroup);
	connectBtn_->setProperty("primary", true);
	connectionLabel_ = new QLabel(QStringLiteral("Disconnected"), connGroup);
	connectionLabel_->setStyleSheet(QStringLiteral(
		"color: rgba(239,68,68,0.8); font-weight: 600;"));
	connBtnRow->addWidget(connectBtn_);
	connBtnRow->addWidget(connectionLabel_);
	connBtnRow->addStretch();
	connForm->addRow(QString(), connBtnRow);
	printLayout->addWidget(connGroup);

	// --- Printer controls ---
	auto *ctrlGroup = new QGroupBox(QStringLiteral("Printer Controls"), printTab);
	auto *ctrlLayout = new QVBoxLayout(ctrlGroup);
	ctrlLayout->setSpacing(4);

	auto *homeRow = new QHBoxLayout;
	homeBtn_  = new QPushButton(QStringLiteral("\u2302 Home"), ctrlGroup);
	homeXBtn_ = new QPushButton(QStringLiteral("X"), ctrlGroup);
	homeXBtn_->setFixedWidth(32);
	homeYBtn_ = new QPushButton(QStringLiteral("Y"), ctrlGroup);
	homeYBtn_->setFixedWidth(32);
	homeZBtn_ = new QPushButton(QStringLiteral("Z"), ctrlGroup);
	homeZBtn_->setFixedWidth(32);
	homeRow->addWidget(homeBtn_);
	homeRow->addWidget(homeXBtn_);
	homeRow->addWidget(homeYBtn_);
	homeRow->addWidget(homeZBtn_);
	homeRow->addStretch();
	ctrlLayout->addLayout(homeRow);

	auto *ctrlRow2 = new QHBoxLayout;
	bedLevelBtn_ = new QPushButton(QStringLiteral("Bed Level (G29)"), ctrlGroup);
	disableSteppersBtn_ = new QPushButton(QStringLiteral("Motors Off"), ctrlGroup);
	ctrlRow2->addWidget(bedLevelBtn_);
	ctrlRow2->addWidget(disableSteppersBtn_);
	ctrlRow2->addStretch();
	ctrlLayout->addLayout(ctrlRow2);

	auto *tempRow = new QHBoxLayout;
	preheatBtn_  = new QPushButton(QStringLiteral("\U0001F525 Preheat"), ctrlGroup);
	preheatBtn_->setToolTip(QStringLiteral("Preheat to Slice tab temperatures"));
	cooldownBtn_ = new QPushButton(QStringLiteral("\u2744 Cool"), ctrlGroup);
	cooldownBtn_->setProperty("danger", true);
	tempRow->addWidget(preheatBtn_);
	tempRow->addWidget(cooldownBtn_);
	tempRow->addStretch();
	ctrlLayout->addLayout(tempRow);

	tempLabel_ = new QLabel(QStringLiteral(
		"Extruder: --\u00B0/--\u00B0  Bed: --\u00B0/--\u00B0"), ctrlGroup);
	tempLabel_->setStyleSheet(QStringLiteral(
		"color: rgba(255,180,60,0.9); font-size: 11px;"));
	ctrlLayout->addWidget(tempLabel_);
	printLayout->addWidget(ctrlGroup);

	// --- Manual G-code ---
	auto *cmdGroup = new QGroupBox(QStringLiteral("Manual Command"), printTab);
	auto *cmdRow = new QHBoxLayout(cmdGroup);
	manualCmdEdit_ = new QLineEdit(cmdGroup);
	manualCmdEdit_->setPlaceholderText(QStringLiteral(
		"G28, M105, M114\u2026"));
	sendCmdBtn_ = new QPushButton(QStringLiteral("Send"), cmdGroup);
	sendCmdBtn_->setFixedWidth(54);
	cmdRow->addWidget(manualCmdEdit_, 1);
	cmdRow->addWidget(sendCmdBtn_);
	printLayout->addWidget(cmdGroup);

	// --- Print job ---
	auto *jobGroup = new QGroupBox(QStringLiteral("Print Job"), printTab);
	auto *jobLayout = new QVBoxLayout(jobGroup);

	auto *jobBtnRow = new QHBoxLayout;
	sendBtn_ = new QPushButton(QStringLiteral("\u25B6 Send to Printer"), jobGroup);
	sendBtn_->setProperty("primary", true);
	sendBtn_->setMinimumHeight(34);
	sendBtn_->setEnabled(false);
	cancelBtn_ = new QPushButton(QStringLiteral("\u25A0 Cancel"), jobGroup);
	cancelBtn_->setProperty("danger", true);
	cancelBtn_->setEnabled(false);
	jobBtnRow->addWidget(sendBtn_);
	jobBtnRow->addWidget(cancelBtn_);
	jobLayout->addLayout(jobBtnRow);

	printProgress_ = new QProgressBar(jobGroup);
	printProgress_->setRange(0, 100);
	printProgress_->setValue(0);
	jobLayout->addWidget(printProgress_);

	printStatusLabel_ = new QLabel(QStringLiteral(
		"Slice a model first, then connect and send."), jobGroup);
	printStatusLabel_->setStyleSheet(QStringLiteral(
		"color: rgba(160,180,200,0.7); font-size: 11px;"));
	printStatusLabel_->setWordWrap(true);
	jobLayout->addWidget(printStatusLabel_);
	printLayout->addWidget(jobGroup);

	// --- Log ---
	auto *logGroup = new QGroupBox(QStringLiteral("Log"), printTab);
	auto *logLayout = new QVBoxLayout(logGroup);
	logView_ = new QPlainTextEdit(logGroup);
	logView_->setReadOnly(true);
	logView_->setMaximumBlockCount(2000);
	logView_->setMaximumHeight(180);
	logLayout->addWidget(logView_);
	printLayout->addWidget(logGroup, 1);

	printScroll->setWidget(printTab);
	tabs_->addTab(printScroll, QStringLiteral("\U0001F5A8 Print"));

	splitter->addWidget(rightPanel);

	// Set splitter proportions: 3D preview gets ~60%, controls ~40%
	splitter->setStretchFactor(0, 3);
	splitter->setStretchFactor(1, 2);
	splitter->setSizes({580, 420});

	// =================================================================
	// Connect signals
	// =================================================================
	connect(browseModelBtn_, &QPushButton::clicked,
		this, &Print3dDialog::browseModelFile);
	connect(loadGcodeBtn_, &QPushButton::clicked,
		this, &Print3dDialog::browseGcodeFile);
	connect(browseSlicerBtn_, &QPushButton::clicked,
		this, &Print3dDialog::browseSlicerPath);
	connect(browseProfileBtn_, &QPushButton::clicked,
		this, &Print3dDialog::browseProfilePath);
	connect(detectSlicerBtn_, &QPushButton::clicked,
		this, &Print3dDialog::detectSlicers);
	connect(backendCombo_,
		QOverload<int>::of(&QComboBox::currentIndexChanged),
		this, &Print3dDialog::onBackendChanged);
	connect(filamentPresetCombo_,
		QOverload<int>::of(&QComboBox::currentIndexChanged),
		this, &Print3dDialog::onFilamentPresetChanged);
	connect(sliceBtn_, &QPushButton::clicked,
		this, &Print3dDialog::sliceModel);

	connect(connectBtn_, &QPushButton::clicked, this, [this]() {
		if (printer_.isConnected()) disconnectPrinter();
		else connectPrinter();
	});
	connect(refreshPortsBtn_, &QPushButton::clicked, this, [this]() {
		portCombo_->clear();
		const auto ports = printer_.availablePorts();
		for (const auto &p : ports) portCombo_->addItem(p);
		if (portCombo_->count() == 0)
			appendLog(QStringLiteral("No serial ports found."));
	});
	connect(sendBtn_, &QPushButton::clicked,
		this, &Print3dDialog::sendToPrinter);
	connect(cancelBtn_, &QPushButton::clicked,
		this, &Print3dDialog::cancelPrint);

	// Printer controls
	connect(homeBtn_, &QPushButton::clicked, this, [this]() {
		if (!printer_.isConnected()) return;
		appendLog(QStringLiteral("Homing all axes (G28)\u2026"));
		printer_.home();
	});
	connect(homeXBtn_, &QPushButton::clicked, this, [this]() {
		if (!printer_.isConnected()) return;
		printer_.autoHome(true, false, false);
		appendLog(QStringLiteral("Homing X\u2026"));
	});
	connect(homeYBtn_, &QPushButton::clicked, this, [this]() {
		if (!printer_.isConnected()) return;
		printer_.autoHome(false, true, false);
		appendLog(QStringLiteral("Homing Y\u2026"));
	});
	connect(homeZBtn_, &QPushButton::clicked, this, [this]() {
		if (!printer_.isConnected()) return;
		printer_.autoHome(false, false, true);
		appendLog(QStringLiteral("Homing Z\u2026"));
	});
	connect(bedLevelBtn_, &QPushButton::clicked, this, [this]() {
		if (!printer_.isConnected()) return;
		appendLog(QStringLiteral("Auto bed leveling (G29)\u2026"));
		printer_.sendCommand(QStringLiteral("G29"));
	});
	connect(disableSteppersBtn_, &QPushButton::clicked, this, [this]() {
		if (!printer_.isConnected()) return;
		printer_.disableSteppers();
		appendLog(QStringLiteral("Steppers disabled."));
	});
	connect(preheatBtn_, &QPushButton::clicked,
		this, &Print3dDialog::preheatPrinter);
	connect(cooldownBtn_, &QPushButton::clicked,
		this, &Print3dDialog::cooldownPrinter);
	connect(sendCmdBtn_, &QPushButton::clicked,
		this, &Print3dDialog::sendManualCommand);
	connect(manualCmdEdit_, &QLineEdit::returnPressed,
		this, &Print3dDialog::sendManualCommand);

	// Populate ports on first show
	QTimer::singleShot(0, this, [this]() {
		portCombo_->clear();
		const auto ports = printer_.availablePorts();
		for (const auto &p : ports) portCombo_->addItem(p);
	});

	// Trigger initial backend page
	onBackendChanged(backendCombo_->currentIndex());
}

} // namespace laserapp
