// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "machine_editor_compartment.h"
#include "machine_profile_editor.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QScrollArea>
#include <QPushButton>
#include <QMessageBox>
#include <QLabel>
#include <QTcpSocket>
#if defined(LASERAPP_USE_QT_SERIALPORT) && LASERAPP_USE_QT_SERIALPORT
#include <QSerialPort>
#endif
#include <QTimer>

MachineEditorCompartment::MachineEditorCompartment(QWidget *parent)
	: CanvasCompartment(parent) {
	setCompartmentStyle(QStringLiteral("MACHINE EDITOR"), QColor(102, 187, 106), 420, 580);
	createContent();
}

MachineEditorCompartment::~MachineEditorCompartment() = default;

void MachineEditorCompartment::createContent() {
	QVBoxLayout *mainLayout = qobject_cast<QVBoxLayout*>(contentLayout());
	if (!mainLayout) return;

	profileEditor_ = new MachineProfileEditor(this);
	profileEditor_->setAccentColor(QColor(102, 187, 106));

	auto *scrollArea = new QScrollArea(this);
	scrollArea->setWidgetResizable(true);
	scrollArea->setFrameShape(QFrame::NoFrame);
	scrollArea->setStyleSheet(QStringLiteral(
		"QScrollArea { background: transparent; border: none; }"
		"QScrollBar:vertical { width: 8px; background: rgba(0,0,0,0.2); border-radius: 4px; }"
		"QScrollBar::handle:vertical { background: rgba(102,187,106,0.4); border-radius: 4px; }"));
	scrollArea->setWidget(profileEditor_);
	scrollArea->setMinimumHeight(350);
	mainLayout->addWidget(scrollArea, 1);

	// Action buttons
	auto *btnLayout = new QHBoxLayout();
	btnLayout->setSpacing(8);

	saveBtn_ = new QPushButton(QStringLiteral("\xe2\x9c\x93 Save Changes"));
	saveBtn_->setMinimumHeight(36);
	saveBtn_->setStyleSheet(QStringLiteral(
		"QPushButton { background-color: rgba(102,187,106,0.2); color: #66BB6A; "
		"border: 1px solid rgba(102,187,106,0.4); border-radius: 4px; "
		"font-weight: 700; font-size: 9pt; padding: 8px 16px; }"
		"QPushButton:hover { background-color: rgba(102,187,106,0.3); border-color: #66BB6A; }"
		"QPushButton:pressed { background-color: rgba(102,187,106,0.4); }"
	));
	saveBtn_->setToolTip(QStringLiteral("Save machine profile changes"));
	saveBtn_->setShortcut(QKeySequence::Save);
	connect(saveBtn_, &QPushButton::clicked, this, &MachineEditorCompartment::onSaveChanges);

	cancelBtn_ = new QPushButton(QStringLiteral("\xe2\x9c\x96 Cancel"));
	cancelBtn_->setMinimumHeight(36);
	cancelBtn_->setStyleSheet(QStringLiteral(
		"QPushButton { background-color: rgba(239,83,80,0.15); color: #EF5350; "
		"border: 1px solid rgba(239,83,80,0.3); border-radius: 4px; "
		"font-weight: 600; font-size: 9pt; padding: 8px 16px; }"
		"QPushButton:hover { background-color: rgba(239,83,80,0.25); border-color: #EF5350; }"
		"QPushButton:pressed { background-color: rgba(239,83,80,0.35); }"
	));
	cancelBtn_->setToolTip(QStringLiteral("Discard changes and revert"));
	cancelBtn_->setShortcut(QKeySequence(Qt::Key_Escape));
	connect(cancelBtn_, &QPushButton::clicked, this, &MachineEditorCompartment::onCancelChanges);

	btnLayout->addWidget(saveBtn_);
	btnLayout->addWidget(cancelBtn_);
	mainLayout->addLayout(btnLayout);

	// Extra tools row
	auto *toolsRow = new QHBoxLayout();
	toolsRow->setSpacing(8);

	testConnBtn_ = new QPushButton(QStringLiteral("Test Connection"));
	testConnBtn_->setMinimumHeight(30);
	testConnBtn_->setStyleSheet(QStringLiteral(
		"QPushButton { background-color: rgba(100,200,255,0.15); color: #64B5F6; "
		"border: 1px solid rgba(100,200,255,0.3); border-radius: 4px; "
		"font-weight: 600; font-size: 9pt; padding: 6px 12px; }"
		"QPushButton:hover { background-color: rgba(100,200,255,0.25); }"));
	testConnBtn_->setToolTip(QStringLiteral("Test connection to machine via configured port"));
	connect(testConnBtn_, &QPushButton::clicked, this, &MachineEditorCompartment::onTestConnection);
	toolsRow->addWidget(testConnBtn_);

	cloneBtn_ = new QPushButton(QStringLiteral("Clone Machine"));
	cloneBtn_->setMinimumHeight(30);
	cloneBtn_->setStyleSheet(QStringLiteral(
		"QPushButton { background-color: rgba(255,180,50,0.15); color: #FFB74D; "
		"border: 1px solid rgba(255,180,50,0.3); border-radius: 4px; "
		"font-weight: 600; font-size: 9pt; padding: 6px 12px; }"
		"QPushButton:hover { background-color: rgba(255,180,50,0.25); }"));
	cloneBtn_->setToolTip(QStringLiteral("Create a copy of this machine profile"));
	connect(cloneBtn_, &QPushButton::clicked, this, &MachineEditorCompartment::onCloneMachine);
	toolsRow->addWidget(cloneBtn_);

	deleteBtn_ = new QPushButton(QStringLiteral("Delete Machine"));
	deleteBtn_->setMinimumHeight(30);
	deleteBtn_->setStyleSheet(QStringLiteral(
		"QPushButton { background-color: rgba(239,83,80,0.15); color: #EF5350; "
		"border: 1px solid rgba(239,83,80,0.3); border-radius: 4px; "
		"font-weight: 600; font-size: 9pt; padding: 6px 12px; }"
		"QPushButton:hover { background-color: rgba(239,83,80,0.3); border-color: #EF5350; }"
		"QPushButton:pressed { background-color: rgba(239,83,80,0.45); }"));
	deleteBtn_->setToolTip(QStringLiteral("Permanently delete this machine profile"));
	connect(deleteBtn_, &QPushButton::clicked, this, &MachineEditorCompartment::onDeleteMachine);
	toolsRow->addWidget(deleteBtn_);

	mainLayout->addLayout(toolsRow);

	testResultLabel_ = new QLabel();
	testResultLabel_->setWordWrap(true);
	testResultLabel_->setStyleSheet(QStringLiteral(
		"QLabel { color: rgba(200,200,210,0.7); font-size: 9pt; padding: 4px; }"));
	mainLayout->addWidget(testResultLabel_);

	// Dirty-state tracking
	connect(profileEditor_, &MachineProfileEditor::profileModified,
	        this, &MachineEditorCompartment::markDirty);
}

