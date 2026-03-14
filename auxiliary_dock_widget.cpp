// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "auxiliary_dock_widget.h"
#include "auxiliary_manager.h"
#include "auxiliary_controller.h"
#include "text_protocol_controller.h"
#include "auxiliary_io_controls_widget.h"
#include "auxiliary_event_bindings_widget.h"
#include "auxiliary_script_widget.h"
#include "aux_script_engine.h"
#include "firmware_uploader.h"

#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QSpinBox>
#include <QTableWidget>
#include <QTimer>
#include <QVBoxLayout>

// ─── Shared styles ──────────────────────────────────────────────────────────

static const char *kSectionHeaderStyle =
	"QPushButton { "
	"  color: rgba(100, 200, 140, 0.75); "
	"  background: rgba(100, 200, 140, 0.08); "
	"  border: none; "
	"  border-bottom: 1px solid rgba(100, 200, 140, 0.15); "
	"  border-radius: 0px; "
	"  padding: 5px 8px; "
	"  font-size: 9px; "
	"  font-weight: 700; "
	"  letter-spacing: 1.2px; "
	"  text-align: left; "
	"} "
	"QPushButton:hover { "
	"  background: rgba(100, 200, 140, 0.14); "
	"}";

static const char *kButtonStyle =
	"QPushButton { "
	"  color: rgba(200, 220, 200, 0.9); "
	"  background: rgba(100, 200, 140, 0.12); "
	"  border: 1px solid rgba(100, 200, 140, 0.25); "
	"  border-radius: 4px; "
	"  padding: 4px 8px; "
	"  font-size: 10px; "
	"  font-weight: 600; "
	"} "
	"QPushButton:hover { "
	"  background: rgba(100, 200, 140, 0.22); "
	"  border: 1px solid rgba(100, 200, 140, 0.4); "
	"  color: #fff; "
	"} "
	"QPushButton:pressed { "
	"  background: rgba(100, 200, 140, 0.3); "
	"} "
	"QPushButton:disabled { "
	"  color: rgba(200, 220, 200, 0.3); "
	"  background: rgba(100, 200, 140, 0.05); "
	"  border: 1px solid rgba(100, 200, 140, 0.1); "
	"}";

static const char *kFieldLabelStyle =
	"QLabel { "
	"  color: rgba(180, 210, 190, 0.7); "
	"  font-size: 10px; "
	"  font-weight: 600; "
	"  background: transparent; "
	"  border: none; "
	"}";

static const char *kInputStyle =
	"QComboBox { "
	"  color: rgba(200, 220, 200, 0.9); "
	"  background: rgba(0, 0, 0, 0.3); "
	"  border: 1px solid rgba(100, 200, 140, 0.25); "
	"  border-radius: 4px; "
	"  padding: 3px 6px; "
	"  font-size: 10px; "
	"} "
	"QComboBox:hover { "
	"  border: 1px solid rgba(100, 200, 140, 0.4); "
	"} "
	"QComboBox:editable { "
	"  background: rgba(0, 0, 0, 0.35); "
	"} "
	"QComboBox QAbstractItemView { "
	"  color: rgba(200, 220, 200, 0.9); "
	"  background: rgba(18, 22, 16, 0.95); "
	"  border: 1px solid rgba(100, 200, 140, 0.3); "
	"  selection-background-color: rgba(100, 200, 140, 0.25); "
	"} "
	"QComboBox QLineEdit { "
	"  color: rgba(200, 220, 200, 0.9); "
	"  background: transparent; "
	"  border: none; "
	"  padding: 0px; "
	"}";

static const char *kListStyle =
	"QListWidget { "
	"  color: rgba(200, 220, 200, 0.85); "
	"  background: rgba(0, 0, 0, 0.25); "
	"  border: 1px solid rgba(100, 200, 140, 0.2); "
	"  border-radius: 4px; "
	"  font-size: 10px; "
	"} "
	"QListWidget::item { "
	"  padding: 3px 6px; "
	"} "
	"QListWidget::item:selected { "
	"  background: rgba(100, 200, 140, 0.2); "
	"  color: #fff; "
	"} "
	"QListWidget::item:hover { "
	"  background: rgba(100, 200, 140, 0.1); "
	"}";

static const char *kStatusStyle =
	"QLabel { "
	"  color: rgba(150, 180, 160, 0.6); "
	"  font-size: 9px; "
	"  background: transparent; "
	"  border: none; "
	"  padding: 2px 0px; "
	"}";

// ─── Helpers ────────────────────────────────────────────────────────────────

static QLabel *makeLabel(const QString &text, QWidget *parent) {
	auto *lbl = new QLabel(text, parent);
	lbl->setStyleSheet(QLatin1String(kFieldLabelStyle));
	return lbl;
}

static QPushButton *makeButton(const QString &text, QWidget *parent) {
	auto *btn = new QPushButton(text, parent);
	btn->setStyleSheet(QLatin1String(kButtonStyle));
	btn->setCursor(Qt::PointingHandCursor);
	return btn;
}

