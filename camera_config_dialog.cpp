// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "camera_config_dialog.h"
#include "camera_manager.h"
#include "ip_camera_source.h"
#include "phone_camera_source.h"
#include "csi_camera_source.h"

#if defined(LASERAPP_USE_QT_MULTIMEDIA)
#include "usb_camera_source.h"
#endif

#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QUuid>
#include <QVBoxLayout>

// ─── Construction ─────────────────────────────────────────────────────────────

CameraConfigDialog::CameraConfigDialog(laserapp::CameraManager *mgr,
										QWidget *parent)
	: QDialog(parent), mgr_(mgr)
{
	setWindowTitle(tr("Add Camera"));
	setMinimumWidth(380);

	auto *root = new QVBoxLayout(this);
	auto *form = new QFormLayout();

	// Source type
	typeCombo_ = new QComboBox(this);
	typeCombo_->addItem(tr("USB Webcam"), QStringLiteral("usb"));
	typeCombo_->addItem(tr("IP Camera (MJPEG)"), QStringLiteral("ip"));
	typeCombo_->addItem(tr("Phone Camera (Wi-Fi Browser)"), QStringLiteral("phone"));
	typeCombo_->addItem(tr("CSI via MCU"), QStringLiteral("csi"));
	form->addRow(tr("Type:"), typeCombo_);
	connect(typeCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged),
			this, &CameraConfigDialog::onTypeChanged);

	// USB device selector
	usbDeviceCombo_ = new QComboBox(this);
	discoverBtn_ = new QPushButton(tr("Refresh"), this);
	auto *usbRow = new QHBoxLayout();
	usbRow->addWidget(usbDeviceCombo_, 1);
	usbRow->addWidget(discoverBtn_);
	form->addRow(tr("Device:"), usbRow);
	connect(discoverBtn_, &QPushButton::clicked, this,
			&CameraConfigDialog::onDiscoverUsb);

	// Display name
	nameEdit_ = new QLineEdit(this);
	nameEdit_->setPlaceholderText(tr("e.g. Head Camera"));
	form->addRow(tr("Name:"), nameEdit_);

	// URL (for IP cameras)
	urlEdit_ = new QLineEdit(this);
	urlEdit_->setPlaceholderText(tr("http://192.168.1.50:81/stream"));
	form->addRow(tr("URL:"), urlEdit_);

	// Role
	roleCombo_ = new QComboBox(this);
	roleCombo_->addItem(tr("Overview"), static_cast<int>(laserapp::CameraRole::Overview));
	roleCombo_->addItem(tr("Close-Up"), static_cast<int>(laserapp::CameraRole::CloseUp));
	roleCombo_->addItem(tr("Alignment"), static_cast<int>(laserapp::CameraRole::Alignment));
	roleCombo_->addItem(tr("Auxiliary"), static_cast<int>(laserapp::CameraRole::Auxiliary));
	form->addRow(tr("Role:"), roleCombo_);

	root->addLayout(form);

	// Test button
	auto *testRow = new QHBoxLayout();
	testBtn_ = new QPushButton(tr("Test Connection"), this);
	testStatusLabel_ = new QLabel(this);
	testStatusLabel_->setStyleSheet(
		QStringLiteral("QLabel { color: #aaa; font-size: 10px; }"));
	testRow->addWidget(testBtn_);
	testRow->addWidget(testStatusLabel_, 1);
	root->addLayout(testRow);
	connect(testBtn_, &QPushButton::clicked, this,
			&CameraConfigDialog::onTest);

	// Dialog buttons
	auto *btns = new QDialogButtonBox(
		QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
	root->addWidget(btns);
	connect(btns, &QDialogButtonBox::accepted, this, &QDialog::accept);
	connect(btns, &QDialogButtonBox::rejected, this, &QDialog::reject);

	// Initial state
	onTypeChanged(0);
	populateUsbDevices();
}

// ─── Slots ────────────────────────────────────────────────────────────────────

