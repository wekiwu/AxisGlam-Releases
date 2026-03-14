// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once
// barcode_scanner.h -- Serial/HID barcode scanner integration.
//
// Connects to a barcode scanner on a serial port (or via AuxiliaryController)
// and emits scanned barcode data.  Supports line-terminated barcode protocols.

#include <QObject>
#include <QByteArray>

class QSerialPort;

namespace laserapp {

class AuxiliaryController;

struct BarcodeScannerConfig {
	QString portName;
	int baudRate = 9600;
	bool useAuxDevice = false;   // If true, read via AuxiliaryController instead
};

class BarcodeScanner : public QObject {
	Q_OBJECT
public:
	explicit BarcodeScanner(QObject *parent = nullptr);
	~BarcodeScanner() override;

	void setConfig(const BarcodeScannerConfig &config);
	BarcodeScannerConfig config() const;

	/// Connect via serial port.
	bool connectScanner();
	void disconnectScanner();
	bool isConnected() const;

	/// Use an AuxiliaryController as the data source.
	void setAuxDevice(AuxiliaryController *device);

	/// Last scanned barcode.
	QString lastBarcode() const;

signals:
	void barcodeScanned(const QString &barcode);
	void connected();
	void disconnected();
	void errorOccurred(const QString &message);

private:
	void onReadyRead();
	void processLine(const QString &line);

	BarcodeScannerConfig config_;
	QSerialPort *serial_ = nullptr;
	AuxiliaryController *auxDevice_ = nullptr;
	QByteArray rxBuffer_;
	QString lastBarcode_;
};

} // namespace laserapp