static QPushButton *makeSectionToggle(const QString &text, QWidget *parent) {
	auto *btn = new QPushButton(text, parent);
	btn->setStyleSheet(QLatin1String(kSectionHeaderStyle));
	btn->setCursor(Qt::PointingHandCursor);
	btn->setCheckable(true);
	btn->setChecked(true);
	return btn;
}

// ─── Construction ───────────────────────────────────────────────────────────

AuxiliaryCompartment::AuxiliaryCompartment(laserapp::AuxiliaryManager *manager, QWidget *parent)
	: CanvasCompartment(parent)
	, manager_(manager)
{
	createContent();
	setCompartmentStyle(QStringLiteral("AUXILIARY I/O"), QColor(100, 200, 140), 300, 680);
	setProperty("compartmentIgnoreDismiss", true);

	connect(manager_, &laserapp::AuxiliaryManager::devicesChanged,
			this, &AuxiliaryCompartment::onDevicesChanged);
}

void AuxiliaryCompartment::createContent() {
	auto *layout = contentLayout();
	auto *w = getContentWidget();
	layout->setSpacing(0);
	layout->setContentsMargins(2, 2, 2, 2);

	// Wrap everything in a scroll area for overflow
	auto *scrollArea = new QScrollArea(w);
	scrollArea->setWidgetResizable(true);
	scrollArea->setFrameShape(QFrame::NoFrame);
	scrollArea->setStyleSheet(
		QStringLiteral("QScrollArea { background: transparent; border: none; } "
					   "QScrollBar:vertical { width: 5px; background: transparent; } "
					   "QScrollBar::handle:vertical { background: rgba(100,200,140,0.3); border-radius: 2px; } "
					   "QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height: 0; }"));

	auto *scrollContent = new QWidget;
	scrollContent->setAttribute(Qt::WA_StyledBackground, true);
	scrollContent->setStyleSheet(QStringLiteral("background: transparent;"));
	auto *mainLayout = new QVBoxLayout(scrollContent);
	mainLayout->setContentsMargins(4, 4, 4, 4);
	mainLayout->setSpacing(0);

	// ═══════════════════════════════════════════════════════════════
	// CONNECTION section
	// ═══════════════════════════════════════════════════════════════
	toggleConnectionBtn_ = makeSectionToggle(QStringLiteral("CONNECTION"), w);
	mainLayout->addWidget(toggleConnectionBtn_);

	connectionSection_ = new QWidget(w);
	connectionSection_->setAttribute(Qt::WA_StyledBackground, true);
	connectionSection_->setStyleSheet(QStringLiteral("background: transparent;"));
	auto *connLayout = new QVBoxLayout(connectionSection_);
	connLayout->setContentsMargins(6, 4, 6, 8);
	connLayout->setSpacing(3);

	// Port selector row
	auto *portRow = new QHBoxLayout;
	portRow->setSpacing(4);
	portRow->addWidget(makeLabel(QStringLiteral("Port"), w));
	portCombo_ = new QComboBox(w);
	portCombo_->setStyleSheet(QLatin1String(kInputStyle));
	portCombo_->setMinimumWidth(100);
	portRow->addWidget(portCombo_, 1);
	refreshBtn_ = makeButton(QStringLiteral("Scan"), w);
	refreshBtn_->setFixedWidth(42);
	portRow->addWidget(refreshBtn_);
	connLayout->addLayout(portRow);

	// Baud rate row — editable combo with common rates
	auto *baudRow = new QHBoxLayout;
	baudRow->setSpacing(4);
	baudRow->addWidget(makeLabel(QStringLiteral("Baud"), w));
	baudCombo_ = new QComboBox(w);
	baudCombo_->setEditable(true);
	baudCombo_->setStyleSheet(QLatin1String(kInputStyle));
	baudCombo_->addItems({
		QStringLiteral("9600"),
		QStringLiteral("19200"),
		QStringLiteral("38400"),
		QStringLiteral("57600"),
		QStringLiteral("115200"),
		QStringLiteral("230400"),
		QStringLiteral("250000"),
		QStringLiteral("500000"),
		QStringLiteral("1000000"),
		QStringLiteral("2000000")
	});
	baudCombo_->setCurrentText(QStringLiteral("115200"));
	baudRow->addWidget(baudCombo_, 1);
	connLayout->addLayout(baudRow);

	// Action buttons — 2x2 grid so they fit within 300px
	auto *btnGrid = new QGridLayout;
	btnGrid->setSpacing(3);
	addBtn_ = makeButton(QStringLiteral("Add Device"), w);
	removeBtn_ = makeButton(QStringLiteral("Remove"), w);
	connectBtn_ = makeButton(QStringLiteral("Connect"), w);
	disconnectBtn_ = makeButton(QStringLiteral("Disconnect"), w);
	btnGrid->addWidget(addBtn_, 0, 0);
	btnGrid->addWidget(removeBtn_, 0, 1);
	btnGrid->addWidget(connectBtn_, 1, 0);
	btnGrid->addWidget(disconnectBtn_, 1, 1);
	connLayout->addLayout(btnGrid);

	// Upload firmware button
	uploadFirmwareBtn_ = makeButton(QStringLiteral("Upload Firmware"), w);
	uploadFirmwareBtn_->setToolTip(
		QStringLiteral("Upload AxisGlam auxiliary sketch to Arduino via arduino-cli"));
	connLayout->addWidget(uploadFirmwareBtn_);

	uploadStatusLabel_ = new QLabel(w);
	uploadStatusLabel_->setStyleSheet(QLatin1String(kStatusStyle));
	uploadStatusLabel_->setWordWrap(true);
	uploadStatusLabel_->setVisible(false);
	connLayout->addWidget(uploadStatusLabel_);

	// Device list
	deviceList_ = new QListWidget(w);
	deviceList_->setStyleSheet(QLatin1String(kListStyle));
	deviceList_->setMaximumHeight(72);
	deviceList_->setMinimumHeight(36);
	connLayout->addWidget(deviceList_);

	// Status
	statusLabel_ = new QLabel(QStringLiteral("No devices"), w);
	statusLabel_->setStyleSheet(QLatin1String(kStatusStyle));
	connLayout->addWidget(statusLabel_);

	mainLayout->addWidget(connectionSection_);

	// Wire connection section toggle
	connect(toggleConnectionBtn_, &QPushButton::toggled, connectionSection_, &QWidget::setVisible);

	// ═══════════════════════════════════════════════════════════════
	// I/O CONTROLS section
	// ═══════════════════════════════════════════════════════════════
	toggleIoBtn_ = makeSectionToggle(QStringLiteral("I/O CONTROLS"), w);
	mainLayout->addWidget(toggleIoBtn_);

	ioSection_ = new QWidget(w);
	ioSection_->setAttribute(Qt::WA_StyledBackground, true);
	ioSection_->setStyleSheet(QStringLiteral("background: transparent;"));
	auto *ioLayout = new QVBoxLayout(ioSection_);
	ioLayout->setContentsMargins(2, 2, 2, 4);
	ioLayout->setSpacing(0);

	ioWidget_ = new AuxiliaryIOControlsWidget(manager_, w);
	ioLayout->addWidget(ioWidget_);

	mainLayout->addWidget(ioSection_);
	ioSection_->setVisible(false); // collapsed by default
	toggleIoBtn_->setChecked(false);

	connect(toggleIoBtn_, &QPushButton::toggled, ioSection_, &QWidget::setVisible);

	// ═══════════════════════════════════════════════════════════════
	// SAFETY section
	// ═══════════════════════════════════════════════════════════════
	toggleSafetyBtn_ = makeSectionToggle(QStringLiteral("SAFETY"), w);
	mainLayout->addWidget(toggleSafetyBtn_);

	safetySection_ = new QWidget(w);
	safetySection_->setAttribute(Qt::WA_StyledBackground, true);
	safetySection_->setStyleSheet(QStringLiteral("background: transparent;"));
	auto *safetyLayout = new QVBoxLayout(safetySection_);
	safetyLayout->setContentsMargins(6, 4, 6, 8);
	safetyLayout->setSpacing(3);

	// Interlock table
	interlockTable_ = new QTableWidget(0, 4, w);
	interlockTable_->setHorizontalHeaderLabels(
		{QStringLiteral("Label"), QStringLiteral("Pin"),
		 QStringLiteral("Action"), QStringLiteral("Status")});
	interlockTable_->horizontalHeader()->setStretchLastSection(true);
	interlockTable_->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
	interlockTable_->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
	interlockTable_->horizontalHeader()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
	interlockTable_->horizontalHeader()->setSectionResizeMode(3, QHeaderView::ResizeToContents);
	interlockTable_->verticalHeader()->setVisible(false);
	interlockTable_->setSelectionBehavior(QAbstractItemView::SelectRows);
	interlockTable_->setSelectionMode(QAbstractItemView::SingleSelection);
	interlockTable_->setEditTriggers(QAbstractItemView::NoEditTriggers);
	interlockTable_->setMaximumHeight(100);
	interlockTable_->setStyleSheet(
		QStringLiteral("QTableWidget { "
			"  color: rgba(200, 220, 200, 0.85); "
			"  background: rgba(0, 0, 0, 0.25); "
			"  border: 1px solid rgba(100, 200, 140, 0.2); "
			"  border-radius: 4px; "
			"  font-size: 10px; "
			"  gridline-color: rgba(100, 200, 140, 0.1); "
			"} "
			"QHeaderView::section { "
			"  color: rgba(100, 200, 140, 0.7); "
			"  background: rgba(100, 200, 140, 0.08); "
			"  border: none; "
			"  border-bottom: 1px solid rgba(100, 200, 140, 0.15); "
			"  font-size: 9px; font-weight: 600; "
			"  padding: 2px 4px; "
			"} "
			"QTableWidget::item:selected { "
			"  background: rgba(100, 200, 140, 0.2); "
			"}"));
	safetyLayout->addWidget(interlockTable_);

	// Add/Remove buttons
	auto *safetyBtnRow = new QHBoxLayout;
	safetyBtnRow->setSpacing(3);
	addInterlockBtn_ = makeButton(QStringLiteral("Add"), w);
	addInterlockBtn_->setFixedWidth(52);
	safetyBtnRow->addWidget(addInterlockBtn_);
	removeInterlockBtn_ = makeButton(QStringLiteral("Remove"), w);
	removeInterlockBtn_->setFixedWidth(56);
	safetyBtnRow->addWidget(removeInterlockBtn_);
	safetyBtnRow->addStretch();
	safetyLayout->addLayout(safetyBtnRow);

	mainLayout->addWidget(safetySection_);
	safetySection_->setVisible(false);
	toggleSafetyBtn_->setChecked(false);

	connect(toggleSafetyBtn_, &QPushButton::toggled, safetySection_, &QWidget::setVisible);
	connect(addInterlockBtn_, &QPushButton::clicked, this, &AuxiliaryCompartment::onAddInterlock);
	connect(removeInterlockBtn_, &QPushButton::clicked, this, &AuxiliaryCompartment::onRemoveInterlock);
	connect(manager_, &laserapp::AuxiliaryManager::interlocksChanged,
			this, &AuxiliaryCompartment::refreshInterlockTable);
	connect(manager_, &laserapp::AuxiliaryManager::interlockTripped,
			this, &AuxiliaryCompartment::onInterlockTripped);
	connect(manager_, &laserapp::AuxiliaryManager::interlockCleared,
			this, &AuxiliaryCompartment::onInterlockCleared);

	// ═══════════════════════════════════════════════════════════════
	// EVENT BINDINGS section
	// ═══════════════════════════════════════════════════════════════
	toggleBindingsBtn_ = makeSectionToggle(QStringLiteral("EVENT BINDINGS"), w);
	mainLayout->addWidget(toggleBindingsBtn_);

	bindingsSection_ = new QWidget(w);
	bindingsSection_->setAttribute(Qt::WA_StyledBackground, true);
	bindingsSection_->setStyleSheet(QStringLiteral("background: transparent;"));
	auto *bindLayout = new QVBoxLayout(bindingsSection_);
	bindLayout->setContentsMargins(2, 2, 2, 4);
	bindLayout->setSpacing(0);

	bindWidget_ = new AuxiliaryEventBindingsWidget(manager_, w);
	bindLayout->addWidget(bindWidget_);

	mainLayout->addWidget(bindingsSection_);
	bindingsSection_->setVisible(false); // collapsed by default
	toggleBindingsBtn_->setChecked(false);

	connect(toggleBindingsBtn_, &QPushButton::toggled, bindingsSection_, &QWidget::setVisible);

	// ═══════════════════════════════════════════════════════════════
	// SCRIPTING section
	// ═══════════════════════════════════════════════════════════════
	toggleScriptBtn_ = makeSectionToggle(QStringLiteral("SCRIPTING"), w);
	mainLayout->addWidget(toggleScriptBtn_);

	scriptSection_ = new QWidget(w);
	scriptSection_->setAttribute(Qt::WA_StyledBackground, true);
	scriptSection_->setStyleSheet(QStringLiteral("background: transparent;"));
	auto *scriptLayout = new QVBoxLayout(scriptSection_);
	scriptLayout->setContentsMargins(2, 2, 2, 4);
	scriptLayout->setSpacing(0);

	scriptWidget_ = new AuxiliaryScriptWidget(manager_->scriptEngine(), w);
	scriptLayout->addWidget(scriptWidget_);

	mainLayout->addWidget(scriptSection_);
	scriptSection_->setVisible(false); // collapsed by default
	toggleScriptBtn_->setChecked(false);

	connect(toggleScriptBtn_, &QPushButton::toggled, scriptSection_, &QWidget::setVisible);

	// ═══════════════════════════════════════════════════════════════
	// TERMINAL section
	// ═══════════════════════════════════════════════════════════════
	toggleTerminalBtn_ = makeSectionToggle(QStringLiteral("TERMINAL"), w);
	mainLayout->addWidget(toggleTerminalBtn_);

	terminalSection_ = new QWidget(w);
	terminalSection_->setAttribute(Qt::WA_StyledBackground, true);
	terminalSection_->setStyleSheet(QStringLiteral("background: transparent;"));
	auto *termLayout = new QVBoxLayout(terminalSection_);
	termLayout->setContentsMargins(6, 4, 6, 8);
	termLayout->setSpacing(3);

	// Console output
	terminalConsole_ = new QPlainTextEdit(w);
	terminalConsole_->setReadOnly(true);
	terminalConsole_->setMaximumBlockCount(200);
	terminalConsole_->setStyleSheet(
		QStringLiteral("QPlainTextEdit { "
			"  color: rgba(100, 200, 140, 0.85); "
			"  background: rgba(0, 0, 0, 0.5); "
			"  border: 1px solid rgba(100, 200, 140, 0.15); "
			"  border-radius: 4px; "
			"  font-size: 10px; "
			"  padding: 4px; "
			"  selection-background-color: rgba(100, 200, 140, 0.25); "
			"} "
			"QScrollBar:vertical { width: 5px; background: transparent; } "
			"QScrollBar::handle:vertical { background: rgba(100,200,140,0.25); border-radius: 2px; } "
			"QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height: 0; }"));
	QFont termFont(QStringLiteral("Consolas, Courier New, monospace"));
	termFont.setPointSize(8);
	termFont.setStyleHint(QFont::Monospace);
	terminalConsole_->setFont(termFont);
	terminalConsole_->setMinimumHeight(80);
	terminalConsole_->setMaximumHeight(160);
	termLayout->addWidget(terminalConsole_);

	// Input row
	auto *termInputRow = new QHBoxLayout;
	termInputRow->setSpacing(3);
	terminalInput_ = new QLineEdit(w);
	terminalInput_->setPlaceholderText(QStringLiteral("Type command..."));
	terminalInput_->setStyleSheet(
		QStringLiteral("QLineEdit { "
			"  color: rgba(200, 220, 200, 0.9); "
			"  background: rgba(0, 0, 0, 0.35); "
			"  border: 1px solid rgba(100, 200, 140, 0.25); "
			"  border-radius: 4px; "
			"  padding: 3px 6px; "
			"  font-size: 10px; "
			"} "
			"QLineEdit:focus { "
			"  border: 1px solid rgba(100, 200, 140, 0.5); "
			"}"));
	QFont inputFont(QStringLiteral("Consolas, Courier New, monospace"));
	inputFont.setPointSize(9);
	inputFont.setStyleHint(QFont::Monospace);
	terminalInput_->setFont(inputFont);
	termInputRow->addWidget(terminalInput_, 1);

	terminalSendBtn_ = makeButton(QStringLiteral("Send"), w);
	terminalSendBtn_->setFixedWidth(42);
	termInputRow->addWidget(terminalSendBtn_);

	terminalClearBtn_ = makeButton(QStringLiteral("Clear"), w);
	terminalClearBtn_->setFixedWidth(42);
	termInputRow->addWidget(terminalClearBtn_);

	termLayout->addLayout(termInputRow);

	mainLayout->addWidget(terminalSection_);
	terminalSection_->setVisible(false);
	toggleTerminalBtn_->setChecked(false);

	connect(toggleTerminalBtn_, &QPushButton::toggled, terminalSection_, &QWidget::setVisible);
	connect(terminalSendBtn_, &QPushButton::clicked, this, &AuxiliaryCompartment::onTerminalSend);
	connect(terminalClearBtn_, &QPushButton::clicked, this, &AuxiliaryCompartment::onTerminalClear);
	connect(terminalInput_, &QLineEdit::returnPressed, this, &AuxiliaryCompartment::onTerminalSend);

	mainLayout->addStretch();

	scrollArea->setWidget(scrollContent);
	layout->addWidget(scrollArea);

	// Wire button signals
	connect(refreshBtn_, &QPushButton::clicked, this, &AuxiliaryCompartment::refreshPortList);
	connect(addBtn_, &QPushButton::clicked, this, &AuxiliaryCompartment::onAddDevice);
	connect(removeBtn_, &QPushButton::clicked, this, &AuxiliaryCompartment::onRemoveDevice);
	connect(connectBtn_, &QPushButton::clicked, this, &AuxiliaryCompartment::onConnectDevice);
	connect(disconnectBtn_, &QPushButton::clicked, this, &AuxiliaryCompartment::onDisconnectDevice);
	connect(uploadFirmwareBtn_, &QPushButton::clicked, this, &AuxiliaryCompartment::onUploadFirmware);

	// Connect device list selection to I/O controls
	connect(deviceList_, &QListWidget::currentRowChanged, ioWidget_,
			&AuxiliaryIOControlsWidget::setCurrentDeviceIndex);

	// Initial state
	refreshPortList();
	updateConnectionState();
}

