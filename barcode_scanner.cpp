// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "barcode_scanner.h"
#include "auxiliary_controller.h"

#ifdef LASERAPP_USE_QT_SERIALPORT
#include <QtSerialPort/QSerialPort>
#endif

namespace laserapp {

BarcodeScanner::BarcodeScanner(QObject *parent)
	: QObject(parent)
{
}

BarcodeScanner::~BarcodeScanner()
{
	disconnectScanner();
}

void BarcodeScanner::setConfig(const BarcodeScannerConfig &config)
{
	config_ = config;
}

BarcodeScannerConfig BarcodeScanner::config() const
{
	return config_;
}

bool BarcodeScanner::connectScanner()
{
#ifdef LASERAPP_USE_QT_SERIALPORT
	if (serial_ && serial_->isOpen())
		return true;

	serial_ = new QSerialPort(this);
	serial_->setPortName(config_.portName);
	serial_->setBaudRate(config_.baudRate);
	serial_->setDataBits(QSerialPort::Data8);
	serial_->setParity(QSerialPort::NoParity);
	serial_->setStopBits(QSerialPort::OneStop);
	serial_->setFlowControl(QSerialPort::NoFlowControl);

	if (!serial_->open(QIODevice::ReadOnly)) {
		emit errorOccurred(QStringLiteral("Failed to open scanner port %1: %2")
			.arg(config_.portName, serial_->errorString()));
		delete serial_;
		serial_ = nullptr;
		return false;
	}

	connect(serial_, &QSerialPort::readyRead,
	        this, &BarcodeScanner::onReadyRead);

	rxBuffer_.clear();
	emit connected();
	return true;
#else
	emit errorOccurred(QStringLiteral("Serial port support not available"));
	return false;
#endif
}

void BarcodeScanner::disconnectScanner()
{
#ifdef LASERAPP_USE_QT_SERIALPORT
	if (serial_) {
		serial_->close();
		delete serial_;
		serial_ = nullptr;
		rxBuffer_.clear();
		emit disconnected();
	}
#endif
}

bool BarcodeScanner::isConnected() const
{
#ifdef LASERAPP_USE_QT_SERIALPORT
	return serial_ && serial_->isOpen();
#else
	return false;
#endif
}

void BarcodeScanner::setAuxDevice(AuxiliaryController *device)
{
	if (auxDevice_)
		disconnect(auxDevice_, nullptr, this, nullptr);

	auxDevice_ = device;
	if (auxDevice_) {
		connect(auxDevice_, &AuxiliaryController::dataReceived,
		        this, &BarcodeScanner::processLine);
	}
}

QString BarcodeScanner::lastBarcode() const
{
	return lastBarcode_;
}

void BarcodeScanner::onReadyRead()
{
#ifdef LASERAPP_USE_QT_SERIALPORT
	if (!serial_) return;
	rxBuffer_.append(serial_->readAll());

	// Cap at 4KB
	if (rxBuffer_.size() > 4096) {
		rxBuffer_.clear();
		return;
	}

	while (true) {
		int nlIdx = rxBuffer_.indexOf('\n');
		if (nlIdx < 0)
			nlIdx = rxBuffer_.indexOf('\r');
		if (nlIdx < 0)
			break;

		QByteArray rawLine = rxBuffer_.left(nlIdx);
		rxBuffer_.remove(0, nlIdx + 1);
		rawLine = rawLine.trimmed();
		if (rawLine.isEmpty()) continue;

		processLine(QString::fromUtf8(rawLine));
	}
#endif
}

void BarcodeScanner::processLine(const QString &line)
{
	const QString barcode = line.trimmed();
	if (barcode.isEmpty()) return;

	lastBarcode_ = barcode;
	emit barcodeScanned(barcode);
}

} // namespace laserapp