void MachineEditorCompartment::loadMachine(const QString &machineName) {
	isNewMachine_ = false;
	editingMachineName_ = machineName;
	auto profile = ProfilesManager::instance().machineByName(machineName);
	profileEditor_->loadProfile(profile);
	resetDirty();
}

void MachineEditorCompartment::newMachine() {
	isNewMachine_ = true;
	editingMachineName_.clear();
	ProfilesManager::MachineProfile blank;
	blank.workspaceWidthMm = 400;
	blank.workspaceHeightMm = 400;
	profileEditor_->loadProfile(blank);
	resetDirty();
}

void MachineEditorCompartment::setPrefilledData(const QString &name, const QString &type, const QString &port) {
	isNewMachine_ = true;
	editingMachineName_.clear();

	ProfilesManager::MachineProfile prefilled;
	prefilled.name = name;
	prefilled.workspaceWidthMm = 400;
	prefilled.workspaceHeightMm = 400;

	QJsonObject ex;
	ex.insert(QStringLiteral("machineType"), type);

	if (!port.isEmpty()) {
		const bool isNetwork = port.contains('.') || port.contains(':');
		if (isNetwork) {
			ex.insert(QStringLiteral("connectionType"), QStringLiteral("wifi"));
			QString host = port;
			int portNum = 8080;
			const int colonIdx = port.lastIndexOf(':');
			if (colonIdx > 0) {
				host = port.left(colonIdx).trimmed();
				portNum = port.mid(colonIdx + 1).toInt();
				if (portNum <= 0) portNum = 8080;
			}
			ex.insert(QStringLiteral("wifiHost"), host);
			ex.insert(QStringLiteral("wifiPort"), portNum);
		} else {
			ex.insert(QStringLiteral("connectionType"), QStringLiteral("usb"));
			prefilled.serialPort = port;
		}
	}

	prefilled.extras = ex;
	profileEditor_->loadProfile(prefilled);
}