// ─── Port list ──────────────────────────────────────────────────────────────

void AuxiliaryCompartment::refreshPortList() {
	portCombo_->clear();
	const QStringList ports = laserapp::AuxiliaryManager::availableSerialPorts();
	for (const QString &p : ports) {
		const int parenIdx = p.indexOf('(');
		const QString portName = (parenIdx > 0) ? p.left(parenIdx).trimmed() : p;
		portCombo_->addItem(p, portName);
	}
	if (portCombo_->count() == 0) {
		portCombo_->addItem(QStringLiteral("(no ports found)"));
	}
}

// ─── Device management ──────────────────────────────────────────────────────

void AuxiliaryCompartment::onAddDevice() {
	if (portCombo_->count() == 0 || portCombo_->currentData().isNull()) {
		return;
	}
	const QString portName = portCombo_->currentData().toString();
	bool ok = false;
	const int baud = baudCombo_->currentText().trimmed().toInt(&ok);
	if (!ok || baud < 300) return;

	auto *tpc = new laserapp::TextProtocolController;
	tpc->setPortName(portName);
	tpc->setBaudRate(baud);
	manager_->addDevice(tpc);
}

void AuxiliaryCompartment::onRemoveDevice() {
	const int idx = deviceList_->currentRow();
	if (idx < 0) return;
	manager_->removeDevice(idx);
}

