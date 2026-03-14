// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include "camera_source.h"

#include <QDialog>
#include <memory>

class QLineEdit;
class QComboBox;
class QPushButton;
class QLabel;

namespace laserapp {
class CameraManager;
} // namespace laserapp

/// Dialog for adding or editing a camera source.
/// Lets the user choose source type (USB/IP/Phone/CSI), configure the connection,
/// assign a role, and test the stream.
class CameraConfigDialog : public QDialog {
	Q_OBJECT
public:
	explicit CameraConfigDialog(laserapp::CameraManager *mgr,
								QWidget *parent = nullptr);
	~CameraConfigDialog() override = default;

	/// Create a CameraSource from the current dialog settings.
	/// Returns nullptr if the dialog was cancelled or config is invalid.
	std::unique_ptr<laserapp::CameraSource> createSource() const;

private slots:
	void onTypeChanged(int index);
	void onTest();
	void onDiscoverUsb();

private:
	void populateUsbDevices();

	laserapp::CameraManager *mgr_ = nullptr;

	QComboBox *typeCombo_ = nullptr;     // USB, IP, Phone, CSI
	QComboBox *usbDeviceCombo_ = nullptr;
	QLineEdit *nameEdit_ = nullptr;
	QLineEdit *urlEdit_ = nullptr;
	QComboBox *roleCombo_ = nullptr;
	QPushButton *discoverBtn_ = nullptr;
	QPushButton *testBtn_ = nullptr;
	QLabel *testStatusLabel_ = nullptr;
};