void MachineEditorCompartment::onSaveChanges() {
	auto profile = profileEditor_->collectProfile();

	if (profile.name.isEmpty()) {
		QMessageBox::warning(this, QStringLiteral("Invalid Name"),
							 QStringLiteral("Machine name cannot be empty."));
		return;
	}

	if (isNewMachine_) {
		const auto existing = ProfilesManager::instance().machineByName(profile.name);
		if (!existing.name.isEmpty()) {
			auto answer = QMessageBox::question(this, QStringLiteral("Machine Exists"),
				QStringLiteral("A machine named '%1' already exists. Overwrite?").arg(profile.name),
				QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
			if (answer != QMessageBox::Yes) return;
		}
		ProfilesManager::instance().addMachine(profile);
	} else {
		if (!editingMachineName_.isEmpty() && editingMachineName_ != profile.name) {
			ProfilesManager::instance().removeMachine(editingMachineName_);
		}
		ProfilesManager::instance().addMachine(profile);
	}

	resetDirty();
	emit machinesSaved(profile.name);
	hide();
}

void MachineEditorCompartment::onCancelChanges() {
	if (isDirty_) {
		auto answer = QMessageBox::question(this, QStringLiteral("Unsaved Changes"),
			QStringLiteral("You have unsaved changes. Discard them?"),
			QMessageBox::Discard | QMessageBox::Cancel, QMessageBox::Cancel);
		if (answer != QMessageBox::Discard) return;
	}
	resetDirty();
	emit editCancelled();
	hide();
}

void MachineEditorCompartment::onTestConnection() {
	auto profile = profileEditor_->collectProfile();

	const bool hasWifi = profile.extras.contains(QStringLiteral("wifiHost"))
	                     && !profile.extras[QStringLiteral("wifiHost")].toString().isEmpty();
	const bool hasSerial = !profile.serialPort.isEmpty();

	if (!hasWifi && !hasSerial) {
		testResultLabel_->setText(QStringLiteral("No connection configured \xe2\x80\x94 set a serial port or WiFi host."));
		testResultLabel_->setStyleSheet(QStringLiteral(
			"QLabel { color: rgba(255,150,100,0.85); font-size: 9pt; padding: 4px; }"));
		return;
	}

	testConnBtn_->setEnabled(false);

	if (hasWifi) {
		// --- TCP / WiFi test ---
		const QString host = profile.extras[QStringLiteral("wifiHost")].toString();
		const int port = profile.extras.value(QStringLiteral("wifiPort")).toInt(8080);

		testResultLabel_->setText(QStringLiteral("Testing TCP connection to %1:%2\xe2\x80\xa6").arg(host).arg(port));
		testResultLabel_->setStyleSheet(QStringLiteral(
			"QLabel { color: rgba(100,200,255,0.85); font-size: 9pt; padding: 4px; }"));

		auto *socket = new QTcpSocket(this);
		connect(socket, &QTcpSocket::connected, this, [this, socket]() {
			testResultLabel_->setText(QStringLiteral("\xe2\x9c\x93 Connected successfully"));
			testResultLabel_->setStyleSheet(QStringLiteral(
				"QLabel { color: rgba(102,187,106,0.95); font-size: 9pt; padding: 4px; font-weight: bold; }"));
			testConnBtn_->setEnabled(true);
			socket->deleteLater();
		});
		connect(socket, &QTcpSocket::errorOccurred, this,
		        [this, socket](QAbstractSocket::SocketError) {
			testResultLabel_->setText(QStringLiteral("\xe2\x9c\x97 Connection failed: %1").arg(socket->errorString()));
			testResultLabel_->setStyleSheet(QStringLiteral(
				"QLabel { color: rgba(239,83,80,0.95); font-size: 9pt; padding: 4px; font-weight: bold; }"));
			testConnBtn_->setEnabled(true);
			socket->deleteLater();
		});
		socket->connectToHost(host, static_cast<quint16>(port));
		QTimer::singleShot(3000, socket, [this, socket]() {
			if (socket->state() != QAbstractSocket::ConnectedState) {
				socket->abort();
				testResultLabel_->setText(QStringLiteral("\xe2\x9c\x97 Connection timed out"));
				testResultLabel_->setStyleSheet(QStringLiteral(
					"QLabel { color: rgba(239,83,80,0.95); font-size: 9pt; padding: 4px; font-weight: bold; }"));
				testConnBtn_->setEnabled(true);
			}
		});
	} else {
		// --- Serial port test ---
		#if defined(LASERAPP_USE_QT_SERIALPORT) && LASERAPP_USE_QT_SERIALPORT && !defined(__ANDROID__)
		testResultLabel_->setText(QStringLiteral("Testing serial port %1\xe2\x80\xa6").arg(profile.serialPort));
		testResultLabel_->setStyleSheet(QStringLiteral(
			"QLabel { color: rgba(100,200,255,0.85); font-size: 9pt; padding: 4px; }"));

		auto *serial = new QSerialPort(this);
		serial->setPortName(profile.serialPort);
		serial->setBaudRate(QSerialPort::Baud115200);

		if (!serial->open(QIODevice::ReadWrite)) {
			testResultLabel_->setText(QStringLiteral("\xe2\x9c\x97 Cannot open %1: %2")
			                           .arg(profile.serialPort, serial->errorString()));
			testResultLabel_->setStyleSheet(QStringLiteral(
				"QLabel { color: rgba(239,83,80,0.95); font-size: 9pt; padding: 4px; font-weight: bold; }"));
			testConnBtn_->setEnabled(true);
			serial->deleteLater();
			return;
		}

		// Send a version query and wait for response
		serial->write("\n");
		QTimer::singleShot(500, serial, [serial]() {
			serial->write("$I\n");  // GRBL info command
		});

		QTimer::singleShot(2000, this, [this, serial]() {
			const QByteArray response = serial->readAll();
			serial->close();
			if (!response.isEmpty()) {
				testResultLabel_->setText(QStringLiteral("\xe2\x9c\x93 Port opened, received: %1")
				                           .arg(QString::fromUtf8(response).trimmed().left(80)));
				testResultLabel_->setStyleSheet(QStringLiteral(
					"QLabel { color: rgba(102,187,106,0.95); font-size: 9pt; padding: 4px; font-weight: bold; }"));
			} else {
				testResultLabel_->setText(QStringLiteral("\xe2\x9c\x93 Port opened (no response \xe2\x80\x94 device may need different baud rate)"));
				testResultLabel_->setStyleSheet(QStringLiteral(
					"QLabel { color: rgba(255,180,50,0.95); font-size: 9pt; padding: 4px; font-weight: bold; }"));
			}
			testConnBtn_->setEnabled(true);
			serial->deleteLater();
		});
		#else
		testResultLabel_->setText(QStringLiteral("Serial-port test is not available on this platform build."));
		testResultLabel_->setStyleSheet(QStringLiteral(
			"QLabel { color: rgba(255,180,50,0.95); font-size: 9pt; padding: 4px; font-weight: bold; }"));
		testConnBtn_->setEnabled(true);
		#endif
	}
}

void MachineEditorCompartment::onCloneMachine() {
	auto profile = profileEditor_->collectProfile();
	if (profile.name.isEmpty()) {
		QMessageBox::warning(this, QStringLiteral("Clone"),
		                     QStringLiteral("Cannot clone \xe2\x80\x94 machine has no name."));
		return;
	}
	profile.name = profile.name + QStringLiteral(" (copy)");
	ProfilesManager::instance().addMachine(profile);
	emit machinesSaved(profile.name);
}

void MachineEditorCompartment::onDeleteMachine() {
	auto profile = profileEditor_->collectProfile();
	const QString name = editingMachineName_.isEmpty() ? profile.name : editingMachineName_;
	if (name.isEmpty()) return;

	auto result = QMessageBox::question(this, QStringLiteral("Delete Machine"),
		QStringLiteral("Delete machine '%1'? This cannot be undone.").arg(name),
		QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
	if (result == QMessageBox::Yes) {
		ProfilesManager::instance().removeMachine(name);
		resetDirty();
		emit machinesSaved(QString());
	}
}

void MachineEditorCompartment::markDirty() {
	if (!isDirty_) {
		isDirty_ = true;
		saveBtn_->setText(QStringLiteral("\xe2\x9c\x93 Save Changes *"));
	}
}

void MachineEditorCompartment::resetDirty() {
	isDirty_ = false;
	saveBtn_->setText(QStringLiteral("\xe2\x9c\x93 Save Changes"));
}