void AuxiliaryCompartment::onConnectDevice() {
	const int idx = deviceList_->currentRow();
	if (idx < 0) return;
	auto *dev = manager_->deviceAt(idx);
	if (!dev || dev->isConnected()) return;
	if (!dev->connectDevice()) {
		statusLabel_->setText(QStringLiteral("Handshake failed - firmware may need uploading"));
		statusLabel_->setStyleSheet(
			QStringLiteral("QLabel { color: rgba(255, 180, 80, 0.9); font-size: 9px; "
						   "background: transparent; border: none; }"));
		const auto reply = QMessageBox::question(this,
			QStringLiteral("Connection Failed"),
			QStringLiteral("The device did not respond to the handshake.\n\n"
						   "This usually means the AxisGlam auxiliary firmware "
						   "has not been uploaded yet.\n\n"
						   "Would you like to upload the firmware now?\n"
						   "(Requires arduino-cli to be installed)"),
			QMessageBox::Yes | QMessageBox::No, QMessageBox::Yes);
		if (reply == QMessageBox::Yes) {
			onUploadFirmware();
		}
	} else {
		updateConnectionState();
	}
}

void AuxiliaryCompartment::onDisconnectDevice() {
	const int idx = deviceList_->currentRow();
	if (idx < 0) return;
	auto *dev = manager_->deviceAt(idx);
	if (!dev) return;
	dev->disconnectDevice();
	updateConnectionState();
}