void CameraConfigDialog::onTypeChanged(int index) {
	const QString type = typeCombo_->itemData(index).toString();
	const bool isUsb = (type == QStringLiteral("usb"));
	const bool isIp = (type == QStringLiteral("ip"));
	const bool isPhone = (type == QStringLiteral("phone"));

	usbDeviceCombo_->setVisible(isUsb);
	discoverBtn_->setVisible(isUsb);
	urlEdit_->setVisible(isIp);

	if (isIp) {
		urlEdit_->setPlaceholderText(tr("http://192.168.1.50:81/stream"));
	} else if (isPhone) {
		testStatusLabel_->setText(tr("Phone mode: Add camera, then press Start in the camera tab."));
	} else {
		testStatusLabel_->clear();
	}

	// Update form label visibility via parent layout
	if (auto *form = qobject_cast<QFormLayout*>(usbDeviceCombo_->parentWidget()->layout())) {
		// Labels are auto-managed by QFormLayout
	}
}

void CameraConfigDialog::onTest() {
	if (typeCombo_->currentData().toString() == QStringLiteral("phone")) {
		testStatusLabel_->setText(tr("Phone mode: Add camera, then press Start in the camera tab to get pairing URL."));
		return;
	}

	testStatusLabel_->setText(tr("Testing..."));
	auto src = createSource();
	if (!src) {
		testStatusLabel_->setText(tr("Invalid configuration"));
		return;
	}
	if (src->start()) {
		testStatusLabel_->setText(tr("Connection OK"));
		src->stop();
	} else {
		testStatusLabel_->setText(tr("Connection failed"));
	}
}

void CameraConfigDialog::onDiscoverUsb() {
	populateUsbDevices();
}

void CameraConfigDialog::populateUsbDevices() {
	usbDeviceCombo_->clear();
	if (!mgr_) return;
	const auto devices = mgr_->discoverUsbCameras();
	for (const auto &dev : devices) {
		usbDeviceCombo_->addItem(dev.displayName, dev.connectionString);
	}
	if (devices.isEmpty()) {
		usbDeviceCombo_->addItem(tr("(no USB cameras found)"));
	}
}

// ─── Source creation ──────────────────────────────────────────────────────────

std::unique_ptr<laserapp::CameraSource> CameraConfigDialog::createSource() const {
	const QString type = typeCombo_->currentData().toString();
	const QString name = nameEdit_->text().trimmed();
	const auto role = static_cast<laserapp::CameraRole>(
		roleCombo_->currentData().toInt());

	laserapp::CameraSourceInfo info;
	info.displayName = name.isEmpty() ? type : name;
	info.role = role;
	info.id = QUuid::createUuid().toString(QUuid::WithoutBraces);

	if (type == QStringLiteral("usb")) {
#if defined(LASERAPP_USE_QT_MULTIMEDIA)
		const QString devId = usbDeviceCombo_->currentData().toString();
		if (devId.isEmpty()) return nullptr;
		info.connectionString = devId;
		auto src = std::make_unique<laserapp::UsbCameraSource>(devId);
		src->setInfo(info);
		return src;
#else
		return nullptr;
#endif
	} else if (type == QStringLiteral("ip")) {
		const QString url = urlEdit_->text().trimmed();
		if (url.isEmpty()) return nullptr;
		info.connectionString = url;
		auto src = std::make_unique<laserapp::IpCameraSource>();
		src->setStreamUrl(url);
		src->setInfo(info);
		return src;
	} else if (type == QStringLiteral("phone")) {
		info.connectionString = QStringLiteral("8090");
		auto src = std::make_unique<laserapp::PhoneCameraSource>();
		src->setInfo(info);
		return src;
	} else if (type == QStringLiteral("csi")) {
		// CSI requires an MCU bridge — create the source but bridge must be set later
		auto src = std::make_unique<laserapp::CsiCameraSource>();
		src->setInfo(info);
		return src;
	}

	return nullptr;
}