void AuxiliaryCompartment::onDevicesChanged() {
	deviceList_->clear();
	for (int i = 0; i < manager_->deviceCount(); ++i) {
		auto *dev = manager_->deviceAt(i);
		const QString label = QStringLiteral("%1 [%2]")
			.arg(dev->deviceName())
			.arg(dev->isConnected() ? QStringLiteral("Connected") : QStringLiteral("Disconnected"));
		deviceList_->addItem(label);
	}
	updateConnectionState();
}

void AuxiliaryCompartment::updateConnectionState() {
	const int idx = deviceList_->currentRow();
	const bool hasDevice = (idx >= 0 && idx < manager_->deviceCount());
	const bool isConn = hasDevice && manager_->deviceAt(idx)->isConnected();

	removeBtn_->setEnabled(hasDevice);
	connectBtn_->setEnabled(hasDevice && !isConn);
	disconnectBtn_->setEnabled(hasDevice && isConn);

	if (manager_->deviceCount() == 0) {
		statusLabel_->setText(QStringLiteral("No devices added"));
		statusLabel_->setStyleSheet(QLatin1String(kStatusStyle));
	} else if (isConn) {
		statusLabel_->setText(QStringLiteral("Connected: %1").arg(manager_->deviceAt(idx)->deviceName()));
		statusLabel_->setStyleSheet(
			QStringLiteral("QLabel { color: rgba(100, 220, 120, 0.9); font-size: 9px; "
						   "background: transparent; border: none; }"));
	} else {
		statusLabel_->setText(QStringLiteral("%1 device(s), none connected").arg(manager_->deviceCount()));
		statusLabel_->setStyleSheet(
			QStringLiteral("QLabel { color: rgba(220, 200, 100, 0.7); font-size: 9px; "
						   "background: transparent; border: none; }"));
	}
}

// ─── Firmware upload ────────────────────────────────────────────────────────

void AuxiliaryCompartment::onUploadFirmware() {
	if (portCombo_->count() == 0 || portCombo_->currentData().isNull()) return;
	const QString portName = portCombo_->currentData().toString();

	// Disconnect any active device on this port (upload needs exclusive access)
	bool wasConnected = false;
	for (int i = 0; i < manager_->deviceCount(); ++i) {
		auto *dev = manager_->deviceAt(i);
		if (auto *tpc = qobject_cast<laserapp::TextProtocolController *>(dev)) {
			if (tpc->portName() == portName && tpc->isConnected()) {
				tpc->disconnectDevice();
				wasConnected = true;
			}
		}
	}

	if (!uploader_) {
		uploader_ = new laserapp::FirmwareUploader(this);
		connect(uploader_, &laserapp::FirmwareUploader::progressMessage,
				this, [this](const QString &msg) {
					uploadStatusLabel_->setText(msg);
					uploadStatusLabel_->setVisible(true);
				});
		connect(uploader_, &laserapp::FirmwareUploader::uploadSucceeded,
				this, &AuxiliaryCompartment::onUploadSucceeded);
		connect(uploader_, &laserapp::FirmwareUploader::uploadFailed,
				this, &AuxiliaryCompartment::onUploadFailed);
	}

	uploadFirmwareBtn_->setEnabled(false);
	uploadFirmwareBtn_->setText(QStringLiteral("Uploading..."));

	// Delay after disconnect to let Windows fully release the COM port handle
	const int delay = wasConnected ? 1000 : 0;
	QTimer::singleShot(delay, this, [this, portName]() {
		uploader_->startUpload(portName);
	});
}

void AuxiliaryCompartment::onUploadSucceeded() {
	uploadFirmwareBtn_->setEnabled(true);
	uploadFirmwareBtn_->setText(QStringLiteral("Upload Firmware"));
	uploadStatusLabel_->setText(QStringLiteral("Upload complete! Reconnecting..."));
	uploadStatusLabel_->setStyleSheet(
		QStringLiteral("QLabel { color: rgba(100, 220, 120, 0.9); font-size: 9px; "
					   "background: transparent; border: none; }"));

	// Wait for Arduino to reboot after upload, then auto-connect
	QTimer::singleShot(2500, this, [this]() {
		const int idx = deviceList_->currentRow();
		if (idx >= 0 && idx < manager_->deviceCount()) {
			auto *dev = manager_->deviceAt(idx);
			if (dev && !dev->isConnected()) {
				if (dev->connectDevice()) {
					updateConnectionState();
					uploadStatusLabel_->setText(QStringLiteral("Firmware uploaded and connected!"));
				} else {
					uploadStatusLabel_->setText(
						QStringLiteral("Uploaded OK but reconnect failed. Try manually."));
					uploadStatusLabel_->setStyleSheet(
						QStringLiteral("QLabel { color: rgba(220, 200, 100, 0.7); font-size: 9px; "
									   "background: transparent; border: none; }"));
				}
			}
		} else {
			// No device in list yet — auto-add one
			onAddDevice();
			const int newIdx = manager_->deviceCount() - 1;
			if (newIdx >= 0) {
				deviceList_->setCurrentRow(newIdx);
				auto *dev = manager_->deviceAt(newIdx);
				if (dev && dev->connectDevice()) {
					updateConnectionState();
					uploadStatusLabel_->setText(QStringLiteral("Firmware uploaded and connected!"));
				}
			}
		}
	});
}

void AuxiliaryCompartment::onUploadFailed(const QString &error) {
	uploadFirmwareBtn_->setEnabled(true);
	uploadFirmwareBtn_->setText(QStringLiteral("Upload Firmware"));
	uploadStatusLabel_->setText(QStringLiteral("Upload failed"));
	uploadStatusLabel_->setStyleSheet(
		QStringLiteral("QLabel { color: rgba(255, 100, 100, 0.9); font-size: 9px; "
					   "background: transparent; border: none; }"));
	uploadStatusLabel_->setVisible(true);

	QMessageBox::warning(this, QStringLiteral("Firmware Upload Failed"), error);
}

// ─── Terminal ────────────────────────────────────────────────────────────────

void AuxiliaryCompartment::onTerminalSend() {
	const QString cmd = terminalInput_->text().trimmed();
	if (cmd.isEmpty()) return;

	const int idx = deviceList_->currentRow();
	if (idx < 0 || idx >= manager_->deviceCount()) {
		terminalConsole_->appendPlainText(QStringLiteral("No device selected"));
		return;
	}
	auto *dev = manager_->deviceAt(idx);
	if (!dev || !dev->isConnected()) {
		terminalConsole_->appendPlainText(QStringLiteral("Device not connected"));
		return;
	}

	terminalConsole_->appendPlainText(QStringLiteral("> %1").arg(cmd));
	terminalInput_->clear();

	const QString resp = dev->sendCommand(cmd);
	terminalConsole_->appendPlainText(QStringLiteral("< %1").arg(resp));
}

void AuxiliaryCompartment::onTerminalClear() {
	terminalConsole_->clear();
}

// ─── Safety Interlocks ──────────────────────────────────────────────────────

void AuxiliaryCompartment::onAddInterlock() {
	// Build a small dialog for interlock configuration
	QDialog dlg(this);
	dlg.setWindowTitle(QStringLiteral("Add Safety Interlock"));
	dlg.setStyleSheet(
		QStringLiteral("QDialog { background: rgba(25, 30, 22, 0.98); } "
			"QLabel { color: rgba(200, 220, 200, 0.8); font-size: 10px; } "
			"QLineEdit, QComboBox, QSpinBox { "
			"  color: rgba(200, 220, 200, 0.9); "
			"  background: rgba(0, 0, 0, 0.3); "
			"  border: 1px solid rgba(100, 200, 140, 0.25); "
			"  border-radius: 3px; padding: 3px 6px; font-size: 10px; "
			"} "
			"QComboBox QAbstractItemView { "
			"  color: rgba(200, 220, 200, 0.9); "
			"  background: rgba(30, 30, 30, 0.95); "
			"  border: 1px solid rgba(100, 200, 140, 0.3); "
			"}"));

	auto *form = new QFormLayout(&dlg);

	auto *labelEdit = new QLineEdit(&dlg);
	labelEdit->setPlaceholderText(QStringLiteral("e.g. Door Switch"));
	form->addRow(QStringLiteral("Label:"), labelEdit);

	auto *pinSpin = new QSpinBox(&dlg);
	pinSpin->setRange(2, 13);
	pinSpin->setValue(2);
	form->addRow(QStringLiteral("Pin:"), pinSpin);

	auto *deviceCombo = new QComboBox(&dlg);
	for (int i = 0; i < manager_->deviceCount(); ++i) {
		deviceCombo->addItem(manager_->deviceAt(i)->deviceName(), i);
	}
	form->addRow(QStringLiteral("Device:"), deviceCombo);

	auto *condCombo = new QComboBox(&dlg);
	condCombo->addItem(QStringLiteral("LOW = Unsafe"), 0);
	condCombo->addItem(QStringLiteral("HIGH = Unsafe"), 1);
	form->addRow(QStringLiteral("Condition:"), condCombo);

	auto *actionCombo = new QComboBox(&dlg);
	actionCombo->addItem(QStringLiteral("Warn"));
	actionCombo->addItem(QStringLiteral("Pause Job"));
	actionCombo->addItem(QStringLiteral("Abort Job"));
	form->addRow(QStringLiteral("Action:"), actionCombo);

	auto *buttons = new QDialogButtonBox(
		QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
	form->addRow(buttons);
	connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
	connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);

	if (dlg.exec() != QDialog::Accepted) return;
	if (labelEdit->text().trimmed().isEmpty()) return;

	laserapp::SafetyInterlock il;
	il.label = labelEdit->text().trimmed();
	il.pin = pinSpin->value();
	il.deviceIndex = deviceCombo->currentData().toInt();
	il.unsafeValue = condCombo->currentData().toInt();
	il.action = static_cast<laserapp::SafetyInterlock::Action>(actionCombo->currentIndex());
	il.enabled = true;
	manager_->addInterlock(il);
}

void AuxiliaryCompartment::onRemoveInterlock() {
	const int row = interlockTable_->currentRow();
	if (row < 0) return;
	manager_->removeInterlock(row);
}

void AuxiliaryCompartment::refreshInterlockTable() {
	interlockTable_->setRowCount(0);
	const auto &ils = manager_->interlocks();
	interlockTable_->setRowCount(ils.size());
	for (int i = 0; i < ils.size(); ++i) {
		const auto &il = ils[i];
		interlockTable_->setItem(i, 0, new QTableWidgetItem(il.label));
		interlockTable_->setItem(i, 1, new QTableWidgetItem(QStringLiteral("D%1").arg(il.pin)));

		QString actionStr;
		switch (il.action) {
		case laserapp::SafetyInterlock::Warn:  actionStr = QStringLiteral("Warn"); break;
		case laserapp::SafetyInterlock::Pause: actionStr = QStringLiteral("Pause"); break;
		case laserapp::SafetyInterlock::Abort: actionStr = QStringLiteral("Abort"); break;
		}
		interlockTable_->setItem(i, 2, new QTableWidgetItem(actionStr));

		auto *statusItem = new QTableWidgetItem(il.tripped ? QStringLiteral("TRIPPED") : QStringLiteral("OK"));
		statusItem->setForeground(il.tripped
			? QColor(255, 100, 100)
			: QColor(100, 220, 120));
		interlockTable_->setItem(i, 3, statusItem);
	}
}

void AuxiliaryCompartment::onInterlockTripped(int index, const QString &label) {
	Q_UNUSED(label);
	// Update the specific row status
	if (index >= 0 && index < interlockTable_->rowCount()) {
		auto *item = interlockTable_->item(index, 3);
		if (item) {
			item->setText(QStringLiteral("TRIPPED"));
			item->setForeground(QColor(255, 100, 100));
		}
	}
}

void AuxiliaryCompartment::onInterlockCleared(int index, const QString &label) {
	Q_UNUSED(label);
	if (index >= 0 && index < interlockTable_->rowCount()) {
		auto *item = interlockTable_->item(index, 3);
		if (item) {
			item->setText(QStringLiteral("OK"));
			item->setForeground(QColor(100, 220, 120));
		}
	}
}
